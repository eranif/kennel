#pragma once

#include "UI.hpp"
#include "app/GitTerminals.hpp"
#include "core/FileEvent.hpp"
#include "core/lsp/LspManager.h"

#include <memory>

class FindResultsView;

// The "Output View": the pane at the bottom of the window, as wide as all of it
// (MainView docks it). It is a notebook of the outputs of the application, one
// tab each (the layout is OutputViewBase, in UI.wxcp):
//
//   Git: the terminals of the git panels of the side bar (GitTerminals), the
//        one of the git panel that shows.
//   Find in Files: the results of the last search (FindResultsView).
//   References: where the symbol that the user asked about is used
//        (FindResultsView, in its Kind::kReferences form).
//   Language Servers: what the language servers do in the background, one
//        line for each step (wxEVT_LSP_STATUS of LspManager): looking for the
//        program, installing it, starting it, ready, a failure. One page of a
//        wxChoicebook for each server (LanguageServerLogPage).
//
// It knows nothing of the git panels: it acts on the events they send on the
// EventNotifier (wxEVT_GITVIEW_RUN_IN_TERMINAL, wxEVT_GITVIEW_SHOWN,
// wxEVT_GITVIEW_CLOSED). Showing the pane is the host's (MainView).
class OutputView : public OutputViewBase {
public:
  explicit OutputView(wxWindow *parent);
  ~OutputView() override;

  enum class Tab { kGit, kFindInFiles, kReferences };
  // Brings the tab to the front.
  void SelectTab(Tab tab);
  // The results of Find in Files (a tab).
  FindResultsView *GetFindInFiles() const { return m_findInFiles; }
  // The references of a symbol (a tab).
  FindResultsView *GetReferences() const { return m_references; }
  // Gives the toolbars of the tabs the style of the theme of the application.
  void ApplyToolBarStyle();
  // Takes the theme, the outline colour of the tabs and their height from the
  // prefs, as the side bar does (call it when they change; a change of the
  // theme does it too).
  void ApplyPrefs();

private:
  void OnThemeApplied(wxCommandEvent &event);
  void OnTabHeight(wxCommandEvent &event);
  // What the git panels ask of their terminals. A command brings the Git tab
  // to the front.
  void OnGitViewRunInTerminal(FileEvent &event);
  void OnGitViewShown(FileEvent &event);
  void OnGitViewClosed(FileEvent &event);
  // A step of a language server: a line in its page of the Language Servers
  // tab (a page is added for a server that has none).
  void OnLspStatus(LspManagerEvent &event);
  // The index of the page of the server of `key`, or wxNOT_FOUND. A page is
  // named by LspServerKey::GetKey().
  int FindLanguageServerPage(const LspServerKey &key) const;
  // Adds a page for the server of `key` and returns its index.
  int AddLanguageServerPage(const LspServerKey &key);
  // What the choice shows for the server of `key`: its short name, after
  // "(!) " when its last line is a failure.
  wxString GetLanguageServerLabel(const LspServerKey &key, bool failed) const;

  // The terminals of the git panels, in m_bookGitTerminals.
  std::unique_ptr<GitTerminals> m_gitTerminals;
  FindResultsView *m_findInFiles{nullptr};
  FindResultsView *m_references{nullptr};
};
