// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/MessagingDialogs.h"
#include "ui/Theme.h"
#include "ui/Capture.h"
#include "core/Frequency.h"
#include <wx/wx.h>
#include <wx/dataview.h>
#include <wx/textdlg.h>
#include <wx/datetime.h>
#include <wx/listbox.h>
#include <wx/timer.h>
#include <stdexcept>
#include <algorithm>
#include <cctype>
namespace js8pro {
namespace {
wxString q(const std::string& s){return wxString::FromUTF8(s);}
std::string s(const wxString& text){return text.ToStdString(wxConvUTF8);}
std::int64_t now(){return wxGetUTCTimeMillis().GetValue();}
wxDataViewListCtrl* table(wxWindow* parent,const wxArrayString& columns){auto* t=new wxDataViewListCtrl(parent,wxID_ANY,wxDefaultPosition,wxDefaultSize,wxDV_ROW_LINES|wxDV_VERT_RULES);for(const auto& name:columns)t->AppendTextColumn(name,wxDATAVIEW_CELL_INERT,name=="Text"?320:110,wxALIGN_LEFT,wxDATAVIEW_COL_RESIZABLE);return t;}
void row(wxDataViewListCtrl* t,const wxArrayString& values){wxVector<wxVariant> cells;for(const auto& v:values)cells.push_back(wxVariant(v));t->AppendItem(cells);}
void error(wxWindow* parent,const std::exception& e){wxMessageBox(q(e.what()),"JS8call Pro",wxOK|wxICON_ERROR,parent);}
void finish(wxDialog& dialog,wxBoxSizer* root,UiTheme theme,wxSize size){dialog.SetSizer(root);dialog.SetSize(dialog.FromDIP(size));dialog.SetMinSize(dialog.FromDIP(wxSize(660,420)));applyWindowTheme(dialog,theme);dialog.CentreOnParent();}
wxButton* action(wxWindow* parent,wxSizer* row,const char* label,std::function<void()> callback){auto* b=new wxButton(parent,wxID_ANY,label);row->Add(b,0,wxRIGHT,parent->FromDIP(6));b->Bind(wxEVT_BUTTON,[callback](wxCommandEvent&){callback();});return b;}
}
ReplyConfirmation::ReplyConfirmation(wxWindow* parent,const PendingMessage& request,UiTheme theme,std::function<void(bool)> reply)
    :wxDialog(parent,wxID_ANY,"Autoreply Confirmation Required",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE),request_(request),reply_(std::move(reply)){
    auto* layout=new wxBoxSizer(wxVERTICAL);
    layout->Add(new wxStaticText(this,wxID_ANY,"An automatic transmission is waiting for your approval:"),0,wxALL,FromDIP(16));
    auto* body=new wxTextCtrl(this,wxID_ANY,q(request.text),wxDefaultPosition,FromDIP(wxSize(440,96)),wxTE_MULTILINE|wxTE_READONLY|wxTE_DONTWRAP);
    layout->Add(body,0,wxEXPAND|wxLEFT|wxRIGHT,FromDIP(16));
    countdown_=new wxStaticText(this,wxID_ANY,"");layout->Add(countdown_,0,wxALL,FromDIP(16));
    auto* buttons=new wxBoxSizer(wxHORIZONTAL);buttons->AddStretchSpacer();
    auto* yes=new wxButton(this,wxID_YES,"SEND");auto* no=new wxButton(this,wxID_NO,"DO NOT SEND");
    for(auto* button:{yes,no}){button->SetMinSize(FromDIP(wxSize(132,34)));buttons->Add(button,0,wxLEFT,FromDIP(8));}
    yes->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){answer(true);});no->Bind(wxEVT_BUTTON,[this](wxCommandEvent&){answer(false);});
    Bind(wxEVT_CLOSE_WINDOW,[this](wxCloseEvent&){answer(false);});
    Bind(wxEVT_CHAR_HOOK,[this](wxKeyEvent& e){if(e.GetKeyCode()==WXK_ESCAPE){answer(false);return;}e.Skip();});
    layout->Add(buttons,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(16));SetSizerAndFit(layout);applyWindowTheme(*this,theme);Layout();Fit();
    SetAffirmativeId(wxID_YES);SetEscapeId(wxID_NO);no->SetDefault();no->SetFocus();CentreOnParent();update(&request,wxGetUTCTimeMillis().GetValue());
}
void ReplyConfirmation::answer(bool yes){
    if(resolved_)return;resolved_=true;
    const bool timely=request_.approvalDeadlineMs>wxGetUTCTimeMillis().GetValue();
    auto reply=std::move(reply_);Hide();if(reply)reply(yes&&timely);Destroy();
}
void ReplyConfirmation::withdraw(){if(resolved_)return;resolved_=true;reply_={};Hide();Destroy();}
void ReplyConfirmation::update(const PendingMessage* request,std::int64_t now){
    if(resolved_)return;if(!request||request->id!=request_.id||request->approved){withdraw();return;}
    request_=*request;if(request_.approvalDeadlineMs<=now){answer(false);return;}
    countdown_->SetLabel(wxString::Format("No response: discard in %lld seconds.",static_cast<wxLongLong_t>((request_.approvalDeadlineMs-now+999)/1000)));
}
std::optional<std::string> inboxDialog(wxWindow* parent,std::shared_ptr<MessageStore> store,const StationSettings& station,UiTheme theme,const std::string& callsign,std::function<void(wxDialog&)> inspect){
    wxDialog dialog(parent,wxID_ANY,"JS8call Pro — Messages",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
    auto* root=new wxBoxSizer(wxVERTICAL);
    auto* scope=new wxBoxSizer(wxHORIZONTAL);scope->Add(new wxStaticText(&dialog,wxID_ANY,"Callsign:"),0,wxALIGN_CENTER_VERTICAL|wxRIGHT,8);
    auto* callFilter=new wxTextCtrl(&dialog,wxID_ANY,q(callsign),wxDefaultPosition,wxDefaultSize,wxTE_PROCESS_ENTER);callFilter->SetName("Callsign filter");callFilter->SetHint("All callsigns — enter a callsign and press Enter");scope->Add(callFilter,1,wxRIGHT,8);
    auto* applyFilter=new wxButton(&dialog,wxID_ANY,"APPLY");applyFilter->SetName("Apply callsign filter");scope->Add(applyFilter,0,wxRIGHT,8);
    auto* clearFilter=new wxButton(&dialog,wxID_ANY,"SHOW ALL CALLSIGNS");clearFilter->SetName("Show all callsigns");scope->Add(clearFilter,0);root->Add(scope,0,wxEXPAND|wxALL,12);
    auto* filter=new wxChoice(&dialog,wxID_ANY);for(auto* label:{"Unread","Received","Stored for forwarding","Delivered","All messages"})filter->Append(label);filter->SetSelection(callsign.empty()?0:4);root->Add(filter,0,wxEXPAND|wxALL,12);
    auto* list=table(&dialog,{"ID","UTC","State","From","To","Text"});list->SetName("Inbox messages");root->Add(list,1,wxEXPAND|wxLEFT|wxRIGHT,12);
    auto* body=new wxTextCtrl(&dialog,wxID_ANY,{},wxDefaultPosition,wxSize(-1,110),wxTE_MULTILINE|wxTE_READONLY);body->SetName("Inbox message preview");root->Add(body,0,wxEXPAND|wxALL,12);
    std::vector<InboxItem> items;std::optional<std::string> draft;
    const auto selected=[&]()->std::optional<InboxItem>{const int i=list->GetSelectedRow();if(i<0||i>=static_cast<int>(items.size()))return {};return items[i];};
    auto appliedCall=s(q(callsign).Strip(wxString::both).Upper());callFilter->ChangeValue(q(appliedCall));
    std::uint64_t inboxRevision=0;
    const auto refresh=[&]{
        inboxRevision=store->inboxRevision();
        const auto previous=selected();items.clear();list->DeleteAllItems();body->Clear();
        const auto& call=appliedCall;dialog.SetTitle("JS8call Pro — Messages: "+(call.empty()?wxString("ALL CALLSIGNS"):q(call)));
        int restored=-1;
        for(const auto& item:store->inbox()){if(!matchesInboxCall(item,call))continue;
            const auto n=filter->GetSelection();if(n==0&&item.type!="UNREAD")continue;if(n==1&&item.type!="UNREAD"&&item.type!="READ")continue;if(n==2&&item.type!="STORE")continue;if(n==3&&item.type!="DELIVERED")continue;
            if(previous&&previous->id==item.id)restored=items.size();items.push_back(item);
            row(list,{wxString::Format("%lld",static_cast<wxLongLong_t>(item.id)),q(utcText(item.utcMs)),q(item.type),q(item.from),q(item.to),q(oneLine(item.text))});
        }
        if(restored>=0){list->SelectRow(restored);body->ChangeValue(q(items[restored].text)+(items[restored].path.empty()?"":"\n\nPath: "+q(items[restored].path)));}
    };
    const auto applyScope=[&]{appliedCall=s(callFilter->GetValue().Strip(wxString::both).Upper());callFilter->ChangeValue(q(appliedCall));refresh();};
    applyFilter->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){applyScope();});
    callFilter->Bind(wxEVT_TEXT_ENTER,[&](wxCommandEvent&){applyScope();});
    clearFilter->Bind(wxEVT_BUTTON,[&](wxCommandEvent&){appliedCall.clear();callFilter->ChangeValue("");refresh();});
    filter->Bind(wxEVT_CHOICE,[&](wxCommandEvent&){refresh();});
    list->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,[&](wxDataViewEvent&){if(auto item=selected())body->ChangeValue(q(item->text)+(item->path.empty()?"":"\n\nPath: "+q(item->path)));});
    auto* controls=new wxBoxSizer(wxHORIZONTAL);
    action(&dialog,controls,"Refresh",refresh);
    action(&dialog,controls,"Mark read",[&]{if(auto item=selected()){if(item->type=="UNREAD")store->setType(item->id,"READ");refresh();}});
    action(&dialog,controls,"Mark unread",[&]{if(auto item=selected()){if(item->type=="READ")store->setType(item->id,"UNREAD");refresh();}});
    action(&dialog,controls,"Compose reply",[&]{if(auto item=selected()){const auto to=item->type=="STORE"?item->to:item->path.empty()?item->from:item->path;draft=to+" MSG ";dialog.EndModal(wxID_OK);}});
    action(&dialog,controls,"Store new message",[&]{try{
        if(!validCallsign(station.callsign))throw std::runtime_error("Configure your callsign first.");
        wxTextEntryDialog to(&dialog,"Recipient callsign or @GROUP","Store for forwarding");if(to.ShowModal()!=wxID_OK)return;const auto destination=s(to.GetValue().Upper().Strip(wxString::both));
        const bool group=destination.size()>1&&destination.size()<=9&&destination[0]=='@'&&std::all_of(destination.begin()+1,destination.end(),[](unsigned char c){return std::isalnum(c)||c=='/';});
        if(!validCallsign(destination)&&!group)throw std::runtime_error("Enter a valid callsign or @GROUP.");
        wxTextEntryDialog text(&dialog,"Message","Store for forwarding",{},wxOK|wxCANCEL|wxTE_MULTILINE);if(text.ShowModal()!=wxID_OK)return;
        if(oneLine(s(text.GetValue())).empty())return;InboxItem item;item.type="STORE";item.from=station.callsign;item.to=destination.starts_with('@')?destination:baseCall(destination);item.text=s(text.GetValue());item.utcMs=now();
        store->put(item);appliedCall=destination;callFilter->ChangeValue(q(destination));filter->SetSelection(2);refresh();
    }catch(const std::exception& e){error(&dialog,e);}});
    action(&dialog,controls,"Delete",[&]{if(auto item=selected())if(wxMessageBox("Delete this message?","Messages",wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,&dialog)==wxYES){store->erase(item->id);body->Clear();refresh();}});
    root->Add(controls,0,wxLEFT|wxRIGHT|wxBOTTOM,12);root->Add(dialog.CreateButtonSizer(wxCLOSE),0,wxEXPAND|wxALL,12);
    wxTimer updates(&dialog);dialog.Bind(wxEVT_TIMER,[&](wxTimerEvent&){if(inboxRevision!=store->inboxRevision())refresh();});updates.Start(500);
    dialog.Bind(wxEVT_BUTTON,[&](wxCommandEvent&){dialog.EndModal(wxID_CLOSE);},wxID_CLOSE);refresh();finish(dialog,root,theme,{1060,560});if(inspect){dialog.Show();dialog.Layout();inspect(dialog);dialog.Hide();}else dialog.ShowModal();return draft;
}
std::optional<std::string> savedMessagesDialog(wxWindow* parent,std::shared_ptr<MessageStore> store,UiTheme theme){
    wxDialog dialog(parent,wxID_ANY,"JS8call Pro — Saved Messages",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
    auto* root=new wxBoxSizer(wxVERTICAL);auto* list=new wxListBox(&dialog,wxID_ANY);root->Add(list,1,wxEXPAND|wxALL,12);
    auto* title=new wxTextCtrl(&dialog,wxID_ANY);title->SetHint("Message name");root->Add(title,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,12);
    auto* body=new wxTextCtrl(&dialog,wxID_ANY,{},wxDefaultPosition,wxSize(-1,110),wxTE_MULTILINE);root->Add(body,0,wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM,12);
    root->Add(new wxStaticText(&dialog,wxID_ANY,"Macros: <MYCALL> <MYGRID4> <MYINFO> <MYSTATUS> <CALL> <SNR> <MYIDLE>"),0,wxLEFT|wxRIGHT|wxBOTTOM,12);
    std::vector<SavedMessage> items;std::int64_t id=0;std::optional<std::string> result;
    const auto refresh=[&]{items=store->saved();list->Clear();for(const auto& item:items)list->Append(q(item.title.empty()?oneLine(item.text):item.title));};
    list->Bind(wxEVT_LISTBOX,[&](wxCommandEvent&){const auto i=list->GetSelection();if(i<0)return;id=items[i].id;title->ChangeValue(q(items[i].title));body->ChangeValue(q(items[i].text));});
    auto* buttons=new wxBoxSizer(wxHORIZONTAL);
    action(&dialog,buttons,"New",[&]{id=0;title->Clear();body->Clear();body->SetFocus();});
    action(&dialog,buttons,"Save",[&]{try{id=store->save({id,s(title->GetValue()),s(body->GetValue())});refresh();}catch(const std::exception& e){error(&dialog,e);}});
    action(&dialog,buttons,"Delete",[&]{if(id&&wxMessageBox("Delete this saved message?","Saved Messages",wxYES_NO|wxNO_DEFAULT,&dialog)==wxYES){store->eraseSaved(id);id=0;refresh();title->Clear();body->Clear();}});
    action(&dialog,buttons,"Insert into composer",[&]{if(!body->GetValue().Strip(wxString::both).empty()){result=s(body->GetValue());dialog.EndModal(wxID_OK);}});
    root->Add(buttons,0,wxLEFT|wxRIGHT|wxBOTTOM,12);root->Add(dialog.CreateButtonSizer(wxCANCEL),0,wxEXPAND|wxALL,12);refresh();finish(dialog,root,theme,{720,520});dialog.ShowModal();return result;
}
void qsoDialog(wxWindow* parent,std::shared_ptr<MessageStore> store,QsoEntry entry,UiTheme theme,bool preview){
    wxDialog dialog(parent,wxID_ANY,"JS8call Pro — Log QSO",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);
    auto* root=new wxBoxSizer(wxVERTICAL);auto* fields=new wxFlexGridSizer(2,9,12);fields->AddGrowableCol(1);
    const auto field=[&](const char* label,const std::string& text){fields->Add(new wxStaticText(&dialog,wxID_ANY,label),0,wxALIGN_CENTER_VERTICAL);auto* input=new wxTextCtrl(&dialog,wxID_ANY,q(text));fields->Add(input,1,wxEXPAND);return input;};
    auto* call=field("Callsign",entry.call);auto* grid=field("Grid",entry.grid);auto* sent=field("Report sent",entry.sent);auto* received=field("Report received",entry.received);
    auto* frequency=field("RF frequency (MHz or Hz)",formatDial(entry.frequencyHz));auto* start=field("Start UTC (YYYY-MM-DD HH:MM:SS)",utcText(entry.onMs?entry.onMs:now()));auto* end=field("End UTC (YYYY-MM-DD HH:MM:SS)",utcText(entry.offMs?entry.offMs:now()));
    const bool retainComments=store->state("log/retainComments")=="1";if(!entry.id&&entry.comments.empty()&&retainComments)entry.comments=store->state("log/comments");
    auto* name=field("Name",entry.name);auto* comments=field("Comments",entry.comments);auto* op=field("Operator callsign",entry.operatorCall.empty()?entry.stationCall:entry.operatorCall);
    root->Add(fields,0,wxEXPAND|wxALL,16);auto* remember=new wxCheckBox(&dialog,wxID_ANY,"Remember comments for the next QSO");remember->SetValue(retainComments);root->Add(remember,0,wxLEFT|wxRIGHT|wxBOTTOM,16);root->Add(new wxStaticText(&dialog,wxID_ANY,"Additional ADIF fields — one NAME=value per line"),0,wxLEFT|wxRIGHT,16);std::string extras;if(entry.additional.empty()&&!entry.id)extras=store->state("log/additionalNames");else for(const auto& [key,value]:entry.additional)extras+=key+"="+value+"\n";auto* extra=new wxTextCtrl(&dialog,wxID_ANY,q(extras),wxDefaultPosition,wxSize(-1,85),wxTE_MULTILINE);root->Add(extra,1,wxEXPAND|wxALL,16);root->Add(new wxStaticText(&dialog,wxID_ANY,"ADIF: MODE=MFSK · SUBMODE=JS8. Logs are stored in Pro’s own profile."),0,wxLEFT|wxRIGHT|wxBOTTOM,16);
    root->Add(dialog.CreateSeparatedButtonSizer(wxOK|wxCANCEL),0,wxEXPAND|wxALL,12);finish(dialog,root,theme,{760,740});
    if(preview){wxString path;if(wxGetEnv("JS8PRO_CAPTURE_TOOLS",&path)){dialog.Show();dialog.Layout();captureWindow(dialog,path+"/pro-qso-settings.png");dialog.Hide();}return;}
    while(dialog.ShowModal()==wxID_OK)try{
        entry.call=s(call->GetValue().Upper());entry.grid=s(grid->GetValue().Upper());if(!validCallsign(entry.call))throw std::runtime_error("Enter a valid contact callsign.");
        const auto on=parseUtc(s(start->GetValue())),off=parseUtc(s(end->GetValue())),hz=parseDial(s(frequency->GetValue()));if(!on||!off||!hz)throw std::runtime_error("Enter valid UTC times and frequency.");
        entry.onMs=*on;entry.offMs=*off;entry.frequencyHz=*hz;entry.sent=s(sent->GetValue());entry.received=s(received->GetValue());entry.name=s(name->GetValue());entry.comments=s(comments->GetValue());entry.operatorCall=s(op->GetValue().Upper());entry.additional=parseAdditionalFields(s(extra->GetValue()));store->logQso(entry);store->state("log/retainComments",remember->GetValue()?"1":"0");store->state("log/comments",remember->GetValue()?entry.comments:"");std::string keys;for(const auto& [key,value]:entry.additional)keys+=key+"=\n";store->state("log/additionalNames",keys);break;
    }catch(const std::exception& e){error(&dialog,e);}
}
void logbookDialog(wxWindow* parent,std::shared_ptr<MessageStore> store,UiTheme theme){
    wxDialog dialog(parent,wxID_ANY,"JS8call Pro — Logbook",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* root=new wxBoxSizer(wxVERTICAL);
    auto* list=table(&dialog,{"UTC","Call","Grid","MHz","Sent","Received","Name","Text"});root->Add(list,1,wxEXPAND|wxALL,12);
    std::vector<QsoEntry> entries;const auto refresh=[&]{entries=store->qsos();list->DeleteAllItems();for(const auto& e:entries)row(list,{q(utcText(e.onMs)),q(e.call),q(e.grid),q(formatDial(e.frequencyHz)),q(e.sent),q(e.received),q(e.name),q(e.comments)});};refresh();
    auto* buttons=new wxBoxSizer(wxHORIZONTAL);action(&dialog,buttons,"Edit selected QSO",[&]{const auto row=list->GetSelectedRow();if(row>=0&&row<int(entries.size())){qsoDialog(&dialog,store,entries[row],theme);refresh();}});action(&dialog,buttons,"Regenerate ADIF / text logs",[&]{try{store->exportLogs();wxMessageBox("js8call_log.adi and js8call.log are up to date.","Logbook",wxOK,&dialog);}catch(const std::exception& e){error(&dialog,e);}});
    root->Add(buttons,0,wxLEFT|wxRIGHT|wxBOTTOM,12);root->Add(dialog.CreateButtonSizer(wxCLOSE),0,wxEXPAND|wxALL,12);dialog.Bind(wxEVT_BUTTON,[&](wxCommandEvent&){dialog.EndModal(wxID_CLOSE);},wxID_CLOSE);finish(dialog,root,theme,{1000,480});dialog.ShowModal();
}
void pendingMessagesDialog(wxWindow* parent,RadioEngine& engine,UiTheme theme){
    wxDialog dialog(parent,wxID_ANY,"JS8call Pro — Pending Messages",wxDefaultPosition,wxDefaultSize,wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER);auto* root=new wxBoxSizer(wxVERTICAL);
    auto* list=table(&dialog,{"ID","State","Reason","Text"});root->Add(list,1,wxEXPAND|wxALL,12);std::vector<PendingMessage> items;
    const auto refresh=[&]{std::uint64_t selected=0;const int rowNumber=list->GetSelectedRow();if(rowNumber>=0&&rowNumber<static_cast<int>(items.size()))selected=items[rowNumber].id;items=engine.messagingStatus().pending;list->DeleteAllItems();for(std::size_t i=0;i<items.size();++i){const auto& p=items[i];row(list,{wxString::Format("%llu",static_cast<unsigned long long>(p.id)),p.approved?wxString("Queued"):wxString::Format("Approve · %lld s",static_cast<wxLongLong_t>(std::max<std::int64_t>(0,(p.approvalDeadlineMs-wxGetUTCTimeMillis().GetValue()+999)/1000))),q(p.reason),q(p.text)});if(p.id==selected)list->SelectRow(i);}};
    const auto chosen=[&]()->std::uint64_t{const int i=list->GetSelectedRow();return i>=0&&i<static_cast<int>(items.size())?items[i].id:0;};
    auto* buttons=new wxBoxSizer(wxHORIZONTAL);action(&dialog,buttons,"Approve",[&]{if(const auto id=chosen())engine.approveMessage(id,true);refresh();});action(&dialog,buttons,"Cancel selected",[&]{if(const auto id=chosen())engine.approveMessage(id,false);refresh();});action(&dialog,buttons,"Halt all",[&]{engine.halt();refresh();});
    root->Add(buttons,0,wxLEFT|wxRIGHT|wxBOTTOM,12);root->Add(dialog.CreateButtonSizer(wxCLOSE),0,wxEXPAND|wxALL,12);dialog.Bind(wxEVT_BUTTON,[&](wxCommandEvent&){dialog.EndModal(wxID_CLOSE);},wxID_CLOSE);
    wxTimer timer(&dialog);dialog.Bind(wxEVT_TIMER,[&](wxTimerEvent&){refresh();});timer.Start(500);refresh();finish(dialog,root,theme,{880,440});dialog.ShowModal();timer.Stop();
}
}
