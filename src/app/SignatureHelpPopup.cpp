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

wxRect SignatureHelpPopup::GetWorkArea() const {
  const int index = wxDisplay::GetFromWindow(GetParent());
  return wxDisplay(index == wxNOT_FOUND ? 0 : index).GetClientArea();
}

int SignatureHelpPopup::GetMaxTextWidth() const {
  const int around = 2 * FromDIP(kPaddingDip + kBorderDip);
  return std::min(FromDIP(kMaxTextWidthDip), GetWorkArea().width - around);
}

wxSize SignatureHelpPopup::GetBestPopupSize() const {
  wxClientDC dc(m_panelText);
  dc.SetFont(m_panelText->GetFont());
  const wxSize text = GetText().Measure(dc, GetMaxTextWidth());
  const int around = 2 * FromDIP(kPaddingDip + kBorderDip);
  return text + wxSize(around, around);
}

wxRect SignatureHelpPopup::GetPopupRect(const wxRect &line, wxSize size) const {
  const wxRect screen = GetWorkArea();
  const int above = line.GetTop() - screen.GetTop();
  const int below = screen.GetBottom() - line.GetBottom();
  // Above the line; below when only that has the room, or has more of it.
  const bool isAbove = size.y <= above || (size.y > below && above >= below);
  size.y = std::min(size.y, isAbove ? above : below);
  const int wanted = IsShown() ? GetScreenPosition().x : line.GetLeft();
  const int x =
      std::max(screen.GetLeft(), std::min(wanted, screen.GetRight() - size.x));
  const int y = isAbove ? line.GetTop() - size.y : line.GetBottom() + 1;
  return {wxPoint(x, y), size};
}

void SignatureHelpPopup::ShowAt(const wxRect &line) {
  SetSize(GetPopupRect(line, GetBestPopupSize()));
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
  const SignatureText text = GetText();
  const int width = GetMaxTextWidth();
  // A text taller than the popup moves up until the active parameter shows.
  const int room = m_panelText->GetClientSize().y - 2 * padding;
  const int shift = std::max(0, text.GetBoldBottom(dc, width) - room);
  text.Draw(dc, {padding, padding - shift}, width);
}
