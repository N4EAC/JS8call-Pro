// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/BlockCaret.h"
#include <wx/textctrl.h>
#include <wx/caret.h>
namespace js8pro {
bool installBlockCaret(wxTextCtrl& control){auto* caret=new wxCaret(&control,std::max(5,control.GetCharWidth()),control.GetCharHeight());control.SetCaret(caret);caret->Show();return true;}
bool hasBlockCaret(wxTextCtrl& control){return control.GetCaret()&&control.GetCaret()->GetSize().x>2;}
}
