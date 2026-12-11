#pragma once

#include "core/Helpers.h"
#include "core/ReviewLoop.h"
#include "core/TmuxCommands.h"
#include <vector>
#include <wx/arrstr.h>
#include <wx/string.h>

// Top-level window geometry persisted in .persist.json.
struct WindowGeometry {
  int x = -1; // -1 => let the platform place the window
  int y = -1;
  int width = 1280;
  int height = 800;
  bool maximized = false;
};

// What the close button of the tab of an agent session does.
enum class CloseAction {
  Ask,     // Ask: archive (so it can be restored) or close
  Archive, // Archive the session
  Close,   // Close the session
};

// The height of the tabs of the notebook. The values are saved in the prefs
// file: do not change them (Small came later, so it is the last value although
// it is shown between Short and Medium; see SettingsDlg).
enum class TabHeight {
  Short = 0,  // The height the text needs
  Medium = 1, // A little more padding
  Tall = 2,   // More padding
  Small = 3,  // A little more than Short
};

// UI preferences (.persist.json). Non-essential and safely deletable: a
// missing file yields these defaults (never an error).
struct UiPrefs {
  int version = 1;
  WindowGeometry window;
  // The layout of the panes: the wxAuiManager perspective string. Empty => the
  // default layout. The sizes in it are in device pixels, so after a change of
  // display scaling the side panes keep their pixel width.
  wxString auiLayout;
  // The layout of the tabs of the side bar (AuiBookLayout): their order, the
  // tab controls that the user split off, and the tab that shows. Empty => the
  // tabs as they are made.
  wxString sideBookLayout;
  wxString lastSelectedSession;      // empty => no prior selection
  wxString terminalTheme{"Mariana"}; // name of the last-applied terminal theme
  wxString terminalFontDesc;         // wxFont native info (empty => default)
  bool blockCursor{true};
  bool wrapLines{true}; // Wrap the long lines of the file editor
  bool groupTabs{true}; // Tab groups in the main book, by session group
  // The tab of a file shows its folder too ("c/file.cpp"), not only its name.
  bool fileTabShowsFolder{false};
  // Ctrl+Tab lists the files of every session, not only those of the current
  // one.
  bool switcherAllSessions{false};
  bool gitSignoff{false};      // The "Signoff" box of the commit dialog
  bool highlightBraces{false}; // Highlight the brace at the caret and its pair
  bool highlightIndentLines{false}; // Highlight the indent line of the block
  // The spaces and the tabs of the indentation are drawn (dots and arrows).
  bool showIndentWhitespace{true};
  bool showLineNumbers{true}; // The line numbers of the file editor
  bool highlightWord{true};   // Mark the other places of the selected word
  // The defaults of the indentation of a file editor, for a file whose text
  // does not tell (a new file; see IndentDetector). The indentation is a tab,
  // not spaces. A Makefile always has tabs, whatever this says.
  bool indentWithTabs{false};
  // The width of an indentation step (and of a tab): 2, 4 or 8. 0: none was
  // chosen, and each language has its own (see Editor::GetDefaultIndentSize()).
  int indentSize{0};
  bool terminalOptimizedDrawing{false}; // Enable optimized drawing?
  // The theme of the application: "system", "dark", "light", or "terminal" (it
  // looks like the terminal theme). It was always dark before it could be
  // chosen.
  wxString appTheme{"terminal"};
  bool checkForUpdatesOnStartup{true};
  // A review of the Review Buddy ends after this number of rounds.
  int reviewMaxRounds{ReviewLoop::kDefaultMaxRounds};
  // The user is told when a review makes no progress for this long.
  int reviewTimeoutMinutes{20};
  // The last answer to the dialog at the end of a review: also close the
  // Review Buddy?
  bool closeReviewBuddyOnDismiss{false};
  // The first run looks for claude, codex, kiro-cli and opencode on this
  // machine once; this says it did (see MainFrame::StartLocalAgentScan()). Set
  // it to false in the prefs file to scan again (a missing key counts as true,
  // see ParsePrefs()).
  bool localAgentsScanned{false};
  // The user was asked once whether to look for agents in WSL and on the SSH
  // hosts. Set it to false in the prefs file to be asked again (a missing key
  // counts as true).
  bool remoteScanOffered{false};
  // The shell the user chose last for a new terminal: the question offers it
  // first. Empty: the default shell (terminalLoginShell).
  wxString lastTerminalShell;
  bool tabHasCloseButton{false};
  // What the close button of the tab of an agent session does.
  CloseAction sessionCloseAction{CloseAction::Ask};
  // The progress bar of a terminal has these colours ("#RRGGBB"), not those of
  // the theme.
  bool customProgressColours{false};
  wxString progressEdgeColour{"#F9AE58"};
  wxString progressColour{"#99C794"};
  size_t scrollbackLines{5000};
  wxString terminalLoginShell = ::FindShells().GetDefaultShellCmd();
  wxString terminalHomeDir = ::wxGetHomeDir();
  std::vector<wxString> recentWorkingDirs; // most-recent first, capped at 10
  std::vector<wxString> recentHosts;       // most-recent first, capped at 10
  wxString tabOutlineColour{"default"};
  wxDirection tabPosition{wxDirection::wxTOP};
  int treeBookWidthDip{220}; // Width of the tree pane, regardless of its side.
#if defined(__WXMAC__) || defined(__WXMSW__)
  TabHeight tabHeight{TabHeight::Medium};
#else
  TabHeight tabHeight{TabHeight::Short};
#endif
  // Where the tabs of the side bar (file explorer, git) are.
  wxDirection sideBarTabPosition{wxDirection::wxTOP};
  // The last Find in Files: what its dialog shows when it opens. The folder is
  // the one of the last search; the dialog starts with the folder of the page
  // that is showing, and takes this one when the page has none.
  wxString findPattern;
  bool findRegex{false};
  bool findMatchCase{false};
  bool findWholeWord{false};
  wxString findInclude;
  wxString findExclude;
  wxString findFolder;
  // Sessions run in tmux on their machine, so that the agent keeps running when
  // Kennel closes or the connection drops (see TmuxCommands.h). It is the
  // default of a new session; this machine on Windows has no tmux.
  bool tmuxEnabled{true};
  // The tmux commands set for the sessions of each kind, one command per line
  // (tmux::ParseCommands()). An empty text is a list of no commands.
  wxString tmuxAgentSettings{tmux::DefaultAgentSettings()};
  wxString tmuxTerminalSettings{tmux::DefaultTerminalSettings()};
};
