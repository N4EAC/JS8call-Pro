// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/panel.h>
#include <functional>
#include "engine/Dsp.h"
#include <deque>
#include "core/Appearance.h"
#include "Flatten.hpp"
#include "engine/RadioEngine.h"

namespace js8pro {
class Waterfall final : public wxPanel {
public:
    bool AcceptsFocus() const override{return true;}
    int frequencyAt(int x) const;
    Waterfall(wxWindow* parent, std::function<void(int)> selectOffset);
    void setSelection(int offset, bool filter, int width);
    int selectedOffset() const {return offset_;}
    void append(SpectrumFrame frame);
    void setGain(int db) { gainDb_ = db; Refresh(); }
    void clearData() { history_.clear();raw_.clear();cumulative_.clear();cumulativeCount_=0; Refresh(); }
    void setDisplay(const UiPreferences&);
    std::string paletteText() const;
    bool setPaletteText(const std::string&);
    void setFilter(int center,int opacity){filterCenter_=center;filterOpacity_=opacity;Refresh();}
    bool loadPalette(const std::string& path);
    void decodeMarks(std::vector<DecodeMark> marks){marks_=std::move(marks);Refresh(false);}
private:
    void paint(wxPaintEvent&);
    int offset_ = 1500;
    bool filter_ = false;
    int width_ = 120;
    std::function<void(int)> selectOffset_;
    std::deque<SpectrumFrame> history_;
    int gainDb_ = 0;
    int startHz_=350,endHz_=2600,average_=1,spectrumPercent_=36;
    Flatten flatten_;
    std::deque<std::vector<float>> raw_;
    std::vector<Rgb> colours_;
    std::vector<DecodeMark> marks_;
    int zero_=0,lineGain_=0,lineZero_=0,lineMode_=0,smoothing_=1,bpp_=0,filterCenter_=1500,filterOpacity_=0;
    std::vector<float> cumulative_;std::uint64_t cumulativeCount_=0;
    int visibleEnd() const;
};
}
