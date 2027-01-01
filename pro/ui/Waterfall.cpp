// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Waterfall.h"
#include "core/WaterfallControls.h"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/dcmemory.h>
#include <wx/tooltip.h>
#include <algorithm>
#include <wx/image.h>
#include <cmath>
#include <fstream>
#include <sstream>

namespace js8pro {
Waterfall::Waterfall(wxWindow* parent, std::function<void(int)> selectOffset)
    : wxPanel(parent, wxID_ANY,wxDefaultPosition,wxDefaultSize,wxWANTS_CHARS), selectOffset_(std::move(selectOffset)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(FromDIP(wxSize(400, 140)));
    const wxString help="Click/release to select an audio offset. Wheel: 10 Hz; Ctrl/Cmd+wheel: 1 Hz. F11/F12: −/+1 Hz when focused.";
    SetToolTip(help);SetCursor(wxCursor(wxCURSOR_CROSS));
    Bind(wxEVT_PAINT, &Waterfall::paint, this);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { invalidateCanvas();Refresh(false); e.Skip(); });
    const auto beginSelection=[this](wxMouseEvent&){SetFocus();selectingOffset_=true;if(!HasCapture())CaptureMouse();};
    Bind(wxEVT_LEFT_DOWN,beginSelection);Bind(wxEVT_LEFT_DCLICK,beginSelection);
    Bind(wxEVT_LEFT_UP,[this](wxMouseEvent& e){if(!selectingOffset_){e.Skip();return;}selectingOffset_=false;if(HasCapture())ReleaseMouse();if(GetClientSize().x>FromDIP(66))selectOffset_(frequencyAt(e.GetX()));});
    Bind(wxEVT_MOUSE_CAPTURE_LOST,[this](wxMouseCaptureLostEvent&){selectingOffset_=false;});
    Bind(wxEVT_MOUSEWHEEL,[this](wxMouseEvent& e){if(e.GetWheelAxis()!=wxMOUSE_WHEEL_VERTICAL||!e.GetWheelRotation()){e.Skip();return;}selectOffset_(waterfallWheelOffset(offset_,e.GetWheelRotation(),e.CmdDown()||e.RawControlDown()));});
    Bind(wxEVT_MOTION,[this](wxMouseEvent& e){const auto tip=wxString::Format("%d Hz",frequencyAt(e.GetX()));if(!GetToolTip()||GetToolTip()->GetTip()!=tip)SetToolTip(tip);e.Skip();});
    Bind(wxEVT_LEAVE_WINDOW,[this,help](wxMouseEvent& e){SetToolTip(help);e.Skip();});
    loadPalette({});
}
void Waterfall::setDisplay(const UiPreferences& p){startHz_=std::clamp(p.waterfallStart,0,4900);endHz_=std::clamp(p.waterfallEnd,startHz_+100,5000);average_=std::clamp(p.waterfallAverage,1,50);spectrumPercent_=std::clamp(p.spectrumPercent,10,80);gainDb_=p.waterfallGain;zero_=p.waterfallZero;lineGain_=p.spectrumGain;lineZero_=p.spectrumZero;lineMode_=p.spectrumMode;smoothing_=std::clamp(p.spectrumSmoothing,1,7);bpp_=std::clamp(p.binsPerPixel,0,1000);if(flatten_.live()!=p.flatten){flatten_(p.flatten);clearData();}invalidateCanvas();colourGain_=std::pow(10.,gainDb_/50.);Refresh(false);}
int Waterfall::frequencyAt(int x) const{const int width=GetClientSize().x-FromDIP(66);return width>0?std::clamp(startHz_+(x-FromDIP(52))*(visibleEnd()-startHz_)/width,startHz_,visibleEnd()):startHz_;}
int Waterfall::visibleEnd() const{if(!bpp_)return endHz_;const float bin=history_.empty()?12000.0f/4096:history_.front().binHz;return std::clamp(int(startHz_+(GetClientSize().x-FromDIP(66))*bin*bpp_),startHz_+100,5000);}
std::string Waterfall::paletteText() const{std::string out;for(const auto c:colours_)out+=std::to_string(c.r)+" "+std::to_string(c.g)+" "+std::to_string(c.b)+"\n";return out;}
bool Waterfall::setPaletteText(const std::string& text){std::istringstream input(text);std::string line;std::vector<Rgb> colors;while(std::getline(input,line)){if(line.empty())continue;std::replace(line.begin(),line.end(),';',' ');std::istringstream row(line);int r,g,b;if(!(row>>r>>g>>b)||r<0||r>255||g<0||g>255||b<0||b>255||colors.size()>=4096)return false;colors.push_back({static_cast<unsigned char>(r),static_cast<unsigned char>(g),static_cast<unsigned char>(b)});}if(colors.size()<2)return false;colours_=std::move(colors);invalidateCanvas();Refresh(false);return true;}
bool Waterfall::loadPalette(const std::string& path){if(path.empty())return setPaletteText("0 0 10\n0 8 82\n0 49 220\n0 190 240\n65 244 170\n248 242 30\n255 87 25\n");std::ifstream file(path);if(!file)return false;std::ostringstream data;data<<file.rdbuf();return setPaletteText(data.str());}
void Waterfall::setSelection(int offset, bool filter, int width) {
    if(offset_==offset&&filter_==filter&&width_==width)return;offset_ = offset; filter_ = filter; width_ = width; Refresh(false);
}
void Waterfall::clearData(){history_.clear();powers_.clear();runningPower_.clear();latest_={};latestRaw_={};cumulative_.clear();cumulativeCount_=0;releaseHiddenCanvas();Refresh(false);}
Rgb Waterfall::colorFor(float value) const {
    const float position=std::clamp(float((value+110-zero_)/100*colourGain_),0.f,1.f)*(colours_.size()-1);
    const int index=std::min(int(colours_.size()-2),int(position));const float f=position-index;
    const auto a=colours_[index],b=colours_[index+1];return {static_cast<unsigned char>(std::lerp(float(a.r),float(b.r),f)),static_cast<unsigned char>(std::lerp(float(a.g),float(b.g),f)),static_cast<unsigned char>(std::lerp(float(a.b),float(b.b),f))};
}
void Waterfall::drawRow(const PackedSpectrum& row,int y){
    ++rasterizedRows_;
    wxImage image(canvasWidth_,1);auto* pixels=image.GetData();
    for(int x=0;x<canvasWidth_;++x){const auto c=colorFor(row.sample(startHz_+x*float(canvasEndHz_-startHz_)/canvasWidth_));pixels[x*3]=c.r;pixels[x*3+1]=c.g;pixels[x*3+2]=c.b;}
    wxMemoryDC target(canvas_);target.DrawBitmap(wxBitmap(image),0,y);target.SelectObject(wxNullBitmap);
}
void Waterfall::ensureCanvas(int width,int height){
    height=std::min(height,512);const int end=visibleEnd();
    if(!canvasDirty_&&canvas_.IsOk()&&canvasWidth_==width&&canvasHeight_==height&&canvasEndHz_==end)return;
    canvasWidth_=width;canvasHeight_=height;canvasEndHz_=end;canvasHead_=0;colourGain_=std::pow(10.,gainDb_/50.);
    canvas_=wxBitmap(width,height);{wxMemoryDC target(canvas_);target.SetBackground(wxBrush(wxColour(colorFor(-120).r,colorFor(-120).g,colorFor(-120).b)));target.Clear();target.SelectObject(wxNullBitmap);}
    for(int y=0;y<height&&y<int(history_.size());++y)drawRow(history_[y],y);canvasDirty_=false;
}
void Waterfall::append(SpectrumFrame frame) {
    if(!history_.empty()&&(history_.front().transmitted!=frame.transmitted||history_.front().originHz!=frame.originHz||history_.front().binHz!=frame.binHz||runningPower_.size()!=frame.db.size())){powers_.clear();runningPower_.clear();cumulative_.clear();cumulativeCount_=0;}
    latestRaw_=frame;
    if(cumulative_.size()!=frame.db.size()){cumulative_.assign(frame.db.size(),0);cumulativeCount_=0;}
    if(runningPower_.size()!=frame.db.size())runningPower_.assign(frame.db.size(),0);
    std::vector<float> power(frame.db.size());++cumulativeCount_;
    for(std::size_t i=0;i<frame.db.size();++i){power[i]=std::pow(10.f,frame.db[i]/10);cumulative_[i]+=power[i];runningPower_[i]+=power[i];}
    powers_.push_front(std::move(power));while(powers_.size()>std::size_t(average_)){for(std::size_t i=0;i<runningPower_.size();++i)runningPower_[i]=std::max(0.,runningPower_[i]-powers_.back()[i]);powers_.pop_back();}
    if(powers_.size()>1)for(std::size_t i=0;i<frame.db.size();++i)frame.db[i]=10*std::log10(std::max(runningPower_[i]/powers_.size(),1e-12));
    if(flatten_.live()){flatten_(frame.db.data(),frame.db.size());for(auto& value:frame.db)value-=90;}
    latest_=frame;history_.emplace_front(frame);if(history_.size()>512)history_.pop_back();
    if(IsShownOnScreen()){
        const auto size=GetClientSize();const int width=size.x-FromDIP(66),top=FromDIP(12),bottom=size.y-FromDIP(30),height=bottom-(top+(bottom-top)*spectrumPercent_/100);
        if(width>0&&height>0){
            if(canvasDirty_||!canvas_.IsOk()||canvasWidth_!=width||canvasHeight_!=std::min(height,512)||canvasEndHz_!=visibleEnd())ensureCanvas(width,height);
            else{canvasHead_=(canvasHead_+canvasHeight_-1)%canvasHeight_;drawRow(history_.front(),canvasHead_);}
        }else invalidateCanvas();
        Refresh(false);
    }else invalidateCanvas();
}
void Waterfall::paint(wxPaintEvent&) {
    wxBufferedPaintDC dc(this);
    dc.SetBackground(*wxBLACK_BRUSH); dc.Clear();
    const auto size = GetClientSize();const int endHz=visibleEnd();
    const int left = FromDIP(52), right = size.x - FromDIP(14);
    const int top = FromDIP(12), bottom = size.y - FromDIP(30);
    const int spectrumBottom = top + (bottom - top) * spectrumPercent_ / 100;
    if (right <= left || bottom <= top) return;
    const auto xAt = [&](int hz) { return left + (hz - startHz_) * (right - left) / (endHz-startHz_); };
    dc.SetFont(GetFont()); dc.SetTextForeground(wxColour(177, 185, 194));
    dc.SetBrush(wxBrush(wxColour(5, 18, 63))); dc.SetPen(*wxTRANSPARENT_PEN);
    dc.DrawRectangle(left, spectrumBottom + 1, right - left, bottom - spectrumBottom);
    if (!history_.empty()) {
        const int width = right-left, height = bottom-spectrumBottom;
        const auto sample = [&](const SpectrumFrame& frame, int x) {
            const float hz = startHz_ + x*float(endHz-startHz_)/width;
            const float bin = (hz-frame.originHz)/frame.binHz;
            if(bin<0)return -120.0f;
            const auto lo = static_cast<std::size_t>(std::max(0.0f, std::floor(bin)));
            if (lo+1 >= frame.db.size()) return -120.0f;
            return std::lerp(frame.db[lo], frame.db[lo+1], bin-lo);
        };
        ensureCanvas(width,height);wxMemoryDC source(canvas_);
        const int first=canvasHeight_-canvasHead_;dc.Blit(left,spectrumBottom+1,width,first,&source,0,canvasHead_);
        if(canvasHead_)dc.Blit(left,spectrumBottom+1+first,width,canvasHead_,&source,0,0);
        if(height>canvasHeight_){const auto c=colorFor(-120);dc.SetBrush(wxBrush(wxColour(c.r,c.g,c.b)));dc.SetPen(*wxTRANSPARENT_PEN);dc.DrawRectangle(left,spectrumBottom+1+canvasHeight_,width,height-canvasHeight_);}
        source.SelectObject(wxNullBitmap);
        dc.SetPen(wxPen(wxColour(255,83,87),FromDIP(2)));
        for(int y=0;y<height&&y<static_cast<int>(history_.size());++y)if(history_[y].transmitted)dc.DrawLine(left,spectrumBottom+1+y,left+FromDIP(3),spectrumBottom+1+y);
        dc.SetPen(wxPen(history_.front().transmitted?wxColour(255,83,87):wxColour(147,227,77), FromDIP(1)));
        const SpectrumFrame& current=latestRaw_;
        wxPoint previous;
        for (int x=0;x<width;++x) {
            float db=history_.front().sample(startHz_+x*float(endHz-startHz_)/width);if(lineMode_==1&&cumulativeCount_){const auto bin=std::min<std::size_t>(cumulative_.size()-1,std::max(0,int((startHz_+x*float(endHz-startHz_)/width-history_.front().originHz)/history_.front().binHz)));db=10*std::log10(std::max(cumulative_[bin]/cumulativeCount_,1e-12f));}else if(lineMode_==0&&!latestRaw_.db.empty()){db=sample(current,x);}if(lineMode_==2&&smoothing_>1){double power=0;for(int n=-smoothing_/2;n<=smoothing_/2;++n)power+=std::pow(10.,history_.front().sample(startHz_+std::clamp(x+n,0,width-1)*float(endHz-startHz_)/width)/10);db=10*std::log10(std::max(power/(2*(smoothing_/2)+1),1e-12));}db=std::clamp((db+lineZero_)*std::pow(10.0f,-lineGain_/50.0f),-110.0f,0.0f);
            const wxPoint point(left+x, top+static_cast<int>(-db/110*(spectrumBottom-top)));
            if (x) dc.DrawLine(previous,point); previous = point;
        }
    }
    if(!history_.empty()&&history_.front().transmitted){dc.SetTextForeground(wxColour(255,115,118));dc.DrawText("TX AUDIO",left+FromDIP(5),top+FromDIP(2));dc.SetTextForeground(wxColour(177,185,194));}
    const int step=endHz-startHz_<=500?100:500;
    for (int hz = (startHz_/step+1)*step; hz < endHz; hz += step) {
        const int x = xAt(hz);
        dc.SetPen(wxPen(wxColour(18, 34, 68)));
        dc.DrawLine(x, spectrumBottom + 1, x, bottom);
        dc.SetPen(wxPen(wxColour(178, 187, 200)));
        dc.DrawLine(x, bottom, x, bottom + FromDIP(5));
        dc.DrawText(wxString::Format("%d", hz), x - FromDIP(14), bottom + FromDIP(9));
    }
    dc.DrawText("Hz", right - FromDIP(10), bottom + FromDIP(9));
    dc.DrawText("dB", FromDIP(5), top + FromDIP(12));
    for (int i = 0; i < 4; ++i) {
        const int y = top + i * (spectrumBottom - top) / 3;
        const auto tick = wxString::Format("%d", -i * 30);
        dc.DrawText(tick, left - FromDIP(7) - dc.GetTextExtent(tick).x, y - FromDIP(6));
    }
    dc.SetPen(wxPen(wxColour(90, 104, 128)));
    dc.DrawLine(left, spectrumBottom, right, spectrumBottom);
    for(const auto& mark:marks_)if(mark.offsetHz>=startHz_&&mark.offsetHz<=endHz){dc.SetPen(wxPen(mark.decoded?wxColour(245,73,81):mark.score<10?wxColour(15,132,148):mark.score<=15?wxColour(87,222,236):wxColour(240,244,248),FromDIP(2)));dc.DrawLine(xAt(mark.offsetHz),spectrumBottom-FromDIP(4),xAt(std::min(endHz,mark.offsetHz+mode(mark.speed).bandwidthHz)),spectrumBottom-FromDIP(4));}
    if (filter_) {
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.SetPen(wxPen(wxColour(87,137,179)));
        const int lo = xAt(std::max(startHz_, filterCenter_ - width_ / 2));
        const int hi = xAt(std::min(endHz, filterCenter_ + width_ / 2));
        if (hi > lo){if(filterOpacity_){std::unique_ptr<wxGraphicsContext> graphics(wxGraphicsContext::Create(dc));if(graphics){graphics->SetPen(*wxTRANSPARENT_PEN);graphics->SetBrush(wxBrush(wxColour(87,137,179,std::clamp(filterOpacity_,0,100)*255/100)));graphics->DrawRectangle(lo,top,hi-lo,bottom-top);}}dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.SetPen(wxPen(wxColour(87,137,179)));dc.DrawRectangle(lo, top, hi - lo, bottom - top);}
    }
    if (offset_ >= startHz_ && offset_ <= endHz) {
        dc.SetPen(wxPen(wxColour(229, 213, 62), FromDIP(1)));
        dc.DrawLine(xAt(offset_), top, xAt(offset_), bottom);
        const auto text = wxString::Format("%d", offset_);
        const auto extent = dc.GetTextExtent(text);
        wxRect badge(xAt(offset_) - extent.x / 2 - FromDIP(5), bottom + FromDIP(5), extent.x + FromDIP(10), extent.y + FromDIP(2));
        dc.SetBrush(*wxBLACK_BRUSH); dc.DrawRoundedRectangle(badge, FromDIP(2));
        dc.SetTextForeground(wxColour(239, 224, 87)); dc.DrawLabel(text, badge, wxALIGN_CENTER);
    }
    const wxString label = history_.empty() ? "No audio input connected" : "";
    const auto text = dc.GetTextExtent(label);
    dc.SetTextForeground(wxColour(168, 186, 203));
    dc.DrawText(label, left + (right - left - text.x) / 2,
        spectrumBottom + (bottom - spectrumBottom - text.y) / 2);
}
}
