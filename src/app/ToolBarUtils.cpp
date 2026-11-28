#include "app/ToolBarUtils.h"
#include "app/ToolBarArt.h"
#include <wx/settings.h>

namespace toolbar {
namespace {
// How much lighter than the faded image a disabled icon is on a light theme
// (100 is as it is, 200 is white).
constexpr int kLightThemeDisabledLightness = 180;

// Makes the disabled bitmaps when the bundle asks for them: whatever the scale
// of the display, the source bundle gives the bitmap.
class DisabledBundleImpl : public wxBitmapBundleImpl {
public:
  explicit DisabledBundleImpl(const wxBitmapBundle &source)
      : m_source(source) {}

  wxSize GetDefaultSize() const override { return m_source.GetDefaultSize(); }

  wxSize GetPreferredBitmapSizeAtScale(double scale) const override {
    return m_source.GetPreferredBitmapSizeAtScale(scale);
  }

  wxBitmap GetBitmap(const wxSize &size) override {
    const wxBitmap bitmap = m_source.GetBitmap(size);
    if (!bitmap.IsOk()) {
      return bitmap;
    }
    // Fade to the background: black on a dark theme, white on a light one.
    const bool dark = wxSystemSettings::GetAppearance().IsDark();
    // ConvertToDisabled() keeps the size and the scale factor: do not rescale
    // the result, that would give a blurry image on a high DPI display.
    wxBitmap disabled = bitmap.ConvertToDisabled(dark ? 50 : 150);
    if (!dark) {
      // On a light theme that is still dark (and the colours of a coloured icon
      // stay strong): lighter, so that it looks disabled.
      disabled = wxBitmap(disabled.ConvertToImage().ChangeLightness(
          kLightThemeDisabledLightness));
    }
    disabled.SetScaleFactor(bitmap.GetScaleFactor());
    return disabled;
  }

private:
  wxBitmapBundle m_source;
};
} // namespace

wxBitmapBundle MakeDisabledBundle(const wxBitmapBundle &bundle) {
  if (!bundle.IsOk()) {
    return wxBitmapBundle();
  }
  return wxBitmapBundle::FromImpl(new DisabledBundleImpl(bundle));
}

void Redraw(wxAuiToolBar *toolbar) {
  // Not before the tools are added: Realize() is called by the owner then.
  if (toolbar->GetToolCount() == 0) {
    return;
  }
  // The tool images (the disabled ones follow the theme), the sizes.
  toolbar->Realize();
  // The toolbar makes its colours and its background image again when the
  // system colours change. Without this a toolbar that is not changed by the
  // system event (it is hidden, or the style changed after it) keeps the old
  // ones until the next resize.
  wxSysColourChangedEvent event;
  event.SetEventObject(toolbar);
  toolbar->ProcessWindowEvent(event);
  toolbar->Refresh();
  if (wxWindow *parent = toolbar->GetParent()) {
    parent->SendSizeEvent(); // The toolbar may have another best size
  }
}

void ApplyStyle(wxAuiToolBar *toolbar) {
  // KennelToolBarArt draws the background that the flag of the toolbar asks for
  // (plain, or a gradient) in both themes: the flag stays as it was made.
  if (dynamic_cast<KennelToolBarArt *>(toolbar->GetArtProvider()) != nullptr) {
    Redraw(toolbar);
    return;
  }
  const long style = toolbar->GetWindowStyle();
  const bool dark = wxSystemSettings::GetAppearance().IsDark();
  const long newStyle = dark ? (style & ~wxAUI_TB_PLAIN_BACKGROUND)
                             : (style | wxAUI_TB_PLAIN_BACKGROUND);
  if (newStyle != style) {
    toolbar->SetWindowStyleFlag(newStyle);
  }
  Redraw(toolbar);
}

wxAuiToolBarItem *AddTool(wxAuiToolBar *toolbar, int toolId,
                          const wxString &label, const wxBitmapBundle &bitmap,
                          const wxString &shortHelp, wxItemKind kind) {
  const wxString help = shortHelp.empty() ? label : shortHelp;
  const wxItemKind realKind = kind == wxITEM_DROPDOWN ? wxITEM_NORMAL : kind;
  wxAuiToolBarItem *item =
      toolbar->AddTool(toolId, label, bitmap, MakeDisabledBundle(bitmap),
                       realKind, help, help, nullptr);
  if (kind == wxITEM_DROPDOWN) {
    toolbar->SetToolDropDown(toolId, true);
  }
  return item;
}

wxToolBarToolBase *AddTool(wxToolBarBase *toolbar, int toolId,
                           const wxString &label, const wxBitmapBundle &bitmap,
                           const wxString &shortHelp, wxItemKind kind) {
  const wxString help = shortHelp.empty() ? label : shortHelp;
  return toolbar->AddTool(toolId, label, bitmap, MakeDisabledBundle(bitmap),
                          kind, help, help, nullptr);
}

} // namespace toolbar
