#pragma once

#include "MainView.hpp"
#include "app/AppUIGlobals.hpp"
#include "app/SessionStatusEvent.hpp"
#include "core/Config.h"
#include "core/JobScheduler.h"
#include "core/UpdateChecker.h"

#include <wx/activityindicator.h>
#include <wx/aui/auibar.h>
#include <wx/frame.h>
#include <wx/statbmp.h>
#include <wx/timer.h>
#include <wx/toolbar.h>

#include <memory>
#include <optional>
#include <vector>

// Top-level application window. Hosts a menu bar (File, Launch), a toolbar with
// one button per configured client/adapter (icon resolved from the adapter's
// iconPath), and the main view (session list + terminal area). Choosing a
// client from the Launch menu or toolbar opens the New Client Launch dialog
// with that client preselected. Shared state is reached via AppManager::Get().
class AgentScanEvent;
class EditMenu;
class LspManagerEvent;
class ReviewBuddyMenu;
class SessionPage;
struct GotoItem;
struct SshHostEntry;
namespace agentscan {
struct WslTarget;
}

class MainFrame : public wxFrame {
public:
  MainFrame();
  ~MainFrame() override;

  MainView *GetMainView() { return m_mainView; }

  JobScheduler *GetJobScheduler() { return m_jobScheduler.get(); }

  // A message in the main text of the status bar, for a few seconds (the help
  // of a menu item uses the field too). ClearActivityText() empties it at once.
  void SetActivityText(const wxString &text) {
    SetStatusText(text, kFieldText);
  }

  void ClearActivityText() { SetStatusText(wxEmptyString, kFieldText); }

  // `text` was written to `field` of the status bar. The main text is emptied
  // after a while; the other fields tell a state and stay.
  void ExpireStatusText(int field, const wxString &text) {
    if (field == kFieldText) {
      m_statusTextTimer.ClearLater(GetStatusBar(), field, text);
    }
  }

  void StartActivityIndicator() {
    m_activityBusy = true;
    UpdateIndicator();
  }

  void StopActivityIndicator() {
    m_activityBusy = false;
    UpdateIndicator();
  }

  // The session page that is showing is not showing a session any more (a file
  // is): empties the fields of the session.
  void ClearSessionStatus();

  // What the editor page that is showing tells about its caret ("Ln 3, Col 7").
  // Shares the review field, which a file has no use for; ClearSessionStatus()
  // and the next session page's status replace it.
  void SetEditorStatus(const wxString &text) {
    SetStatusText(text, kFieldReview);
  }

  bool IsWindowActive(const SessionPage *win) const;

  // The status bar shows only the first line of the help of a menu item or a
  // tool: the help of a tool has its shortcut on a second line (for the
  // tooltip), and a status bar field draws one line. The tool bars of the
  // pages give their help to this frame too (their top level window).
  void DoGiveHelp(const wxString &text, bool show) override;

private:
  // Builds the menu bar: File -> Exit, Launch -> one item per adapter, and
  // View -> Theme -> [themes] + Change terminal font. Launch items reuse the
  // same wx ids as the toolbar tools (see kFirstClientToolId /
  // m_clientToolIds), so both share OnLaunchClient.
  void BuildMenuBar();
  void BuildFileMenu(wxMenuBar *menuBar);
  // The groups of items of the File menu.
  void AppendAboutItem(wxMenu *fileMenu);
  void AppendFileItems(wxMenu *fileMenu);
  void AppendStartItems(wxMenu *fileMenu);
  void AppendSessionTerminalItem(wxMenu *fileMenu);
  void AppendRefreshItems(wxMenu *fileMenu);
  void AppendSessionItems(wxMenu *fileMenu);
  void AppendAllSessionsItems(wxMenu *fileMenu);
  // Adds the shortcut of the menu item with the same id to the tooltip of each
  // tool of the toolbar. Call it once the menu bar is set.
  void ShowShortcutsInToolTips();

  void OnActivate(wxActivateEvent &event);

  // The status bar: the main text, the terminal title, the activity indicator,
  // the state of the review buddy, where the agent runs, and the icon and the
  // name of the session.
  enum StatusField {
    kFieldText,  // Activity messages and the help of menu items
    kFieldTitle, // The title of the terminal
    kFieldIndicator,
    kFieldReview,
    kFieldHost,
    kFieldIcon,
    kFieldSession,
    kFieldCount
  };
  void CreateStatusFields();
  void OnSessionStatus(SessionStatusEvent &event);
  void OnStatusBarSize(wxSizeEvent &event);
  // Puts the icon and the indicator, which are windows, over their fields.
  void LayoutStatusChildren();
  // Runs while an activity (saving a file, ...) or a review buddy is working.
  void UpdateIndicator();

  bool CheckIfCanStartAgent();

  // Appends search menu.
  void BuildSettingsMenu(wxMenuBar *menuBar);

  // Appends edit menu.
  void BuildEditMenu(wxMenuBar *menuBar);
  // Call it right after the Jobs menu was added: it goes after that one.
  void BuildReviewBuddyMenu(wxMenuBar *menuBar);

  // Appends the Jobs menu.
  void BuildJobsMenu(wxMenuBar *menuBar);
  void OnManageJobs(wxCommandEvent &evt);
  void OnViewJobLog(wxCommandEvent &evt);

  void OnNextSession(wxCommandEvent &e);
  void OnPrevSession(wxCommandEvent &e);
  void OnPrevSessionUI(wxUpdateUIEvent &e);
  void OnNextSessionUI(wxUpdateUIEvent &e);
  // Find (and Replace, in the search bar of a file): the page that is
  // showing handles them.
  void OnFind(wxCommandEvent &e);
  void AppendReplaceItem(wxMenu *searchMenu);
  void OnReplace(wxCommandEvent &e);
  void OnReplaceUI(wxUpdateUIEvent &e);
  void OnFindNext(wxCommandEvent &e);
  void OnFindUI(wxUpdateUIEvent &e);
  // Go to Line: the box on top of the file that is showing.
  void OnGotoLine(wxCommandEvent &e);
  void OnGotoLineUI(wxUpdateUIEvent &e);
  void OnFindDefinition(wxCommandEvent &e);
  void OnFindDefinitionUI(wxUpdateUIEvent &e);
  void OnFindReferences(wxCommandEvent &e);
  void OnFindReferencesUI(wxUpdateUIEvent &e);
  void OnDocumentOutline(wxCommandEvent &e);
  void OnDocumentOutlineUI(wxUpdateUIEvent &e);
  void OnOpenResource(wxCommandEvent &e);
  void OnOpenResourceUI(wxUpdateUIEvent &e);
  void OnNavigateBack(wxCommandEvent &e);
  void OnNavigateForward(wxCommandEvent &e);
  void OnNavigateUI(wxUpdateUIEvent &e);

  // Build the search menu
  void BuildSearchMenu(wxMenuBar *menuBar);
  // The group Navigate Back / Navigate Forward at the end of the Search menu.
  void BuildNavigateItems(wxMenu *searchMenu);
  void BindNavigateItems();

  // Appends the View menu.
  void BuildViewMenu(wxMenuBar *menuBar);
  // Puts the panes back to the layout they have without a saved one.
  void OnResetLayout(wxCommandEvent &e);
  void OnArchivedSessions(wxCommandEvent &e);

  // ---- Finding agents on a first run --------------------------------------
  // All in the background; the window never waits (see AgentScan).
  // The first run looks for the agents of this machine, once.
  void StartLocalAgentScan();
  // Then the user is asked, once, whether to look in WSL and on the SSH hosts.
  void OfferRemoteAgentScan();
  bool TryStartRemoteAgentScan();
  wxArrayString
  GetRemoteScanChoices(const std::vector<agentscan::WslTarget> &distros,
                       const std::vector<SshHostEntry> &hosts) const;
  wxArrayInt ChooseRemoteScanTargets(const wxArrayString &choices,
                                     size_t distroCount);
  void RememberRemoteScanOffer();
  void StartRemoteAgentScan(const std::vector<agentscan::WslTarget> &distros,
                            const std::vector<SshHostEntry> &hosts,
                            const wxArrayInt &selected);
  void OnAgentScan(AgentScanEvent &e);
  void ReportAgentScanProgress(const AgentScanEvent &e);
  void CollectAgentScanResult(const AgentScanEvent &e);
  void FinishAgentScan(bool local);
  void FinishLocalAgentScan(const wxString &summary);
  void ShowFirstAgentTip();
  int GetFirstAgentTipToolId(const wxString &agent) const;
  wxString GetFirstAgentTipMessage(int toolId) const;
  // A language server is not on the machine: asks the user if Kennel may
  // install it (see LspManager).
  void OnLspInstallNeeded(LspManagerEvent &event);
  // Adds the agents that are not defined yet. Returns the names of the ones
  // added.
  wxArrayString AddFoundAgents(const std::vector<AgentDef> &agents);
  // What the scan found, a line for each machine (shown when it ends).
  wxArrayString m_scanSummary;
  // A pending first-run tip carries the first agent added by the scan, if any.
  std::optional<wxString> m_firstAgentTip;
  void OnCloseAction(wxCommandEvent &e);
  void OnCloseActionUI(wxUpdateUIEvent &e);
  // Ctrl+Shift+P: a search box over the menu items, the pages and the actions
  // of the page that is showing.
  void OnGotoAnything(wxCommandEvent &e);
  // Ctrl+Shift+F: asks what to search for, then searches into the pane of the
  // results.
  void OnFindInFiles(wxCommandEvent &e);
  std::vector<GotoItem> CollectGotoItems();
  // The parts of CollectGotoItems().
  void CollectActivePageItems(std::vector<GotoItem> &items);
  void CollectStartReviewItems(SessionPage *page, std::vector<GotoItem> &items);
  void CollectStopReviewItem(SessionPage *page, std::vector<GotoItem> &items);
  void CollectSessionItems(std::vector<GotoItem> &items);
  void CollectFileItems(std::vector<GotoItem> &items);
  void CollectMenuBarItems(std::vector<GotoItem> &items);
  void CollectMenuItems(wxMenu *menu, const wxString &path,
                        std::vector<GotoItem> &items);
  void RunGotoItem(const GotoItem &item);
  void OnToggleSideBar(wxCommandEvent &e);
  void OnToggleSideBarUI(wxUpdateUIEvent &e);
  // View > Output View: the pane of the outputs at the bottom.
  void OnToggleOutputView(wxCommandEvent &e);
  void OnToggleOutputViewUI(wxUpdateUIEvent &e);
  void OnSideBarPosition(wxCommandEvent &e);
  void OnSideBarPositionUI(wxUpdateUIEvent &e);

  // Opens the global config.json for editing
  void OnSettings(wxCommandEvent &evt);

  // Opens the edit hosts dialog
  void OnEditHosts(wxCommandEvent &evt);

  // Shows the About dialog
  void OnAbout(wxCommandEvent &evt);

  // Checks kennel-releases.json for a newer version. `silent` suppresses the
  // "you're up to date" / error dialogs, used for the on-startup check so it
  // stays quiet unless an update is actually found.
  void CheckForUpdates(bool silent);
  void OnCheckForUpdates(wxCommandEvent &evt);

  // Builds the toolbar, one tool per adapter. Tool ids are assigned
  // sequentially from kFirstClientToolId and map to m_clientToolIds.
  void BuildToolBar();
  // The work that waits until the window is up and running.
  void FinaliseStartup();
  void OnStartupTimer(wxTimerEvent &event);
  // The theme changed: the toolbar takes its style.
  void OnToolBarStyle(wxCommandEvent &event);

  // Persists the window geometry to .persist.json on close.
  void OnClose(wxCloseEvent &evt);

  // Opens the launch dialog with the adapter for the event's id preselected.
  // Shared by the Launch menu items and the toolbar tools.
  void OnStartAgentFromToolBar(wxCommandEvent &evt);
  void OnEditAgents(wxCommandEvent &evt);
  void OnRefreshSession(wxCommandEvent &evt);
  void OnRefreshSessionUI(wxUpdateUIEvent &evt);
  // File > Refresh All Sessions, File > Broadcast.
  void OnRefreshAllSessions(wxCommandEvent &evt);
  void OnRefreshAllSessionsUI(wxUpdateUIEvent &evt);
  void OnBroadcastPrompt(wxCommandEvent &evt);
  void OnBroadcastPromptUI(wxUpdateUIEvent &evt);
  void OnNewFile(wxCommandEvent &evt);
  void OnOpenFile(wxCommandEvent &evt);
  void OnOpenFileUI(wxUpdateUIEvent &e);
  void OnNewAgent(wxCommandEvent &evt);
  void OnNewTerminal(wxCommandEvent &evt);
  void OnCloseAllSessions(wxCommandEvent &evt);
  void OnCloseAllSessionsUI(wxUpdateUIEvent &evt);
  void OnStartAgent(wxCommandEvent &evt);
  void OnSessionTerminal(wxCommandEvent &event);
  void OnSessionTerminalUI(wxUpdateUIEvent &event);
  void OnRenameItem(wxCommandEvent &event);
  void OnRenameItemUI(wxUpdateUIEvent &event);
  void BuildLaunchTools();

  MainView *m_mainView{nullptr};
  wxActivityIndicator *m_statusIndicator{nullptr};
  wxStaticBitmap *m_sessionIcon{nullptr};
  bool m_activityBusy{false};
  bool m_sessionBusy{false};
  std::unique_ptr<UpdateChecker> m_updateChecker;
  std::unique_ptr<JobScheduler> m_jobScheduler;
  std::unique_ptr<EditMenu> m_editMenu;
  std::unique_ptr<ReviewBuddyMenu> m_reviewBuddyMenu;

  // Fires once, 500ms after the frame is constructed (see FinaliseStartup()).
  static constexpr int kStartupTimerId = wxID_HIGHEST + 100;
  StatusTextTimer m_statusTextTimer;
  wxTimer m_startupTimer;

  // Parallel to the toolbar tools: m_clientToolIds[i] is the adapter id for the
  // tool whose wx id is kFirstClientToolId + i.
  std::unordered_map<int, wxString> m_clientToolIdToName;

  // Parallel to the View -> Theme items: m_themeMenuNames[i] is the theme name
  // for the menu item whose wx id is kFirstThemeMenuId + i.
  std::vector<wxString> m_themeMenuNames;

  // The toolbar above the main view, drawn by KennelToolBarArt.
  wxAuiToolBar *m_toolBar{nullptr};
};

// Helper methods
MainFrame *GetMainFrame();
MainView *GetMainView();
wxEvtHandler *GetMainViewEventHandler();
