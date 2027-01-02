// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/WorldMap.h"
#include "ui/Capture.h"
#include "core/MapLayers.h"
#include "services/MapTiles.h"
#include <wx/mstream.h>
#include <wx/log.h>
#include <wx/hyperlink.h>
#include <future>
#include <QDateTime>
#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <wx/dcmemory.h>
#include <wx/choice.h>
#include <wx/tglbtn.h>
#include <wx/wrapsizer.h>
#include <wx/filedlg.h>
#include <wx/stdpaths.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <cstring>
namespace js8pro {
namespace {
wxColour accent(int theme){return std::array<wxColour,4>{wxColour(246,104,108),wxColour(94,220,239),wxColour(211,218,225),wxColour(114,226,149)}[std::clamp(theme,0,3)];}
const wxColour back(8,14,20),text(232,240,246),yellow(255,222,87),cyan(68,227,255),heart(255,115,145);
}
class MapCanvas final:public wxPanel {
public:
    StationMap& state;std::function<void()> changed;std::vector<std::vector<GeoPoint>> outlines;MapView view,cached;wxBitmap background;int cachedTheme=-1,cachedLayers=-1;
    struct Zone{wxString label;std::vector<GeoPoint> ring;};std::vector<Zone> zones;
    bool offline;wxString cachePath;std::map<std::string,wxImage> tiles;std::map<std::string,std::int64_t> failures;std::future<QByteArray> tileJob;std::string tileKey;QUrl tileRequest;wxTimer tileTimer;bool drag=false;wxPoint previous;
    MapCanvas(wxWindow* parent,StationMap& s,std::function<void()> fn,bool isolated,const wxString& cache):wxPanel(parent),state(s),changed(std::move(fn)),offline(isolated),cachePath(cache),tileTimer(this){
        SetBackgroundStyle(wxBG_STYLE_PAINT);SetMinSize(FromDIP(wxSize(420,240)));SetToolTip("Wheel to zoom; drag to pan. AUTO ZOOM restores automatic framing.");
        auto file=std::filesystem::path(wxStandardPaths::Get().GetResourcesDir().ToStdString())/"Map/world-50m.txt";
        if(!std::filesystem::exists(file))file=std::filesystem::path(__FILE__).parent_path().parent_path()/"assets/map/world-50m.txt";
        std::ifstream input(file);std::string line;while(std::getline(input,line)){std::istringstream row(line);std::vector<GeoPoint> ring;double lon,lat;char comma;while(row>>lon>>comma>>lat)ring.push_back({lon,lat});if(ring.size()>1)outlines.push_back(std::move(ring));}
        std::ifstream tz(file.parent_path()/"timezones-10m.txt");while(std::getline(tz,line)){const auto sep=line.find('|'),second=line.find('|',sep+1);if(sep==std::string::npos||second==std::string::npos)continue;Zone zone;zone.label=wxString::FromUTF8(line.substr(0,sep));std::istringstream row(line.substr(second+1));double lon,lat;char comma;while(row>>lon>>comma>>lat)zone.ring.push_back({lon,lat});if(zone.ring.size()>2)zones.push_back(std::move(zone));}
        Bind(wxEVT_TIMER,[this](wxTimerEvent&){pollTiles();});tileTimer.Start(180);
        Bind(wxEVT_PAINT,[this](wxPaintEvent&){wxAutoBufferedPaintDC dc(this);draw(dc);});
        Bind(wxEVT_SIZE,[this](wxSizeEvent& e){background=wxBitmap{};Refresh(false);e.Skip();});
        Bind(wxEVT_MOUSEWHEEL,[this](wxMouseEvent& e){if(!e.GetWheelRotation()||e.GetWheelAxis()!=wxMOUSE_WHEEL_VERTICAL)return;frame();const auto size=GetClientSize();if(size.x<1||size.y<1)return;const double x=(e.GetX()-size.x/2.)/size.x,y=(size.y/2.-e.GetY())/size.x;const double old=view.span;view.span=std::clamp(old*(e.GetWheelRotation()>0?.75:1.333333),.001,std::max(360.,180.*size.x/size.y));view.lon=std::remainder(view.lon+x*(old-view.span),360.);view.lat=std::clamp(view.lat+y*(old-view.span),-85.,85.);manual();});
        Bind(wxEVT_LEFT_DOWN,[this](wxMouseEvent& e){frame();drag=true;previous=e.GetPosition();CaptureMouse();SetCursor(wxCursor(wxCURSOR_HAND));});
        Bind(wxEVT_MOTION,[this](wxMouseEvent& e){if(!drag)return;const auto delta=e.GetPosition()-previous;previous=e.GetPosition();const double per=view.span/std::max(1,GetClientSize().x);view.lon=std::remainder(view.lon-delta.x*per,360.);view.lat=std::clamp(view.lat+delta.y*per,-85.,85.);manual();});
        Bind(wxEVT_LEFT_UP,[this](wxMouseEvent&){drag=false;if(HasCapture())ReleaseMouse();SetCursor(wxNullCursor);});Bind(wxEVT_MOUSE_CAPTURE_LOST,[this](wxMouseCaptureLostEvent&){drag=false;});
    }
    std::string key(const StreetTile& tile) const{return state.tileUrl+"|"+tile.key();}
    void pollTiles(){
        if(tileJob.valid()&&tileJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){try{const auto bytes=tileJob.get();wxMemoryInputStream stream(bytes.constData(),bytes.size());wxImage image;{wxLogNull quiet;image.LoadFile(stream,wxBITMAP_TYPE_PNG);}if(!image.IsOk()||image.GetWidth()!=256||image.GetHeight()!=256){discardMapTile(tileRequest,QString::fromStdString(cachePath.ToStdString()));throw std::runtime_error("Malformed street tile raster");}if(image.IsOk()){if(tiles.size()>=80)tiles.erase(tiles.begin());tiles[tileKey]=image;background=wxBitmap{};if(IsShownOnScreen())Refresh(false);}}catch(...){failures[tileKey]=QDateTime::currentMSecsSinceEpoch()+60000;background=wxBitmap{};if(IsShownOnScreen())Refresh(false);}if(failures.size()>160)failures.clear();}
        if(offline||!IsShownOnScreen()||!state.streets||tileJob.valid())return;frame();const auto size=GetClientSize();for(const auto& tile:visibleStreetTiles(view,size.x,size.y)){
            const auto id=key(tile);if(tiles.contains(id)||(failures.contains(id)&&failures[id]>QDateTime::currentMSecsSinceEpoch()))continue;auto url=wxString::FromUTF8(state.tileUrl);url.Replace("{z}",wxString::Format("%d",tile.z));url.Replace("{x}",wxString::Format("%d",tile.x));url.Replace("{y}",wxString::Format("%d",tile.y));tileKey=id;tileRequest=QUrl(QString::fromStdString(url.ToStdString()));const auto cache=QString::fromStdString(cachePath.ToStdString());tileJob=std::async(std::launch::async,[url,cache]{return fetchMapTile(QUrl(QString::fromStdString(url.ToStdString())),cache);});break;
        }
    }
    void streets(wxDC& dc){if(!state.streets)return;const auto size=GetClientSize();const double scale=double(size.x)/view.span;const auto ink=accent(state.theme);
        for(const auto& tile:visibleStreetTiles(view,size.x,size.y)){auto found=tiles.find(key(tile));if(found==tiles.end())continue;const auto& image=found->second;const int x0=int(std::floor((tile.west-view.lon+view.span/2)*scale)),x1=int(std::ceil((tile.east-view.lon+view.span/2)*scale)),y0=project({view.lon,tile.north}).y,y1=project({view.lon,tile.south}).y;const int left=std::max(0,x0),right=std::min(size.x,x1),top=std::max(0,y0),bottom=std::min(size.y,y1);if(right<=left||bottom<=top)continue;wxImage patch(right-left,bottom-top);auto* out=patch.GetData();const auto* in=image.GetData();
            for(int y=top;y<bottom;++y){const double lat=view.lat+(size.y/2.-y)/scale;const int sy=std::clamp(int((mapMercator(lat)*(1<<tile.z)-tile.y)*256),0,255);for(int x=left;x<right;++x){const int sx=std::clamp(int(double(x-x0)*256/std::max(1,x1-x0)),0,255);const auto* src=in+(sy*256+sx)*3;const double density=std::pow(1-(.299*src[0]+.587*src[1]+.114*src[2])/255,.7);auto* dst=out+((y-top)*(right-left)+x-left)*3;dst[0]=back.Red()+(ink.Red()-back.Red())*density;dst[1]=back.Green()+(ink.Green()-back.Green())*density;dst[2]=back.Blue()+(ink.Blue()-back.Blue())*density;}}
            dc.DrawBitmap(wxBitmap(patch),left,top);
        }
    }
    void layers(wxDC& dc){const auto size=GetClientSize();const auto ink=accent(state.theme);dc.SetFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE));
        if(state.timezones){dc.SetPen(wxPen(wxColour(181,140,213),1,wxPENSTYLE_SHORT_DASH));dc.SetTextForeground(wxColour(222,193,246));std::vector<wxRect> used;for(const auto& zone:zones){std::vector<wxPoint> points;for(const auto p:zone.ring){auto at=project(p);if(!points.empty()&&std::abs(at.x-points.back().x)>size.x*.6){if(points.size()>1)dc.DrawLines(points.size(),points.data());points.clear();}points.push_back(at);}if(points.size()>1)dc.DrawLines(points.size(),points.data());if(zone.ring.empty())continue;double lon=0,lat=0;for(const auto p:zone.ring){lon+=std::remainder(p.lon-view.lon,360.);lat+=p.lat;}auto center=project({view.lon+lon/zone.ring.size(),lat/zone.ring.size()});auto extent=dc.GetTextExtent(zone.label);wxRect box(center,extent);if(box.x<0||box.y<25||box.GetRight()>size.x||box.GetBottom()>size.y-35)continue;bool free=true;for(const auto& old:used)if(old.Intersects(box.Inflate(8,4))){free=false;break;}if(free){dc.DrawText(zone.label,center);used.push_back(box);}}}
        if(state.gridLayer){int pairs=1;for(int next=2;next<=4;++next){const double cell=next==2?2:next==3?2./24:2./240;if(cell*size.x/view.span<70)break;pairs=next;}const double dx=pairs==1?20:pairs==2?2:pairs==3?2./24:2./240,dy=dx/2;const double half=view.span*size.y/size.x/2,left=view.lon-view.span/2,top=view.lat+half,bottom=view.lat-half;dc.SetPen(wxPen(wxColour(ink.Red()/2,ink.Green()/2,ink.Blue()/2),1,wxPENSTYLE_DOT));dc.SetTextForeground(ink);
            for(double lon=std::floor(left/dx)*dx;lon<=left+view.span;lon+=dx){const int x=int((lon-left)*size.x/view.span);dc.DrawLine(x,0,x,size.y);}
            for(double lat=std::max(-90.,std::floor(bottom/dy)*dy);lat<=std::min(90.,top);lat+=dy){const auto p=project({view.lon,lat});dc.DrawLine(0,p.y,size.x,p.y);}
            for(double lon=std::floor(left/dx)*dx;lon<left+view.span;lon+=dx)for(double lat=std::max(-90.,std::floor(bottom/dy)*dy);lat<std::min(90.,top);lat+=dy){const auto p=project({lon+dx/2,lat+dy/2});if(p.x<5||p.y<5||p.x>size.x-60||p.y>size.y-25)continue;if(dx*size.x/view.span>60&&dy*size.x/view.span>18)dc.DrawText(wxString::FromUTF8(mapLocator({lon+dx/2,lat+dy/2},pairs)),p);}
        }
    }
    void manual(){state.manual=true;state.autoZoom=false;state.focus.reset();++state.revision;changed();Refresh(false);}
    void frame(){if(!state.manual){const auto size=GetClientSize();view=state.fitted(double(size.x)/std::max(1,size.y));}}
    wxPoint project(GeoPoint p) const {const auto size=GetClientSize();const double per=std::max(1,size.x)/view.span;return {int(std::clamp(size.x/2.+std::remainder(p.lon-view.lon,360.)*per,-1e7,1e7)),int(std::clamp(size.y/2.-(p.lat-view.lat)*per,-1e7,1e7))};}
    void base(){frame();const auto size=GetClientSize();if(size.x<1||size.y<1)return;if(background.IsOk()&&background.GetLogicalSize()==size&&cached.lon==view.lon&&cached.lat==view.lat&&cached.span==view.span&&cachedTheme==state.theme&&cachedLayers==(int(state.streets)|int(state.gridLayer)<<1|int(state.timezones)<<2))return;
        background.CreateWithDIPSize(size,GetDPIScaleFactor());wxMemoryDC dc(background);dc.SetBackground(wxBrush(back));dc.Clear();const auto ink=accent(state.theme);dc.SetPen(wxPen(wxColour(ink.Red()/4,ink.Green()/4,ink.Blue()/4)));dc.SetBrush(*wxTRANSPARENT_BRUSH);
        const int step=view.span<30?5:view.span<100?10:30;for(int lat=-90;lat<=90;lat+=step){const auto p=project({view.lon,double(lat)});dc.DrawLine(0,p.y,size.x,p.y);}for(int lon=-180;lon<180;lon+=step){const auto p=project({double(lon),view.lat});dc.DrawLine(p.x,0,p.x,size.y);}
        dc.SetPen(wxPen(wxColour(ink.Red()*2/3,ink.Green()*2/3,ink.Blue()*2/3),1));
        for(const auto& ring:outlines){std::vector<wxPoint> points;const auto flush=[&]{if(points.size()>1)dc.DrawLines(points.size(),points.data());points.clear();};wxPoint last;for(const auto p:ring){auto point=project(p);if(!points.empty()&&std::abs(point.x-last.x)>size.x*.6)flush();if(points.empty()||point!=last)points.push_back(point);last=point;}flush();}
        streets(dc);layers(dc);
        if(state.streets&&!visibleStreetTiles(view,size.x,size.y).empty()&&tiles.empty()){dc.SetTextForeground(text);dc.DrawText(failures.empty()?"LOADING STREET DETAIL…":"STREET DETAIL UNAVAILABLE · OFFLINE OUTLINES SHOWN",FromDIP(10),FromDIP(30));}
        if(state.gridLayer){dc.SetFont(wxFontInfo(10).Family(wxFONTFAMILY_TELETYPE));dc.SetTextForeground(ink);dc.DrawText("GRID "+wxString::FromUTF8(mapLocator({view.lon,view.lat},4)),FromDIP(10),FromDIP(10));}
        dc.SetFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE));dc.SetTextForeground(ink);dc.DrawText("N",size.x-FromDIP(22),FromDIP(10));dc.DrawText(outlines.empty()?"MAP DATA UNAVAILABLE":"NATURAL EARTH · OFFLINE",FromDIP(10),size.y-FromDIP(22));dc.SelectObject(wxNullBitmap);cached=view;cachedTheme=state.theme;cachedLayers=int(state.streets)|int(state.gridLayer)<<1|int(state.timezones)<<2;
    }
    void draw(wxDC& dc){base();if(!background.IsOk())return;dc.DrawBitmap(background,0,0);const auto size=GetClientSize();std::optional<wxPoint> own;if(auto p=gridLocation(state.ownGrid))own=project(*p);dc.SetFont(wxFontInfo(10).Family(wxFONTFAMILY_TELETYPE));
        if(own){dc.SetPen(wxPen(wxColour(158,143,57),1));for(const auto& [call,s]:state.stations)if(s.located&&s.contact){const auto p=project(s.location);const double scale=double(size.x)/view.span;const auto home=gridLocation(state.ownGrid);const int end=own->x+std::remainder(s.location.lon-home->lon,360.)*scale;for(int wrap=-1;wrap<=1;++wrap){const int shift=wrap*360*scale;dc.DrawLine(own->x+shift,own->y,end+shift,p.y);}}}
        std::vector<wxRect> labels;
        const auto tag=[&](wxPoint p,const wxString& label,wxColour color){auto extent=dc.GetTextExtent(label);wxRect box(p.x+FromDIP(9),p.y-extent.y-FromDIP(3),extent.x+4,extent.y+2);for(int n=0;n<8;++n){bool overlap=false;for(const auto& old:labels)if(old.Intersects(box)){overlap=true;break;}if(!overlap)break;box.y+=extent.y+2;}box.x=std::clamp(box.x,0,std::max(0,size.x-box.width));box.y=std::clamp(box.y,0,std::max(0,size.y-box.height));labels.push_back(box);dc.SetPen(*wxTRANSPARENT_PEN);dc.SetBrush(wxBrush(back));dc.DrawRectangle(box);dc.SetTextForeground(color);dc.DrawText(label,box.x+2,box.y+1);};
        for(const auto& [call,s]:state.stations){if(!s.located)continue;const auto p=project(s.location);if(p.x<0||p.y<0||p.x>size.x||p.y>size.y)continue;dc.SetPen(wxPen(s.contact?yellow:s.cq?cyan:s.heartbeat?heart:yellow,2));dc.SetBrush(wxBrush(s.contact?yellow:s.cq?cyan:s.heartbeat?heart:yellow));
            if(!s.contact&&s.heartbeat){static const char* rows[]={"0110110","1111111","1111111","0111110","0011100","0001000"};const int pixel=std::max(1,FromDIP(2));for(int y=0;y<6;++y)for(int x=0;x<7;++x)if(rows[y][x]=='1')dc.DrawRectangle(p.x+(x-3)*pixel,p.y+(y-3)*pixel,pixel,pixel);}
            else if(!s.contact&&s.cq){const int u=std::max(1,FromDIP(2));dc.DrawCircle(p.x,p.y-4*u,2*u);dc.DrawLine(p.x,p.y-2*u,p.x,p.y+2*u);dc.DrawLine(p.x-3*u,p.y-u,p.x+3*u,p.y-u);dc.DrawLine(p.x,p.y+2*u,p.x-2*u,p.y+5*u);dc.DrawLine(p.x,p.y+2*u,p.x+2*u,p.y+5*u);}
            else{const int u=FromDIP(6);wxPoint triangle[]={{p.x,p.y-u},{p.x-u,p.y+u},{p.x+u,p.y+u}};dc.DrawPolygon(3,triangle);}tag(p,wxString::FromUTF8(call),s.contact?yellow:s.cq?cyan:text);
        }
        if(own){dc.SetPen(wxPen(text,2));dc.SetBrush(*wxTRANSPARENT_BRUSH);dc.DrawCircle(*own,FromDIP(5));dc.DrawLine(own->x-FromDIP(9),own->y,own->x+FromDIP(9),own->y);dc.DrawLine(own->x,own->y-FromDIP(9),own->x,own->y+FromDIP(9));tag(*own,wxString::FromUTF8(state.ownCall.empty()?"MY STATION":state.ownCall),text);}
    }
};
WorldMap::WorldMap(wxWindow* parent,StationMap& state,std::function<void()> changed,bool offline,const wxString& cache):wxFrame(parent,wxID_ANY,"JS8call Pro · Station Map",wxDefaultPosition,wxSize(1040,650)),state_(state),changed_(std::move(changed)){
    SetMinSize(FromDIP(wxSize(640,420)));SetBackgroundColour(back);SetForegroundColour(text);auto* root=new wxBoxSizer(wxVERTICAL);auto* tools=new wxWrapSizer(wxHORIZONTAL,wxREMOVE_LEADING_SPACES);auto* enabled=new wxCheckBox(this,wxID_ANY,"ENABLED");enabled_=enabled;tools->Add(enabled,0,wxALL|wxALIGN_CENTER_VERTICAL,FromDIP(8));auto* automatic=new wxToggleButton(this,wxID_ANY,"AUTO ZOOM");automatic_=automatic;tools->Add(automatic,0,wxALL,FromDIP(5));auto* choice=new wxChoice(this,wxID_ANY);theme_=choice;for(const auto name:{"RED","CYAN","GRAY","GREEN"})choice->Append(name);tools->Add(choice,0,wxALL,FromDIP(5));
    const auto toggle=[&](const char* title,wxWindow*& field,bool StationMap::*member){auto* box=new wxCheckBox(this,wxID_ANY,title);field=box;tools->Add(box,0,wxALL|wxALIGN_CENTER_VERTICAL,FromDIP(6));box->Bind(wxEVT_CHECKBOX,[this,member](wxCommandEvent& e){state_.*member=e.IsChecked();canvas_->background=wxBitmap{};synchronize();changed_();});};toggle("STREETS",streets_,&StationMap::streets);toggle("GRID",grid_,&StationMap::gridLayer);toggle("TIME ZONES",zones_,&StationMap::timezones);
    const auto button=[&](const char* title,auto fn){auto* b=new wxButton(this,wxID_ANY,title);tools->Add(b,0,wxALL,FromDIP(5));b->Bind(wxEVT_BUTTON,fn);};
    button("RESET VIEW",[this](wxCommandEvent&){state_.overview();synchronize();changed_();});button("CLEAR",[this](wxCommandEvent&){state_.clear();state_.overview();synchronize();});button("SCREENSHOT",[this](wxCommandEvent&){wxFileDialog file(this,"Save map screenshot",{},"JS8call-Pro-map.png","PNG image|*.png",wxFD_SAVE|wxFD_OVERWRITE_PROMPT);if(file.ShowModal()==wxID_OK&&!screenshot(file.GetPath()))wxMessageBox("Could not save the map screenshot.","Station Map",wxOK|wxICON_ERROR,this);});root->Add(tools,0,wxEXPAND);
    button("TILE SOURCE",[this](wxCommandEvent&){wxTextEntryDialog dialog(this,"HTTPS PNG tile URL with {z}, {x}, {y}. Only visible tiles are loaded.","Street map source",wxString::FromUTF8(state_.tileUrl));if(dialog.ShowModal()!=wxID_OK)return;const auto value=dialog.GetValue();auto sample=value;sample.Replace("{z}","6");sample.Replace("{x}","1");sample.Replace("{y}","1");QUrl url(QString::fromStdString(sample.ToStdString()));if(!value.Contains("{z}")||!value.Contains("{x}")||!value.Contains("{y}")||!url.isValid()||url.scheme()!="https"||!url.userInfo().isEmpty()){wxMessageBox("Enter an HTTPS tile template containing {z}, {x} and {y}.","Street map source",wxOK|wxICON_INFORMATION,this);return;}state_.tileUrl=value.ToStdString();canvas_->background=wxBitmap{};synchronize();changed_();});
    canvas_=new MapCanvas(this,state_,[this]{synchronize();changed_();},offline,cache);root->Add(canvas_,1,wxEXPAND);auto* summary=new wxStaticText(this,wxID_ANY,"");summary_=summary;root->Add(summary,0,wxALL,FromDIP(8));auto* credit=new wxHyperlinkCtrl(this,wxID_ANY,"© OpenStreetMap contributors · ODbL · Roads/place names online when zoomed in","https://www.openstreetmap.org/copyright");credit->SetNormalColour(text);credit->SetVisitedColour(text);root->Add(credit,0,wxLEFT|wxRIGHT|wxBOTTOM,FromDIP(8));SetSizer(root);
    enabled->Bind(wxEVT_CHECKBOX,[this](wxCommandEvent& e){state_.enabled=e.IsChecked();synchronize();changed_();});automatic->Bind(wxEVT_TOGGLEBUTTON,[this](wxCommandEvent& e){state_.setAutomatic(e.IsChecked());synchronize();changed_();});choice->Bind(wxEVT_CHOICE,[this](wxCommandEvent& e){state_.theme=e.GetSelection();canvas_->background=wxBitmap{};synchronize();changed_();});
    Bind(wxEVT_SIZE,[this](wxSizeEvent& e){e.Skip();CallAfter([this]{synchronize();});});
    Bind(wxEVT_CLOSE_WINDOW,[this](wxCloseEvent& e){if(e.CanVeto()){Hide();e.Veto();}else e.Skip();});synchronize();CentreOnParent();
}
void WorldMap::synchronize(){static_cast<wxCheckBox*>(streets_)->SetValue(state_.streets);static_cast<wxCheckBox*>(grid_)->SetValue(state_.gridLayer);static_cast<wxCheckBox*>(zones_)->SetValue(state_.timezones);static_cast<wxCheckBox*>(enabled_)->SetValue(state_.enabled);static_cast<wxToggleButton*>(automatic_)->SetValue(state_.autoZoom&&!state_.manual);static_cast<wxChoice*>(theme_)->SetSelection(std::clamp(state_.theme,0,3));std::size_t located=0;for(const auto& [call,s]:state_.stations)located+=s.located;static_cast<wxStaticText*>(summary_)->SetLabel(wxString::Format("%s · %zu MAPPED · %zu AWAITING GRID · %s",state_.enabled?"COLLECTING":"PAUSED",located,state_.stations.size()-located,state_.manual?"MANUAL VIEW":state_.focus?"STATION FOCUS · 4 s":"ALL STATIONS")+(state_.timezones?" · TIME ZONES: STANDARD UTC OFFSETS; DST VARIES":"")+"\n△ CONTACT / STATION   ♥ HEARTBEAT   CQ CYAN FIGURE");static_cast<wxStaticText*>(summary_)->Wrap(std::max(180,GetClientSize().x-FromDIP(20)));Layout();for(auto* child:GetChildren()){child->SetForegroundColour(text);child->SetBackgroundColour(back);}if(IsShown())canvas_->Refresh(false);}
bool WorldMap::interactionCheck(){
    const auto saved=state_;const auto old=canvas_->view;canvas_->frame();wxMouseEvent wheel(wxEVT_MOUSEWHEEL);wheel.m_wheelRotation=120;wheel.SetPosition({canvas_->GetClientSize().x/2,canvas_->GetClientSize().y/2});canvas_->GetEventHandler()->ProcessEvent(wheel);
    const bool manual=state_.manual&&!state_.autoZoom;const auto locked=canvas_->view;
    Activity a;a.from="JA1ABC";a.grid="PM95";a.command=" CQ";a.complete=true;a.messageId=888;a.lastUtcMs=a.utcMs=100000;state_.receive(a,100000);canvas_->frame();const bool fixed=canvas_->view.lon==locked.lon&&canvas_->view.lat==locked.lat&&canvas_->view.span==locked.span&&!state_.focus;
    state_.setAutomatic(true);a.messageId++;state_.receive(a,101000);canvas_->frame();const bool focused=state_.focus&&state_.focusUntil==105000&&!state_.manual;state_.tick(105000);canvas_->frame();const bool returned=!state_.focus;
    state_=saved;canvas_->view=old;canvas_->background=wxBitmap{};synchronize();return manual&&fixed&&focused&&returned;
}
bool WorldMap::layerCheck(const wxString& path){
    if(canvas_->zones.empty()||canvas_->outlines.empty())return false;const auto saved=state_;const auto old=canvas_->view;state_.manual=true;state_.autoZoom=false;state_.streets=true;state_.gridLayer=true;state_.timezones=true;canvas_->view={-85,33.5,.004};
    wxBitmap fixture(256,256);{wxMemoryDC dc(fixture);dc.SetBackground(*wxWHITE_BRUSH);dc.Clear();dc.SetPen(wxPen(wxColour(90,90,90),7));dc.DrawLine(0,100,256,100);dc.DrawLine(140,0,140,256);dc.SetTextForeground(*wxBLACK);dc.SetFont(wxFontInfo(12));dc.DrawText("TEST ROAD",12,70);dc.DrawText("TEST TOWN",15,20);}
    for(const auto& tile:visibleStreetTiles(canvas_->view,canvas_->GetClientSize().x,canvas_->GetClientSize().y))canvas_->tiles[canvas_->key(tile)]=fixture.ConvertToImage();canvas_->background=wxBitmap{};canvas_->base();const auto streets=canvas_->background.ConvertToImage();state_.streets=false;canvas_->base();const auto plain=canvas_->background.ConvertToImage();const bool different=streets.IsOk()&&plain.IsOk()&&std::memcmp(streets.GetData(),plain.GetData(),streets.GetWidth()*streets.GetHeight()*3)!=0;state_.streets=true;canvas_->background=wxBitmap{};synchronize();canvas_->Update();bool savedImage=path.empty()||screenshot(path);
    bool malformedBackoff=false;if(canvas_->offline&&!canvas_->tileJob.valid()){
        const std::string id="offline-invalid-raster";std::promise<QByteArray> bad;canvas_->tileJob=bad.get_future();canvas_->tileKey=id;canvas_->tileRequest=QUrl{};bad.set_value(QByteArray::fromHex("89504e470d0a1a0a0000000d494844520000010000000100080200000000000000"));canvas_->pollTiles();malformedBackoff=canvas_->failures.contains(id)&&!canvas_->tileJob.valid()&&!canvas_->tiles.contains(id);canvas_->failures.erase(id);
    }
    state_=saved;canvas_->view=old;canvas_->tiles.clear();canvas_->background=wxBitmap{};synchronize();return different&&savedImage&&malformedBackoff;
}
bool WorldMap::screenshot(const wxString& path){return captureWindow(*this,path);}
}
