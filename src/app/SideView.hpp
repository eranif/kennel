#pragma once

#include "UI.hpp"
#include "app/FileTreeCtrl.hpp"
#include "core/Account.h"
#include "core/FileEvent.hpp"
#include "core/FileTypesEvent.hpp"
#include "core/PageViewEvent.hpp"
#include "core/Workspace.h"

#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

class ActivityView;
class GitDriver;
class GitPanel;
class IEditor;
class wxSimplebook;

// The content of the side bar: a notebook (a wxAuiNotebook with the tab art of
// the application, GlyphTabArt) with the file explorer, the git view and the
// activity view. MainView hosts it and knows
// nothing of the book; the tabs are only reached through the functions below.
//
// Both tabs show the files of one place, the "context": an Account (this
// machine, a WSL distribution or a remote host) and a folder. A context has a
// FileTreeCtrl (the file explorer) and a GitPanel (the git view), made and
// deleted together. Every session belongs to a context, and several sessions
// of the same place share one. SideView listens on the EventNotifier to which
// sessions exist and which one shows (see PageViewEvent.hpp), and shows the
// tree and the panel of the context of that session in both tabs.
//
// The user can choose another folder for both views (the folder button of the
// git view, or "Set This Folder as Root"
// in the menu of the tree). See ChangeFolder().
//
// A remote tree is connected when its context is first shown (see
// FileTreeCtrl::ConnectAsync()); a git panel reads its repository when its
// context is shown.
class SideView : public SideViewBase {
public:
  explicit SideView(wxWindow *parent);
  ~SideView() override;

  enum class Tab { kFileExplorer, kGit, kActivity };
  // Shows the tab.
  void SelectTab(Tab tab);
  // The layout of the tabs (their order, the tab controls that the user split
  // off) as text, to keep in the preferences; and the way back. A text that is
  // not a layout of these tabs is ignored.
  wxString SaveLayout() const;
  void LoadLayout(const wxString &layout);
  // The tabs as they were made: in their order, not split.
  void ResetLayout();

  // Takes the theme, the outline colour of the tabs, their height and their
  // position from the prefs (call it when they change; a change of the theme
  // does it too).
  void ApplyPrefs();
  // Gives the toolbars of the views the style of the theme of the application.
  void ApplyToolBarStyle();

private:
  // One place. Lives while a session belongs to it.
  struct Context {
    Account account;
    // The sessions that belong to the place.
    std::vector<SessionRef> sessions;
    FileTreeCtrl *tree{nullptr};
    GitPanel *git{nullptr};
    // A remote tree: the id of the request while it connects (see
    // FileTreeCtrl::ConnectAsync()), and whether it was started.
    int connectRequestId{0};
    bool connectStarted{false};
    // The context of a terminal: it belongs to that terminal alone and goes
    // with the terminal to the folders it visits (see OnSessionPageMoved()).
    bool isTerminal{false};
  };

  // The page of the notebook that holds the tab.
  wxWindow *GetTabPage(Tab tab) const;

  // Identifies the place of `account`: the account and its folder.
  static wxString KeyOf(const Account &account);
  // The context the session `ref` belongs to, or null.
  Context *FindContext(const SessionRef &ref);
  // The context that shows, or null.
  Context *ShownContext();
  // `filePath` (on `account`) as the tree of `context` writes it; false when
  // the tree cannot show it.
  bool GetTreePath(const Context &context, const Account &account,
                   const wxString &filePath, wxString *path) const;
  // The file tree with this ID (see FileTreeCtrl::GetUID()), or null when it is
  // not there (any more).
  FileTreeCtrl *FindTreeByUID(int uid) const;

  void AddSession(const SessionRef &ref, const Account &account);
  void RemoveSession(const SessionRef &ref);
  void RenameSession(const SessionRef &from, const SessionRef &to);
  // Deletes the context under `key`. The git driver ends on another thread.
  // When it was the one that shows, another one is shown, unless `reshow` is
  // false (Clear() deletes them all).
  void DeleteContext(const wxString &key, bool reshow = true);
  void Clear();
  // Shows the tree and the panel of `context` in their tabs. A remote tree
  // that is not connected yet starts to connect.
  void ShowContext(Context &context);
  // Ends a git driver on another thread (see the definition).
  void ReapDriver(std::unique_ptr<GitDriver> driver);
  // Waits for the threads that end the drivers.
  void JoinReapers();
  // The user chose `dir` for the tree and the git panel of the context under
  // `key`. When the context has one session (and its tree can be used: a
  // remote one must be connected), it moves to `dir`. Otherwise the session the
  // user works in gets a new context (a new tree and a new panel) at `dir`, and
  // the others keep the old one. The session no longer shares the place with
  // the sessions that start in the old folder: the choice lives until the
  // session ends.
  void ChangeFolder(const wxString &key, const wxString &dir);

  void OnSessionPageAdded(SessionPageEvent &event);
  void OnSessionPageRemoved(SessionPageEvent &event);
  void OnSessionRenamed(SessionPageEvent &event);
  // A page shows (a session, or a file of one): the side bar asks the manager
  // which session and which file, and follows them.
  void OnSessionPageShown(SessionPageEvent &event);
  // Selects the file of `editor` in the tree of `context`, when the tree shows
  // it and the file explorer is on the screen.
  void RevealEditor(const Context &context, const IEditor &editor);
  void OnSessionPagesCleared(wxCommandEvent &event);
  void OnSessionPageActivity(SessionPageEvent &event);
  void OnSessionPageMoved(SessionPageEvent &event);
  void OnChangeFolder(FileEvent &event);
  void OnFileSaved(FileEvent &event);
  // wxEVT_CLOSE_ALL_FILES_STARTED and _ENDED: no file is revealed meanwhile.
  void OnCloseAllFilesStarted(wxCommandEvent &event);
  void OnCloseAllFilesEnded(wxCommandEvent &event);
  void OnTreeConnected(FileTreeConnectedEvent &event);
  // wxEVT_FILETREE_TYPES_RESOLVED: the files without an extension that a remote
  // tree listed get the icon of their type.
  void OnTypesResolved(FileTypesEvent &event);
  // wxEVT_APP_TAB_HEIGHT: shows the tab height.
  void OnTabHeight(wxCommandEvent &event);
  // wxEVT_THEME_APPLIED: the tabs take the theme.
  void OnThemeApplied(wxCommandEvent &event);

  wxSimplebook *m_explorerBook{nullptr}; // The trees
  wxSimplebook *m_gitBook{nullptr};      // The git panels
  // The layout of the tabs as they are made (see ResetLayout()).
  wxString m_defaultBookLayout;
  ActivityView *m_activity{nullptr};
  // By KeyOf(). A node never moves: the pages keep pointers to it.
  std::map<wxString, Context> m_contexts;
  // Close All Files is running (see OnCloseAllFilesStarted()).
  bool m_closingAllFiles{false};
  // The session the user is working in (its context shows).
  std::optional<SessionRef> m_active;
  // The number of the next context of a terminal (for its key).
  int m_nextTerminalId{0};
  // A thread that ends the driver of a context that went, and whether it is
  // done.
  struct Reaper {
    std::thread thread;
    std::shared_ptr<std::atomic<bool>> done;
  };
  std::vector<Reaper> m_reapers;
};
