#pragma once

#include "UI.hpp"
#include "core/Account.h"
#include "core/FileLister.h"
#include "core/IEditor.h"
#include "core/RemoteInstaller.h"
#include "core/SessionUID.h"
#include "core/lsp/LspEvent.h"
#include "core/lsp/LspWorkspaceSymbol.h"

#include <array>
#include <utility>
#include <vector>
#include <wx/timer.h>

// "Open Resource": a search box above a list of what fits what is typed: the
// files of the folder of the session (by name or path) and the symbols of the
// whole workspace (classes, functions... of any file of the project).
//
// It is made for a session, whatever page of it shows (the terminal, or a
// file, with a language server or not, like an AGENTS.md).
//
// The files come from `rg --files` (FileLister), listed once when the dialog
// opens; the list follows each key. The symbols come from the language server
// of the file that shows, or, when it has none, of the first file of the
// session that has one; with no server at all only the files are listed. A
// short time after the last key the server is asked
// (LspManager::GetWorkspaceSymbolsFor()) and its answer replaces them.
// The two are mixed: the rows whose name is the text, or starts with it, or
// holds it, come first, and a file or a symbol of the same rank stay in the
// order they came. Up / Down / Page Up / Page Down move in the list, Enter
// chooses and Esc closes. It has no buttons. The search box starts with the
// text that was selected when the dialog was asked for.
//
// A dialog, not a popup: a popup window does not get the keyboard on macOS.
class WorkspaceSymbolDlg : public WorkspaceSymbolDlgBase {
public:
  // `sessionUID` is the session (ISession::GetSessionUID()) that was showing:
  // its folder is listed, and its language server is asked. It is found again
  // when it is needed: the session may be closed meanwhile. `selected` is the
  // selected text (IManager::GetSelectedText()), or empty: it is read before
  // the dialog exists, which takes the focus, and the focus says what text is
  // the selected one.
  WorkspaceSymbolDlg(wxWindow *parent, SessionUID sessionUID,
                     const wxString &selected);
  ~WorkspaceSymbolDlg() override;

  // What the user chose (a symbol, or a file: LspWorkspaceSymbol::isFile); null
  // if the dialog was closed without one.
  const LspWorkspaceSymbol *GetChosen() const;

  int ShowModal() override;

private:
  // A file of the folder, with what the search looks at made once.
  struct FileEntry {
    wxString path;          // In the notation of the account
    wxString name;          // The last part of `path`
    wxString lowerRelative; // The path from the folder, in lower case
  };

  // A row of the list with its rank (see GetRank()).
  using RankedRow = std::pair<int, LspWorkspaceSymbol>;

  // How many files are in the list at most.
  static constexpr size_t kMaxFileRows = 100;
  // The ranks that GetRank() gives (0 to 3).
  static constexpr size_t kRankCount = 4;
  // The rows of the files that fit, by their rank.
  using RankBuckets = std::array<std::vector<LspWorkspaceSymbol>, kRankCount>;

  // The session of the dialog, or null when it is closed.
  ISession *FindSession() const;
  // The editor whose language server is asked for the symbols: the file that is
  // showing when it is a file of the session and has a server, otherwise the
  // first file of the session that has one. Null when no file of the session
  // has a language server: then only the files are listed.
  IEditor *FindSymbolEditor() const;
  // Makes sure that ripgrep is on the machine of the session (it asks the user
  // to install it when it is not), then lists the files.
  void StartFileList();
  // Starts the listing of the files of the folder of the session. ripgrep is
  // there.
  void ListFiles();
  void OnInstallProgress(InstallEvent &event);
  void OnInstallDone(InstallEvent &event);
  // Searches the first line of `selected`, if it has one. It is selected in the
  // search box, so that typing replaces it.
  void SearchSelectedText(const wxString &selected);
  // Says in the status bar that the files could not be listed.
  void ShowFilesError(const wxString &why) const;
  FileEntry MakeFileEntry(const wxString &path) const;
  // Asks the server for the symbols that fit what is typed. An empty text
  // clears them instead.
  void SendQuery();
  // Sends the request for `query` to the server of FindSymbolEditor(); false
  // when it was not sent (no server, or it is not ready).
  bool SendSymbolRequest(const wxString &query);
  // Whether the symbols are for an older text: the user still types, or the
  // server has not answered.
  bool IsWaitingForSymbols() const;
  // What is typed, without the space around it.
  wxString GetQuery() const;
  // Makes the rows (m_rows) from the files and the symbols that fit what is
  // typed, and shows them.
  void RebuildRows();
  // Adds a row for each symbol of the last answer, with its rank.
  void AddSymbolRows(const wxString &lowerQuery,
                     std::vector<RankedRow> *ranked) const;
  // The words of the query.
  wxArrayString GetWords(const wxString &lowerQuery) const;
  // Whether every word is in the path of `file` from the folder.
  bool FitsWords(const FileEntry &file, const wxArrayString &words) const;
  LspWorkspaceSymbol MakeFileRow(const FileEntry &file) const;
  // Adds the rows of the files that fit the words of the query, with their
  // rank: the best kMaxFileRows of all the files that fit, not the first ones.
  void AddFileRows(const wxString &lowerQuery,
                   std::vector<RankedRow> *ranked) const;
  // Adds the first kMaxFileRows rows of `buckets` (the best rank first).
  void AppendBestRows(const RankBuckets &buckets,
                      std::vector<RankedRow> *ranked) const;
  // How well `lowerName` fits `lowerQuery`: 0 is the same text, 1 starts with
  // it, 2 holds it, 3 is for the rest.
  int GetRank(const wxString &lowerName, const wxString &lowerQuery) const;
  // Fills the list with `m_rows`.
  void Populate();
  // The icon of a row: the one of the type of the file (as in the file
  // explorer) for a file, the one of its kind for a symbol.
  wxBitmapBundle GetRowIcon(const LspWorkspaceSymbol &row) const;
  // The text of the file column: the path from the folder of the session, when
  // the file is in it.
  wxString GetFileLabel(const LspWorkspaceSymbol &row) const;
  // Chooses the selected row and closes the dialog. Does nothing while the list
  // is for an older text (the user types, or the server has not answered).
  void Accept();
  void MoveSelection(int delta);
  // Moves the selection for the arrow and page keys; false for another key.
  bool MoveSelectionFor(int keyCode);
  // The look of the controls, and the focus.
  void StyleControls();
  // The events of the controls, the timer and the answers of the server.
  void BindEvents();

  void OnText(wxCommandEvent &event);
  void OnTimer(wxTimerEvent &event);
  // The server did not answer in time.
  void OnAnswerTimeout(wxTimerEvent &event);
  // The list is made again after the files that came.
  void OnRebuildTimer(wxTimerEvent &event);
  void OnSymbols(LspWorkspaceSymbolEvent &event);
  void OnFiles(FileListEvent &event);
  void OnFilesDone(FileListEvent &event);
  void OnCharHook(wxKeyEvent &event);
  void OnActivated(wxDataViewEvent &event);
  void OnListSize(wxSizeEvent &event);

  SessionUID m_sessionUID{0};
  // The server is asked when it runs out (after the last key).
  wxTimer m_timer;
  // The request has no answer in time.
  wxTimer m_answerTimer;
  // The list is made again while the files still come.
  wxTimer m_rebuildTimer;
  // The folder that is listed, and the machine it is on (those of the session
  // when the dialog opened).
  Account m_account;
  FileLister m_lister{this};
  // Checks for ripgrep, and installs it when the user agrees.
  RemoteInstaller m_installer{this};
  // The files that the listing gave so far.
  std::vector<FileEntry> m_files;
  // The symbols that the last answer of the server gave.
  std::vector<LspWorkspaceSymbol> m_symbols;
  // What the list shows: the files and the symbols that fit, in order.
  std::vector<LspWorkspaceSymbol> m_rows;
  // The request that the list waits for (0: none). An answer for another one is
  // for an older text: it is dropped.
  RequestID m_requestId{0};
  int m_chosen{-1}; // An index in m_rows
};
