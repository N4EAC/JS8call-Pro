// SPDX-License-Identifier: GPL-3.0-or-later
// Windows native COM adaptation of upstream OmniRigTransceiver.cpp.
// Enumerations are read from the installed OmniRig type library rather than duplicated.
#include "rig/LegacyRigs.h"
#include <Windows.h>
#include <OleAuto.h>
#include <algorithm>
#include <chrono>
#include <climits>
#include <map>
#include <thread>
#include <vector>
#include <stdexcept>
#include <cstdlib>
namespace js8pro {
std::unique_ptr<RigBackend> makeHamlibBackend();
namespace {
void check(HRESULT hr,const char* action) { if(FAILED(hr)) throw std::runtime_error(std::string("OmniRig ")+action+" failed (HRESULT "+std::to_string(static_cast<unsigned long>(hr))+")."); }
struct Value {
    VARIANT data;
    Value() { VariantInit(&data); }
    ~Value() { VariantClear(&data); }
    Value(const Value&)=delete;
    Value(Value&& other) noexcept :data(other.data) { VariantInit(&other.data); }
    long integer() const { VARIANT result; VariantInit(&result); check(VariantChangeType(&result,const_cast<VARIANT*>(&data),0,VT_I4),"value conversion"); const auto value=result.lVal; VariantClear(&result); return value; }
};
Value invoke(IDispatch* object,const wchar_t* name,WORD flags,std::vector<VARIANT> args={}) {
    if(!object) throw std::runtime_error("OmniRig COM object is not connected.");
    DISPID id; auto* mutableName=const_cast<wchar_t*>(name);
    check(object->GetIDsOfNames(IID_NULL,&mutableName,1,LOCALE_USER_DEFAULT,&id),"property lookup");
    std::reverse(args.begin(),args.end());
    DISPID put=DISPID_PROPERTYPUT;
    DISPPARAMS parameters{}; parameters.rgvarg=args.data(); parameters.cArgs=static_cast<UINT>(args.size());
    if(flags&DISPATCH_PROPERTYPUT) { parameters.rgdispidNamedArgs=&put; parameters.cNamedArgs=1; }
    Value result; EXCEPINFO exception{}; UINT failed=0;
    const auto hr=object->Invoke(id,IID_NULL,LOCALE_USER_DEFAULT,flags,&parameters,&result.data,&exception,&failed);
    SysFreeString(exception.bstrSource); SysFreeString(exception.bstrDescription); SysFreeString(exception.bstrHelpFile);
    check(hr,"command"); return result;
}
VARIANT integer(long n) { VARIANT v; VariantInit(&v); v.vt=VT_I4; v.lVal=n; return v; }
VARIANT boolean(bool n) { VARIANT v; VariantInit(&v); v.vt=VT_BOOL; v.boolVal=n ? VARIANT_TRUE : VARIANT_FALSE; return v; }
class OmniRigBackend final : public RigBackend {
    IDispatch *server_=nullptr,*rig_=nullptr,*port_=nullptr;
    bool initialized_=false;
    RigConfiguration cfg_;
    std::unique_ptr<RigBackend> serial_;
    std::map<std::wstring,long> constants_;
    long constant(const wchar_t* name) const {
        const auto found=constants_.find(name); if(found==constants_.end()) throw std::runtime_error("OmniRig type library is missing a required enumeration."); return found->second;
    }
    long get(const wchar_t* name) { return invoke(rig_,name,DISPATCH_PROPERTYGET).integer(); }
    void set(const wchar_t* name,long n) { invoke(rig_,name,DISPATCH_PROPERTYPUT,{integer(n)}); }
    void enums() {
        ITypeInfo* info=nullptr; check(server_->GetTypeInfo(0,LOCALE_USER_DEFAULT,&info),"type information");
        ITypeLib* library=nullptr; UINT index=0; const auto hr=info->GetContainingTypeLib(&library,&index); info->Release(); check(hr,"type library");
        for(UINT i=0;i<library->GetTypeInfoCount();++i) {
            ITypeInfo* type=nullptr; if(FAILED(library->GetTypeInfo(i,&type))) continue;
            TYPEATTR* attr=nullptr;
            if(SUCCEEDED(type->GetTypeAttr(&attr))) {
                if(attr->typekind==TKIND_ENUM) for(UINT j=0;j<attr->cVars;++j) {
                    VARDESC* var=nullptr; if(FAILED(type->GetVarDesc(j,&var))) continue;
                    BSTR name=nullptr;
                    if(var->varkind==VAR_CONST&&SUCCEEDED(type->GetDocumentation(var->memid,&name,nullptr,nullptr,nullptr))) {
                        VARIANT value; VariantInit(&value);
                        if(SUCCEEDED(VariantChangeType(&value,var->lpvarValue,0,VT_I4))) constants_[name]=value.lVal;
                        VariantClear(&value); SysFreeString(name);
                    }
                    type->ReleaseVarDesc(var);
                }
                type->ReleaseTypeAttr(attr);
            }
            type->Release();
        }
        library->Release();
    }
    template<class F> void confirmed(F predicate) {
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(!predicate()&&std::chrono::steady_clock::now()<end) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if(!predicate()) throw std::runtime_error("OmniRig did not confirm the requested radio state.");
    }
    static long frequency(std::int64_t hz) { if(hz<1||hz>LONG_MAX) throw std::runtime_error("Frequency exceeds OmniRig's signed 32-bit range."); return static_cast<long>(hz); }
public:
    ~OmniRigBackend() override { close(); }
    void open(const RigConfiguration& cfg) override {
        cfg_=cfg; check(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED),"COM initialization"); initialized_=true;
        CLSID id; check(CLSIDFromProgID(L"OmniRig.OmniRigX",&id),"registration lookup");
        check(CoCreateInstance(id,nullptr,CLSCTX_LOCAL_SERVER|CLSCTX_INPROC_SERVER,IID_IDispatch,reinterpret_cast<void**>(&server_)),"server activation");
        enums();
        auto selected=invoke(server_,cfg.model==omniRigOneModel ? L"Rig1" : L"Rig2",DISPATCH_PROPERTYGET);
        if(selected.data.vt!=VT_DISPATCH||!selected.data.pdispVal) throw std::runtime_error("OmniRig did not provide the selected rig.");
        rig_=selected.data.pdispVal; rig_->AddRef();
        if(cfg.ptt==PttMethod::Dtr||cfg.ptt==PttMethod::Rts) {
            if(cfg.pttDevice=="CAT") {
                auto port=invoke(rig_,L"PortBits",DISPATCH_PROPERTYGET);
                if(port.data.vt!=VT_DISPATCH||!port.data.pdispVal) throw std::runtime_error("OmniRig serial port bits are unavailable.");
                port_=port.data.pdispVal; port_->AddRef();
                if(!invoke(port_,L"Lock",DISPATCH_METHOD).integer()) throw std::runtime_error("OmniRig PTT port could not be locked.");
            } else {
                auto serial=cfg; serial.model=0; serial.device=""; serial.mode=RigMode::Unchanged; serial.split=RigSplit::None;
                serial_=makeHamlibBackend(); serial_->open(serial);
            }
        }
        confirmed([&] { return get(L"Status")==constant(L"ST_ONLINE")&&invoke(rig_,L"GetRxFrequency",DISPATCH_METHOD).integer()>0; });
    }
    void close() noexcept override {
        if(serial_) { serial_->close(); serial_.reset(); }
        if(port_) { try { invoke(port_,L"Unlock",DISPATCH_METHOD); } catch(...) {} port_->Release(); port_=nullptr; }
        if(rig_) { rig_->Release(); rig_=nullptr; } if(server_) { server_->Release(); server_=nullptr; }
        constants_.clear(); if(initialized_) { CoUninitialize(); initialized_=false; }
    }
    RigReading read() override {
        if(get(L"Status")!=constant(L"ST_ONLINE")) throw std::runtime_error("OmniRig radio is offline.");
        RigReading result;
        result.dialHz=invoke(rig_,L"GetRxFrequency",DISPATCH_METHOD).integer(); result.frequencyKnown=result.dialHz>0;
        result.txHz=invoke(rig_,L"GetTxFrequency",DISPATCH_METHOD).integer();
        const auto vfo=get(L"Vfo");
        result.split=get(L"Split")==constant(L"PM_SPLITON")||vfo==constant(L"PM_VFOAB")||vfo==constant(L"PM_VFOBA");
        const auto tx=get(L"Tx"); result.ptt=tx==constant(L"PM_TX"); result.pttKnown=tx==constant(L"PM_TX")||tx==constant(L"PM_RX");
        if(serial_) { const auto serial=serial_->read(); result.ptt=serial.ptt; result.pttKnown=serial.pttKnown; }
        if(port_) { result.ptt=invoke(port_,cfg_.ptt==PttMethod::Dtr ? L"Dtr" : L"Rts",DISPATCH_PROPERTYGET).integer()!=0; result.pttKnown=true; }
        const auto m=get(L"Mode"); result.mode=m==constant(L"PM_SSB_U") ? "USB" : m==constant(L"PM_DIG_U") ? "DIG_U" : m==constant(L"PM_SSB_L") ? "LSB" : "Other";
        return result;
    }
    void setDial(std::int64_t hz) override {
        const auto writable=get(L"WriteableParams"),vfo=get(L"Vfo");
        const bool reversed=vfo==constant(L"PM_VFOB")||vfo==constant(L"PM_VFOBA")||vfo==constant(L"PM_VFOBB");
        if(writable&constant(L"PM_FREQ")) set(L"Freq",frequency(hz));
        else if(writable&constant(reversed ? L"PM_FREQB" : L"PM_FREQA")) set(reversed ? L"FreqB" : L"FreqA",frequency(hz));
        else throw std::runtime_error("OmniRig does not expose a writable receive frequency.");
        confirmed([&] { return std::llabs(read().dialHz-hz)<=2; });
    }
    void setMode(RigMode mode) override {
        if(mode==RigMode::Unchanged) return;
        const auto m=constant(mode==RigMode::Usb ? L"PM_SSB_U" : L"PM_DIG_U");
        if(!(get(L"WriteableParams")&m)) throw std::runtime_error("OmniRig cannot set the requested mode.");
        set(L"Mode",m); confirmed([&] { return get(L"Mode")==m; });
    }
    void setSplit(bool on,std::int64_t hz) override {
        const auto rx=frequency(read().dialHz);
        if(on) invoke(rig_,L"SetSplitMode",DISPATCH_METHOD,{integer(rx),integer(frequency(hz))});
        else invoke(rig_,L"SetSimplexMode",DISPATCH_METHOD,{integer(rx)});
        confirmed([&] { const auto r=read(); return r.split==on&&(!on||std::llabs(r.txHz-hz)<=2); });
    }
    void setPtt(bool on) override {
        if(cfg_.ptt==PttMethod::Vox) return;
        if(serial_) { serial_->setPtt(on); return; }
        if(port_) invoke(port_,cfg_.ptt==PttMethod::Dtr ? L"Dtr" : L"Rts",DISPATCH_PROPERTYPUT,{boolean(on)});
        else set(L"Tx",constant(on ? L"PM_TX" : L"PM_RX"));
        confirmed([&] { const auto r=read(); return r.pttKnown&&r.ptt==on; });
    }
};
}
std::unique_ptr<RigBackend> makeOmniRigBackend() { return std::make_unique<OmniRigBackend>(); }
}
