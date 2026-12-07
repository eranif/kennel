#include "app/SignatureHelpPopup.hpp"

#include "app/PopupStyle.hpp"

#include <algorithm>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/display.h>
#include <wx/settings.h>

namespace {
// The widest that the text may be before it wraps, in DIP.
constexpr int kMaxTextWidthDip = 600;
// The space around the text, in DIP.
constexpr int kPaddingDip = 6;
// The frame around the text (the border of the sizer of the base class), in
// DIP.
constexpr int kBorderDip = 1;
} // namespace

SignatureHelpPopup::SignatureHelpPopup(wxWindow *parent)
    : SignatureHelpPopupBase(parent) {
  m_panelText->SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
}

SignatureHelpPopup::~SignatureHelpPopup() = default;

void SignatureHelpPopup::SetSignatures(const LspSignatures &signatures) {
  const bool same =
      std::equal(m_signatures.items.begin(), m_signatures.items.end(),
                 signatures.items.begin(), signatures.items.end(),
                 [](const LspSignature &a, const LspSignature &b) {
                   return a.label == b.label;
                 });
  m_chosenByUser = m_chosenByUser && same && IsShown();
  const int active = m_chosenByUser ? m_signatures.active : signatures.active;
  m_signatures = signatures;
  m_signatures.active = active;
}

void SignatureHelpPopup::MoveSelection(int delta) {
  const int count = static_cast<int>(m_signatures.items.size());
  if (count > 0) {
    m_signatures.active = (m_signatures.active + delta + count) % count;
    m_chosenByUser = true;
  }
}

SignatureText SignatureHelpPopup::GetText() const {
  if (m_signatures.items.empty()) {
    return {wxEmptyString, 0, 0};
  }
  const LspSignature &signature = m_signatures.items[m_signatures.active];
  const wxString counter =
      HasOverloads() ? wxString::Format("%d/%zu  ", m_signatures.active + 1,
                                        m_signatures.items.size())
                     : wxString();
  return {counter + signature.label,
          counter.length() + signature.parameterStart,
          counter.length() + signature.parameterEnd};
}

wxSize SignatureHelpPopup::GetBestPopupSize() const {
  wxClientDC dc(m_panelText);
  dc.SetFont(m_panelText->GetFont());
  const wxSize text = GetText().Measure(dc, FromDIP(kMaxTextWidthDip));
  const int around = 2 * FromDIP(kPaddingDip + kBorderDip);
  return text + wxSize(around, around);
}

wxPoint SignatureHelpPopup::GetPopupPosition(const wxRect &line,
                                             const wxSize &size) const {
  const int index = wxDisplay::GetFromWindow(GetParent());
  const wxRect screen =
      wxDisplay(index == wxNOT_FOUND ? 0 : index).GetClientArea();
  wxPoint where{IsShown() ? GetScreenPosition().x : line.GetLeft(),
                line.GetTop() - size.y};
  if (where.y < screen.GetTop()) {
    where.y = line.GetBottom() + 1; // No room above the line
  }
  where.x = std::min(where.x, screen.GetRight() - size.x);
  return where;
}

void SignatureHelpPopup::ShowAt(const wxRect &line) {
  const wxSize size = GetBestPopupSize();
  SetSize(wxRect(GetPopupPosition(line, size), size));
  Layout();
  Show();
  m_panelText->Refresh();
  if (!m_styled) {
    m_styled = true;
    StylePopupWindow(this);
  }
}

void SignatureHelpPopup::OnPaint(wxPaintEvent &) {
  wxAutoBufferedPaintDC dc(m_panelText);
  dc.SetBackground(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
  dc.Clear();
  dc.SetFont(m_panelText->GetFont());
  dc.SetTextForeground(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOXTEXT));
  const int padding = FromDIP(kPaddingDip);
  GetText().Draw(dc, {padding, padding}, FromDIP(kMaxTextWidthDip));
}
