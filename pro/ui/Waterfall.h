// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wx/panel.h>
#include <functional>
#include "engine/Dsp.h"
#include <deque>
#include "core/Appearance.h"
#include "Flatten.hpp"
#include "engine/RadioEngine.h"
#include "core/PackedSpectrum.h"
#include <wx/bitmap.h>

namespace js8pro {
class Waterfall final : public wxPanel {
public:
    std::uint64_t rasterizedRows() const{return rasterizedRows_;}
    std::size_t retainedRows() const{return history_.size();}
    bool hasCanvas() const{return canvas_.IsOk();}
    bool AcceptsFocus() const override{return true;}
    int frequencyAt(int x) const;
    Waterfall(wxWindow* parent, std::function<void(int)> selectOffset);
    void setSelection(int offset, bool filter, int width);
    int selectedOffset() const {return offset_;}
    void append(SpectrumFrame frame);
    void setGain(int db) { if(gainDb_==db)return;gainDb_=db;invalidateCanvas();Refresh(false); }
    void clearData();
    void setDisplay(const UiPreferences&);
    std::string paletteText() const;
    bool setPaletteText(const std::string&);
    void setFilter(int center,int opacity){if(filterCenter_==center&&filterOpacity_==opacity)return;filterCenter_=center;filterOpacity_=opacity;Refresh(false);}
    bool loadPalette(const std::string& path);
    void releaseHiddenCanvas(){canvas_=wxNullBitmap;canvasDirty_=true;}
    void decodeMarks(std::vector<DecodeMark> marks){marks_=std::move(marks);Refresh(false);}
private:
    void paint(wxPaintEvent&);
    int offset_ = 1500;
    bool filter_ = false;
    int width_ = 120;
    std::function<void(int)> selectOffset_;
    bool selectingOffset_=false;
    std::deque<PackedSpectrum> history_;
    int gainDb_ = 0;
    int startHz_=350,endHz_=2600,average_=1,spectrumPercent_=36;
    Flatten flatten_;
    std::deque<std::vector<float>> powers_;
    std::vector<double> runningPower_;
    SpectrumFrame latest_,latestRaw_;
    std::vector<Rgb> colours_;
    std::vector<DecodeMark> marks_;
    int zero_=0,lineGain_=0,lineZero_=0,lineMode_=0,smoothing_=1,bpp_=0,filterCenter_=1500,filterOpacity_=0;
    std::vector<float> cumulative_;std::uint64_t cumulativeCount_=0;
    int visibleEnd() const;
    wxBitmap canvas_;
    std::uint64_t rasterizedRows_=0;
    bool canvasDirty_=true;
    int canvasHead_=0,canvasWidth_=0,canvasHeight_=0,canvasEndHz_=0;
    double colourGain_=1;
    void invalidateCanvas(){canvasDirty_=true;}
    void ensureCanvas(int width,int height);
    void drawRow(const PackedSpectrum&,int y);
    Rgb colorFor(float db) const;
};
}
