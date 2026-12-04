#pragma once

#include <optional>
#include <wx/statusbr.h>
#include <wx/string.h>
#include <wx/timer.h>

// Empties a field of a status bar a while after the last message was written to
// it.
class StatusTextTimer : public wxTimer {
public:
  // `text` was just written to `field`: the wait starts again. Nothing to empty
  // (no text): the wait ends.
  void ClearLater(wxStatusBar *statusBar, int field, const wxString &text);
  void Notify() override;

private:
  static constexpr int kDelayMs = 5000;
  wxStatusBar *m_statusBar{nullptr};
  int m_field{0};
};

// Writes `message` to a field of the status bar (of the main frame when none is
// given). A message of the main text does not stay: see MainFrame.
void SetStatusText(const wxString &message, int field = 0,
                   wxStatusBar *statusBar = nullptr);

struct StatusBarLocker {
  std::optional<wxString> m_oldMessage{std::nullopt};
  wxStatusBar *m_statusBar{nullptr};

  int m_field{0};
  StatusBarLocker(wxStatusBar *statusBar = nullptr, int field = 0);
  ~StatusBarLocker();
};
