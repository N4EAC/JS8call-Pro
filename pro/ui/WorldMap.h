// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/StationMap.h"
#include <wx/frame.h>
#include <functional>
namespace js8pro {
class MapCanvas;
class WorldMap final:public wxFrame {
public:
    WorldMap(wxWindow*,StationMap&,std::function<void()> changed,bool offline=false,const wxString& cache={});
    void synchronize();
    bool interactionCheck();
    bool layerCheck(const wxString& screenshotPath={});
    bool screenshot(const wxString& path);
private:
    StationMap& state_;MapCanvas* canvas_;std::function<void()> changed_;
    wxWindow* streets_;wxWindow* grid_;wxWindow* zones_;
    wxWindow* enabled_;wxWindow* automatic_;wxWindow* theme_;wxWindow* summary_;
};
}
