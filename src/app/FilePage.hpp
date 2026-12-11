#pragma once

#include "app/AcceleratorInterceptor.h"
#include "app/CppCounterpartFinder.hpp"
#include "app/Editor.h"
#include "app/EditorCompletion.hpp"
#include "app/EditorSignatureHelp.hpp"
#include "app/EditorState.hpp"
#include "app/SearchablePage.hpp"
#include "core/Account.h"
#include "core/FileEvent.hpp"
#include "core/FileLocation.h"
#include "core/FileWatcher.h"
#include "core/IEditor.h"
#include "core/NavigationHistory.h"
#include "core/lsp/LspDefinition.h"
#include "core/lsp/LspDocumentSymbol.h"
#include "core/lsp/LspManager.h"
#include "core/lsp/LspReferences.h"
#include "terminal_theme.h"

#include <atomic>
#include <memory>
#include <optional>
#include <thread>
#include <unordered_set>
#include <vector>
#include <wx/aui/auibar.h>
#include <wx/panel.h>

class SearchBar;

// Sent on the EventNotifier when the user changes Wrap Lines: every file page
// shows the setting of the preferences.
wxDECLARE_EVENT(wxEVT_WRAP_LINES_CHANGED, wxCommandEvent);

// Where a file page is with its language server.
enum class EditorLspState {
  kInit,         // The file was not loaded yet: nothing was asked
  kPendingReady, // No client is available: the page waits for a ready server
  kRegistered,   // The server has the file (it was told: NotifyOpened())
};

// A file shown in the main view, opened from a path clicked in a terminal.
// Both kinds are edited here and saved with Save / Ctrl+S: a local file is
// written to disk, a remote file is written back over SFTP.
class SessionHost;

class FilePage : public wxPanel, public SearchablePage, public IEditor {
public:
  // `remoteAccount` is Account::LocalHost() for a local file. The page's key
  // (GetKey()) is remoteAccount.GetFileKey(path), so re-opening the same file
  // can reselect the existing page.
  FilePage(wxWindow *parent, const wxString &path, const wxTerminalTheme &theme,
           const Account &remoteAccount = Account::LocalHost());
  // Stops and joins the save and counterpart lookup threads.
  ~FilePage() override;

  // Local file: loads `path` from disk. Returns false on failure.
  bool LoadLocal();
  // Remote file: shows `text`. `editable` false shows it read-only (used when
  // the bytes could not be decoded losslessly, so saving would corrupt them).
  void LoadRemote(const wxString &text, bool editable = true);
  // A reload of a remote file that did not give a text (the read failed): the
  // state of the editor that was kept for it is dropped, not put back.
  void CancelReload();
  // Shows `text` read-only, as a text that is not a file (a git diff): the
  // page is not kept in the session, and Reload() does nothing. `path` of the
  // page only names it (its extension decides the language).
  void LoadText(const wxString &text);
  bool IsTransient() const { return m_transient; }
  // Shows an empty text that is not a file yet ("Untitled"): the page is kept
  // out of the session, and Save asks for the file (see SaveAs()). The `m_path`
  // of the page holds the name that is shown, until the page is saved.
  void LoadUntitled();
  bool IsUntitled() const { return m_untitled; }

  wxString GetKey() const { return m_remoteAccount.GetFileKey(m_path); }
  const wxString &GetPath() const { return m_path; }
  // The start of the first line of the text (for the icon of the tab).
  wxString GetFirstLine() const;
  const Account &GetRemoteAccount() const { return m_remoteAccount; }
  // The folder and the name: "c/file.cpp" for a/b/c/file.cpp.
  wxString GetDisplayName() const;
  // The text of the tab of the page: the name of the file, or the folder and
  // the name (GetDisplayName()) when the preferences say so
  // (UiPrefs::fileTabShowsFolder).
  wxString GetTabLabel() const;
  // The icon of the tab of the page: the type of the file, marked when it has
  // unsaved changes.
  wxBitmapBundle GetTabIcon() const;
  // The host (the tab of the top bar of the main notebook) that holds this
  // file: the session that owns it. Null while the page is in none.
  SessionHost *GetHost() const;
  // The folder of the file: a path for a local file, "host:path" for a remote
  // one.
  wxString GetFolder() const;
  // The folder part of GetAccountPath(), in the notation of GetAccount()
  // ("C:\a\b" for "C:\a\b\file.cpp", "/home/me" for a remote file or a file of
  // WSL).
  wxString GetDirectory() const;
  // Whose file it is: a remote host, a WSL distribution (a file on the share
  // of the distro) or this machine.
  Account GetAccount() const override;
  // The path in the notation of GetAccount(): a Linux path for a WSL file, the
  // path of the page otherwise. It is what a FileTreeCtrl of the account shows.
  wxString GetAccountPath() const;
  // IEditor.
  wxString GetFilePath() const override { return GetAccountPath(); }
  wxString GetText() const override { return m_editor->GetText(); }
  uint64_t GetChangeCounter() const override {
    return m_editor->GetChangeCounter();
  }
  FilePageUID GetEditorUID() const override { return m_uid; }
  void NotifyLspTerminated() override;
  bool IsRemote() const { return m_remoteAccount.IsRemote(); }
  // The session of the host that this page is in, found by the parents of the
  // window.
  ISession *GetSession() const override;
  // The `languageId` of the file for the language server, from its extension;
  // empty for a diff, an untitled page and a file of another language.
  LspLanguage GetLanguageId() const override;
  bool IsModified() const { return m_editor->GetCtrl()->GetModify(); }
  bool CanSave() const {
    if (m_untitled) {
      return true; // It can always go to a new file
    }
    return IsRemote() ? m_editor->IsEditable() : m_editor->CanSave();
  }
  // Writes a local file back to disk; reports failure with a message box. An
  // untitled page asks for the file first (false if the user cancels).
  bool Save();
  // Remote files only: uploads the file on the page's save thread and returns
  // immediately. Returns false if nothing was started (a local file, a
  // read-only one, or a save already in flight). wxEVT_FILE_SAVE_STARTED is
  // sent now, wxEVT_FILE_SAVE_DONE when the upload finishes.
  bool SaveAsync();
  bool IsSaving() const { return m_saving; }

  void ApplyTheme(const wxTerminalTheme &theme) { m_editor->SetTheme(theme); }
  // Gives the toolbar the style of the theme of the application.
  void ApplyToolBarStyle();
  void FocusEditor();
  bool EditorHasFocus() const override {
    return m_editor->GetCtrl()->HasFocus();
  }
  // Loads the file again (asks first when there are unsaved changes).
  void Reload() override;
  // The Edit menu: these act on the text of the editor.
  bool IsIndentFixed() const override { return m_editor->IsIndentFixed(); }
  bool CanConvert() const override { return m_editor->IsEditable(); }
  // Shows the Editor Converter with the format of the text, and converts the
  // text to the one chosen.
  void ShowConverter() override;
  bool CanUndo() const override { return m_editor->GetCtrl()->CanUndo(); }
  bool CanRedo() const override { return m_editor->GetCtrl()->CanRedo(); }
  void Undo() override { m_editor->GetCtrl()->Undo(); }
  void Redo() override { m_editor->GetCtrl()->Redo(); }
  void Copy() override { m_editor->GetCtrl()->Copy(); }
  void Paste() override { m_editor->GetCtrl()->Paste(); }
  void SelectAll() override { m_editor->GetCtrl()->SelectAll(); }
  void DeleteLine() override { m_editor->GetCtrl()->LineDelete(); }
  void Duplicate() override { m_editor->GetCtrl()->SelectionDuplicate(); }
  bool CanCompleteCode() const override {
    return IsLanguageServerReady() && m_editor->GetCtrl()->IsEditable();
  }
  void CompleteCode() override { m_completion->Complete(); }
  void ShowSignatureHelp() override { m_signatureHelp->Invoke(); }
  // Puts the caret at `line` and `column` (both from 1; the column is a byte
  // offset in the line, as compilers count it) and shows that line in the
  // middle of the editor. A line or a column out of range goes to the nearest
  // place that exists. With a `length` (more than 0) the text from the column,
  // that many characters, is selected, and the column and the length count
  // characters, not bytes (what a search reports).
  void GotoLine(int line, int column = 1, int length = 0);
  // GotoLine() for a FileLocation: also selects the word at the place when
  // `where.selectWord` says so.
  void GotoLocation(const FileLocation &where);
  // Where the caret is: the path in the notation of GetAccount(), and the line
  // and the column (bytes) from 1.
  FileLocation GetCaretLocation() const;
  // The place of the caret as a place to come back to (see NavigationHistory).
  // Nothing for a page that has no file: one that has no name yet, and a
  // read-only text (a diff, a log).
  std::optional<NavigationPlace> GetNavigationPlace() const;
  // Asks the language server where the symbol at the caret is defined (see
  // OnDefinition()). Says so in the status bar when the file has no language
  // server that can answer.
  void FindDefinition();
  // Asks the language server where the symbol at the caret is used; when it
  // answers, the places are listed in the References tab of the Output View
  // (see OnReferences()). Says so in the status bar when the file has no
  // language server that can answer.
  void FindReferences();
  // Asks the language server for the outline of the file; when it answers, a
  // dialog lists the symbols and the one chosen is shown (see
  // OnDocumentSymbols()). Says so in the status bar when the file has no
  // language server that can answer.
  void ShowOutline();
  // The line of the caret (from 1), and the number of lines.
  int GetCaretLine() const { return m_editor->GetCtrl()->GetCurrentLine() + 1; }
  int GetLineCount() const { return m_editor->GetCtrl()->GetLineCount(); }
  // Shows the caret position and the size of the selection in the status bar
  // of the main window. Called when the caret or the selection moves (only
  // while this page is showing) and when the page is selected.
  void PublishStatus();

  // ---- Find and Replace ------------------------------------------------
  // SearchablePage. The search bar (find and replace) is below the editor; the
  // search wraps around.
  bool CanFind() const override { return true; }
  void ShowFind() override;
  // ShowFind() with the focus in the replacement.
  void ShowReplace();
  bool CanFindNext() const override { return true; }
  // With text selected this looks for that text: it goes in the search bar,
  // which is shown if it is hidden, and the match is the next (or previous) one
  // from the selection.
  void FindNext(bool forward) override;
  wxString GetFindWhat() const override;
  SearchTarget GetSearchTarget() const override;
  bool CanReplace() const { return m_editor->IsEditable(); }

  // ---- Bookmarks (the Bookmarks menu of Edit and the toolbar) -----------
  // On the line of the caret.
  void ToggleBookmark() override;
  // From the line of the caret, wrapping around; says so when there is none.
  void GotoBookmark(bool forward) override;
  void ClearBookmarks() override;
  // Whether the file has a bookmark: Next, Previous and Clear All need one.
  bool HasBookmarks() const override { return m_editor->HasBookmarks(); }
  std::optional<wxString> GetSelection() const override;

private:
  // Whether the page is a file of this machine (or of a WSL share): what
  // FileWatcher can watch.
  bool IsWatchable() const {
    return !IsRemote() && !m_transient && !m_untitled;
  }
  // Watches the file of the page (a remote one cannot be watched), instead of
  // the one that was watched.
  void WatchFile();
  // A watched file changed (EventNotifier): the page of the editor in the event
  // reloads it.
  void OnWatchedFileChanged(FileEvent &event);
  // Reloads the file that changed on disk; asks first when there are unsaved
  // changes.
  void ApplyDiskChange();
  // Tells that the file could not be read and, when `mayRetry`, asks the
  // watcher to report the change again.
  void HandleFailedReload(bool mayRetry);
  // The title of the main window: the path, marked when it is modified.
  void ShowPathInTitle();
  bool AskToDiscardChanges();
  // Reads the local file again and puts the view back. False if it failed.
  bool LoadAgain();
  void ReloadRemote();
  // Writes the local file without being told about it by the watcher.
  bool WriteToDisk();
  // The file that the user chooses to save to; nothing when cancelled.
  std::optional<wxString> AskSavePath();
  // The page is the file `path` from now on.
  void AdoptPath(const wxString &path);
  void InitDone();
  void CreateToolBar();
  void AddFileTools();
  void AddEditorTools();
  void AddBookmarkTools();
  void BindToolBarEvents();
  void CreateEditorArea(const wxTerminalTheme &theme);
  void BindEditorEvents();
  void BindPageEvents();
  void BindNotifierEvents();
  void StopCppCounterpartLookup();
  void UnbindNotifierEvents();
  void JoinWorkerThreads();

  // Sets the language of the editor from the name of the file, or, when the
  // name says nothing, from the first line of its text (a shebang). The text is
  // in the editor.
  void DetectEditorLanguage();
  // Asks the LspManager for the semantic highlights of the text, and keeps the
  // number of the request (m_lspRequestIds).
  void RequestSemanticHighlights();
  // The content of the file is loaded: tells the language server that the file
  // is open and asks for the highlights, when the client of the server is
  // available. Otherwise the page waits for wxEVT_LSP_SERVER_READY.
  void NotifyLanguageServer();
  // A language server is ready: a page that waits for one tries again.
  void OnLspServerReady(LspManagerEvent &event);
  // The language server named the words of the text: the editor colours them
  // when the event answers a request of this page.
  void OnSemanticTokens(LspSemanticTokensEvent &event);
  // The language server named the places where the symbol is defined: the one
  // place is shown, several are listed in a popup menu, and the status bar says
  // when there is none or the request failed. Only for the last request of this
  // page (m_definitionRequestId): an older answer is for a place that the user
  // has left.
  void OnDefinition(LspDefinitionEvent &event);
  // The language server named the places where the symbol is used: the
  // References tab lists them, and the status bar says when there is none or
  // the request failed. Only for the last request of this page
  // (m_referencesRequestId).
  void OnReferences(LspReferencesEvent &event);
  // Lists `locations` (the places where `word` is used) in the References tab,
  // and brings the tab to the front.
  void ShowReferences(const wxString &word,
                      const std::vector<LspLocation> &locations);
  // The word at the caret: what the references are of.
  wxString GetWordAtCaret() const;
  // Tells the user what the answer of the server is: the place, the list of
  // places, or why there is none.
  void ShowDefinitionResult(const LspDefinitionEvent &event,
                            const std::optional<NavigationPlace> &from);
  // Shows the file of `location` with the word at the place selected. `from` is
  // where the user was when Find Definition was asked for (see
  // m_definitionFrom).
  void OpenDefinition(const LspLocation &location,
                      const std::optional<NavigationPlace> &from);
  // The text of an item of the menu of the definitions: the path (from the
  // folder of the session when it is inside it) and the line.
  wxString GetDefinitionLabel(const LspLocation &location) const;
  // Puts `locations` in `menu` (up to kMaxDefinitions; a last item that does
  // nothing says how many more there are).
  void AppendDefinitionItems(wxMenu *menu,
                             const std::vector<LspLocation> &locations);
  // Lists `locations` in a popup menu at the caret; the one chosen is shown.
  void ShowDefinitionMenu(const std::vector<LspLocation> &locations,
                          const std::optional<NavigationPlace> &from);
  // The language server named the symbols of the file: they are listed in the
  // outline dialog, and the status bar says when there are none or the request
  // failed. Only for the last request of this page (m_outlineRequestId).
  void OnDocumentSymbols(LspDocumentSymbolEvent &event);
  // The user chose a symbol in the outline dialog (or none: GetInt() is 0): it
  // is shown, and the place the user was at is kept to come back to (see
  // NavigationHistory).
  void OnOutlineDone(wxCommandEvent &event);
  // The column (from 1, in bytes) of the name `name` on `line` (from 1): a
  // server may count the column of a symbol in UTF-16 (see LspSymbol), so the
  // name is looked for in the line when it is not at `column`. `column` when
  // the line does not hold the name.
  int FindNameColumn(int line, int column, const wxString &name) const;
  // The context menu of the editor: Find Definition, and the edit commands.
  void BindEditorMenu();
  // The tools Document Outline, Navigate Back and Navigate Forward, after the
  // bookmarks.
  void AddNavigationTools();
  void OnOutlineTool(wxCommandEvent &event);
  // The tool of the Editor Converter, after the navigation tools.
  void AddConvertTool();
  // Shows or hides the terminal pane of the session.
  void AddTerminalTool();
  void OnConvertTool(wxCommandEvent &event);
  void OnConvertUI(wxUpdateUIEvent &event);
  void OnNavigateTool(wxCommandEvent &event);
  // They are enabled when MainNotebook has a place to go to.
  void OnNavigateUI(wxUpdateUIEvent &event);
  // Alt+click is Find Definition. While Alt is down the word under the mouse is
  // a link (underlined, with a hand): see UpdateDefinitionLink().
  void BindDefinitionLink();
  void OnEditorMouseMove(wxMouseEvent &event);
  void OnEditorLeftDown(wxMouseEvent &event);
  void OnEditorAltKey(wxKeyEvent &event);
  // The mouse left the editor or the editor lost the focus: no link.
  void OnEditorLinkReset(wxEvent &event);
  // Shows the word at `point` (in the editor) as a link when `altDown`, and
  // takes the link away when not.
  void UpdateDefinitionLink(bool altDown, const wxPoint &point);
  void OnEditorContextMenu(wxContextMenuEvent &event);
  // Puts the caret at the mouse (`screenPos`), unless it is in the selection.
  void MoveCaretToMouse(const wxPoint &screenPos);
  // Whether `screenPos` is over the margins of the editor (line numbers,
  // bookmarks), which have no menu.
  bool IsInMargin(const wxPoint &screenPos) const;
  // Just below the caret, in the coordinates of the editor: where a menu that
  // is not opened by the mouse goes.
  wxPoint GetCaretPoint() const;
  // Adds Find Definition, Find References, and a C++ swap item when applicable.
  void AppendCodeNavigationItems(wxMenu *menu);
  // Adds the C++ counterpart item only to the editor context menu.
  void AppendCppSwapItem(wxMenu *menu);
  // The edit commands (Undo ... Select All) in `menu`: each item is added and
  // bound to OnEditCommand() together.
  void AppendEditItems(wxMenu *menu);
  void AppendEditItem(wxMenu *menu, int id, bool enabled);
  void OnEditCommand(wxCommandEvent &event);
  // Finds the same-folder C++ counterpart on a worker before opening it.
  void SwapCppFile();
  // Starts the owned counterpart worker and queues its answer to this page.
  void StartCppCounterpartLookup(CppCounterpartFinder finder);
  // Opens a found counterpart while this page is still showing.
  void OnCppCounterpartFound(CppCounterpartEvent &event);
  // The tools of the bookmarks and of the editor options on the toolbar.
  void OnBookmarkTool(wxCommandEvent &event);
  // Next Bookmark, Previous Bookmark and Clear All are enabled when the file
  // has a bookmark.
  void OnBookmarkUI(wxUpdateUIEvent &event);
  // The user toggled Show Line Numbers or Highlight Word on the toolbar.
  void OnEditorOptionToggled(wxCommandEvent &event);
  // An editor option changed (on any page, or in the Edit menu): the tools of
  // the line numbers and of the highlighted word follow it.
  void OnEditorOptionsChanged(wxCommandEvent &event);
  // The search bar sends these to its parent, this page.
  void OnSearchBarFind(wxCommandEvent &event);
  void OnSearchBarReplace(wxCommandEvent &event);
  void OnSearchBarReplaceAll(wxCommandEvent &event);
  void OnSearchBarClose(wxCommandEvent &event);
  // Hides the search bar and gives the focus to the text.
  void CloseSearchBar();
  // Replaces every match of the search, as one undo step. How many.
  int ReplaceAll(const wxString &with);
  void ReportReplaced(int count);
  // Takes the text and the options of the search from an event of the bar.
  void TakeSearch(const wxCommandEvent &event);

  // Selects the next match from the selection, in the given direction, and
  // wraps around once. False if there is none. `incremental` (the text is
  // being typed) looks from the start of the selection: the match it has
  // stays if it still matches.
  bool FindIn(bool forward, bool incremental = false);
  int FindSearchFlags() const;
  void FileSaved(const Status &status);
  // Tells the views (wxEVT_FILE_SAVED) that the file was saved.
  void SendSaved();
  void OnSave(wxCommandEvent &event);
  void OnSaveUI(wxUpdateUIEvent &event);
  void OnTerminalTool(wxCommandEvent &event);
  void OnTerminalToolUI(wxUpdateUIEvent &event);
  void OnReload(wxCommandEvent &event);
  // The user toggled Wrap Lines on the toolbar of this page.
  void OnWrapToggled(wxCommandEvent &event);
  // The setting changed (on any page): this page follows it.
  void OnWrapLinesChanged(wxCommandEvent &event);

  // Puts the document back into the "has unsaved changes" state.
  void MarkModified();
  void OnKeyDown(wxKeyEvent &event);
  void OnSavePointChanged(wxStyledTextEvent &event);
  // Asks for a file, saves the text there, and the page is that file from now
  // on (wxEVT_FILE_PATH_CHANGED). False if the user cancelled or it failed.
  bool SaveAs();

  wxString m_path;
  Account m_remoteAccount;
  bool m_saving{false};
  // The watch of the file, for as long as the page has it.
  std::unique_ptr<WatchedFileLocker> m_watch;
  // See LoadText().
  bool m_transient{false};
  // See LoadUntitled().
  bool m_untitled{false};
  // Counts the calls of GotoLine(): the deferred centring of a call that is
  // not the last one is dropped.
  int m_viewSerial{0};
  // Joinable, and owned by the page so the page (the event sink) is alive for
  // as long as the thread runs: the destructor joins it.
  std::thread m_saveThread;
  // The C++ counterpart check observes m_stopCppSwap between candidates.
  std::thread m_cppSwapThread;
  // Prevents another counterpart check while this one is running.
  bool m_cppSwapBusy{false};
  std::atomic<bool> m_stopCppSwap{false};
  Editor *m_editor{nullptr};
  // The state of the editor before a reload of a remote file, until the text
  // arrives (LoadRemote()) and it is put back.
  std::unique_ptr<EditorState> m_reloadState;
  wxAuiToolBar *m_toolbar{nullptr};
  SearchBar *m_searchBar{nullptr}; // Hidden until Find
  wxString m_findText;             // What the last search looked for
  int m_findOptions{0};            // Its SearchBar::kWholeWord / kMatchCase
  // Where the file is with the language server.
  EditorLspState m_lspState{EditorLspState::kInit};
  // The requests of this page that wait for their answer (see
  // LspManager::GetSemanticHighlightsFor()).
  std::unordered_set<RequestID> m_lspRequestIds;
  // The request of the last Find Definition that waits for its answer (0:
  // none).
  RequestID m_definitionRequestId{0};
  // The request of the last Find References that waits for its answer (0:
  // none), and the word that it was asked for.
  RequestID m_referencesRequestId{0};
  wxString m_referencesWord;
  // The request of the last outline that waits for its answer (0: none).
  RequestID m_outlineRequestId{0};
  // Where the caret was when that Find Definition was asked for: the place that
  // Navigate Back returns to, whatever the user did while the server worked.
  std::optional<NavigationPlace> m_definitionFrom;
  // See GetEditorUID().
  const FilePageUID m_uid;
  // Lets Ctrl+Tab (and the other global shortcuts) work while the
  // editor has focus.
  std::unique_ptr<AcceleratorInterceptor> m_acceleratorInterceptor;
  // The completion of words from the language server (Ctrl+Space, trigger
  // characters, a pause in typing).
  std::unique_ptr<EditorCompletion> m_completion;
  // The signatures of the function that is called at the caret, from the
  // language server (Ctrl+Shift+Space, trigger characters).
  std::unique_ptr<EditorSignatureHelp> m_signatureHelp;
};
