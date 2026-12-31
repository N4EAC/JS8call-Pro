// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/Capture.h"
#include <wx/window.h>
#include <wx/dcclient.h>
#include <wx/dcmemory.h>
#include <wx/image.h>

namespace js8pro {
bool captureWindow(wxWindow& window, const wxString& filename) {
    const auto size = window.GetClientSize();
    wxBitmap bitmap(size.x, size.y);
    wxMemoryDC target(bitmap);
    wxClientDC source(&window);
    const bool copied = target.Blit(0, 0, size.x, size.y, &source, 0, 0);
    target.SelectObject(wxNullBitmap);
    wxInitAllImageHandlers();
    return copied && bitmap.SaveFile(filename, wxBITMAP_TYPE_PNG);
}
}
