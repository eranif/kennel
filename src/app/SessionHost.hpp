#pragma once

#include "core/UiPrefs.h"

#include <vector>
#include <wx/panel.h>

class FilePage;
class SessionPage;
class wxAuiNotebook;
class wxAuiNotebookEvent;

// What one tab of the top bar of the main notebook shows: a session, and the
// files that belong to it. It holds an inner notebook (wxAuiNotebook with
// GlyphTabArt) whose pages are the SessionPage and, later, its FilePages. The
// tabs are at the top and the user can move them: the session is found by its
// type, never by its place.
//
// The inner tab bar is shown only while the session has a file (see
// UpdateTabBar()): the SessionPage is a page of the notebook from the start, so
// nothing is moved when the first file comes.
class SessionHost : public wxPanel {
public:
  explicit SessionHost(wxWindow *parent);
  ~SessionHost() override;

  // The window that the pages of this host (the session, its files) are made
  // with.
  wxWindow *GetPageParent() const;
  // Makes `page` (made with GetPageParent()) a page of the inner notebook, and
  // the one that shows.
  void AddSessionPage(SessionPage *page);
  // The session of this host, or null when it has none (yet).
  SessionPage *GetSessionPage() const;
  // The files of this host, in the order of the tabs.
  std::vector<FilePage *> GetFiles() const;
  // Shows the inner tab bar while the host has a file, and hides it otherwise.
  void UpdateTabBar();
  // The focus goes to the page that shows (the terminal of the session, the
  // editor of a file), not to the notebook.
  void SetFocus() override;

private:
  // The text of the tab of the session: its agent, or "Terminal".
  wxString GetSessionTabLabel(const SessionPage &page) const;
  // The art of the notebook follows the theme, the outline colour and the tab
  // `height`. It does not follow them by itself: a new one for each change.
  void ApplyPrefs(TabHeight height);
  void OnThemeApplied(wxCommandEvent &event);
  void OnTabHeight(wxCommandEvent &event);
  // A tab is going to be closed (the X of the bar, a middle click): the session
  // tab is never closed from here, its session closes from the top bar.
  void OnPageClose(wxAuiNotebookEvent &event);

  wxAuiNotebook *m_book{nullptr};
};
