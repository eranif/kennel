#pragma once

#include "UI.hpp"

// One page of the Language Servers tab of the Output View (a page of its
// wxChoicebook): the steps of one language server, one line each, after the
// time. A failure is red. It keeps the last kMaxLines lines, and follows the
// end only when the end is on the screen.
class LanguageServerLogPage : public LanguageServerLogPageBase {
public:
  explicit LanguageServerLogPage(wxWindow *parent);
  ~LanguageServerLogPage() override;

  // Adds a line: the time, then `text`, red when `isError`.
  void AddLine(const wxString &text, bool isError);
  // Whether the last line is a failure.
  bool IsLastLineError() const;

private:
  enum Style {
    kStyleText = 0,  // What happens
    kStyleTime = 1,  // The time of a line
    kStyleError = 2, // A failure
  };
  // The page keeps this many lines, the last ones.
  static constexpr int kMaxLines = 2000;

  void OnThemeApplied(wxCommandEvent &event);
  void ApplyTheme();
  // Appends `text` in `style`.
  void Append(const wxString &text, int style);
  // Whether the last line is on the screen.
  bool IsEndVisible() const;
  // Keeps the last kMaxLines lines.
  void DropOldLines();
};
