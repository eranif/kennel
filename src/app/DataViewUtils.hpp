#pragma once

#include <wx/dataview.h>
#include <wx/settings.h>

namespace dv {
inline void AutoSizeColumns(wxDataViewCtrl *ctrl) {
  for (unsigned int i = 0; i < ctrl->GetColumnCount(); ++i) {
    ctrl->GetColumn(i)->SetWidth(wxCOL_WIDTH_AUTOSIZE);
  }
}

// The alternate row colour from the system colours as they are now.
inline void ApplyAlternateRowColour(wxDataViewCtrl *ctrl) {
  const wxColour bg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
  const bool isDark = wxSystemSettings::GetAppearance().IsDark();
  ctrl->SetAlternateRowColour(bg.ChangeLightness(isDark ? 105 : 95));
  ctrl->Refresh();
}

// The system colours changed with the theme of the application: the colour is
// worked out again, it is not the one of the time the view was styled.
inline void OnSysColourChanged(wxSysColourChangedEvent &event) {
  event.Skip();
  if (auto *ctrl = dynamic_cast<wxDataViewCtrl *>(event.GetEventObject())) {
    ApplyAlternateRowColour(ctrl);
  }
}

inline void StylePageView(wxDataViewCtrl *ctrl) {
  if ((ctrl->GetWindowStyleFlag() & wxDV_ROW_LINES) == 0) {
    return;
  }
  ApplyAlternateRowColour(ctrl);
  // Called again for the same view (a style that is applied again): one
  // handler only.
  ctrl->Unbind(wxEVT_SYS_COLOUR_CHANGED, &OnSysColourChanged);
  ctrl->Bind(wxEVT_SYS_COLOUR_CHANGED, &OnSysColourChanged);
}
} // namespace dv
