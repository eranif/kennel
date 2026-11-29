#include "LanguageServerLogPage.hpp"

#include "app/Editor.h"
#include "app/ThemeManager.h"
#include "core/EventNotifier.hpp"

#include <wx/datetime.h>
#include <wx/settings.h>
#include <wx/stc/stc.h>

LanguageServerLogPage::LanguageServerLogPage(wxWindow *parent)
    : LanguageServerLogPageBase(parent) {
  ApplyTheme();
  EventNotifier::Get()->Bind(wxEVT_THEME_APPLIED,
                             &LanguageServerLogPage::OnThemeApplied, this);
}

LanguageServerLogPage::~LanguageServerLogPage() {
  EventNotifier::Get()->Unbind(wxEVT_THEME_APPLIED,
                               &LanguageServerLogPage::OnThemeApplied, this);
}

void LanguageServerLogPage::AddLine(const wxString &text, bool isError) {
  // Follow the end only when it shows: a user who scrolled up to read an old
  // line stays there.
  const bool atEnd = IsEndVisible();
  Append(wxDateTime::Now().FormatISOTime() + "  ", kStyleTime);
  Append(text + "\n", isError ? kStyleError : kStyleText);
  DropOldLines();
  if (atEnd) {
    m_stc->ScrollToLine(m_stc->GetLineCount());
  }
}

bool LanguageServerLogPage::IsLastLineError() const {
  // The text ends with a new line: the last line is the empty one after it.
  const int line = m_stc->GetLineCount() - 2;
  if (line < 0) {
    return false;
  }
  const int end = m_stc->GetLineEndPosition(line);
  return end > 0 && m_stc->GetStyleAt(end - 1) == kStyleError;
}

void LanguageServerLogPage::Append(const wxString &text, int style) {
  // Positions are in bytes, of the text in UTF-8.
  const int start = m_stc->GetLength();
  m_stc->SetReadOnly(false);
  m_stc->AppendText(text);
  m_stc->StartStyling(start);
  m_stc->SetStyling(m_stc->GetLength() - start, style);
  m_stc->SetReadOnly(true);
}

bool LanguageServerLogPage::IsEndVisible() const {
  const int lastShown = m_stc->GetFirstVisibleLine() + m_stc->LinesOnScreen();
  return lastShown >= m_stc->GetLineCount() - 1;
}

void LanguageServerLogPage::DropOldLines() {
  // The last line is the empty one after the last new line.
  const int over = m_stc->GetLineCount() - 1 - kMaxLines;
  if (over <= 0) {
    return;
  }
  m_stc->SetReadOnly(false);
  m_stc->DeleteRange(0, m_stc->PositionFromLine(over));
  m_stc->SetReadOnly(true);
}

void LanguageServerLogPage::OnThemeApplied(wxCommandEvent &event) {
  event.Skip(); // The other views follow it too
  ApplyTheme();
}

void LanguageServerLogPage::ApplyTheme() {
  const wxTerminalTheme theme = ThemeManager::Get().ActiveTheme().value_or(
      wxSystemSettings::GetAppearance().IsDark()
          ? wxTerminalTheme::MakeDarkTheme()
          : wxTerminalTheme::MakeLightTheme());
  GetParent()->SetBackgroundColour(
      wxSystemSettings::GetColour(wxSYS_COLOUR_3DFACE));
  Editor::InitEditor(m_stc, EditorLang::kText, theme);
  // The text is styled by hand, not by a lexer, and has no line numbers.
  m_stc->SetLexer(wxSTC_LEX_CONTAINER);
  m_stc->SetMarginWidth(1, 0);
  m_stc->SetMarginWidth(2, 0);
  m_stc->SetWrapMode(wxSTC_WRAP_NONE);
  m_stc->StyleSetForeground(
      kStyleTime, theme.fg.ChangeLightness(theme.IsDark() ? 70 : 140));
  m_stc->StyleSetForeground(kStyleError, theme.red);

  m_stc->SetReadOnly(true);
  m_stc->SetBackgroundColour(theme.bg);
}
