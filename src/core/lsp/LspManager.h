#pragma once

#include "core/FileEvent.hpp"
#include "core/IEditor.h"
#include "core/PageViewEvent.hpp"
#include "core/Status.h"
#include "core/lsp/LspClient.h"
#include "core/lsp/LspEvent.h"
#include "core/lsp/LspServerKey.h"

#include <map>
#include <memory>
#include <optional>
#include <vector>
#include <wx/event.h>
#include <wx/string.h>
#include <wx/timer.h>

// Where a server is on its way to being used.
enum class LspServerState {
  kChecking,        // Looking for the server on the machine
  kAwaitingConsent, // Not there: the user is asked if it may be installed
  kInstalling,      // Being downloaded and installed
  kInitializing,    // Launched, the handshake is not done
  kReady,           // Can be used
  kRestarting,      // The process ended: waiting to start it again
  kDeclined,        // The user said no to the install
  kFailed,          // Did not work (the message says why)
};

// The events of LspManager. They are sent on the EventNotifier, on the UI
// thread.
class LspManagerEvent : public wxCommandEvent {
public:
  explicit LspManagerEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : wxCommandEvent(type, id) {}
  LspManagerEvent(const LspManagerEvent &) = default;
  wxEvent *Clone() const override { return new LspManagerEvent(*this); }

  // The server that the event is about.
  const LspServerKey &GetKey() const { return m_key; }
  void SetKey(const LspServerKey &key) { m_key = key; }

private:
  LspServerKey m_key;
};

// The server is not on the machine, and the user has to say if Kennel may
// install it: answer with LspManager::Install() or LspManager::Decline().
// GetString() is the name of the program and its version. For a server that
// Kennel does not install (LspServerKey::GetTool() is null) it is the notice
// that the server was not found: GetString() is the command that installs it,
// and the answer is LspManager::Decline() (the notice was read).
wxDECLARE_EVENT(wxEVT_LSP_INSTALL_NEEDED, LspManagerEvent);
// The server of GetKey() is ready: LspManager::GetClientFor() gives its client
// now.
wxDECLARE_EVENT(wxEVT_LSP_SERVER_READY, LspManagerEvent);
// A server could not be made ready. GetString() says why.
wxDECLARE_EVENT(wxEVT_LSP_SERVER_FAILED, LspManagerEvent);
// A step of the life of a server, for the user to follow it (the Output View):
// looking for its program, installing it, starting it, ready, a failure.
// GetString() says what happens; GetInt() is 1 for a failure, 0 otherwise.
wxDECLARE_EVENT(wxEVT_LSP_STATUS, LspManagerEvent);

// The owner of the language servers, and the only thing a page talks to. One
// server for each LspServerKey. GUI-free; only the UI thread may call it.
//
// One timer, for all the servers, looks once a second for a server whose
// process ended, and starts it again after a delay that doubles with every
// failure in a row (1 s, 2 s, 4 s ... at most 60 s). It gives up after 5
// failures in a row; a server that ran for 60 s starts the count again.
class LspManager : public wxEvtHandler {
public:
  static LspManager &Get();
  ~LspManager();

  LspManager(const LspManager &) = delete;
  LspManager &operator=(const LspManager &) = delete;

  // Whether the client of the server of the file of `editor` is ready to be
  // used. Starts the server when there is none (check, install if the user
  // agrees, launch, handshake). False when it is not ready yet, or never will
  // be (no language server for the file, the user declined it, it failed): the
  // editor tries again when wxEVT_LSP_SERVER_READY comes.
  bool IsClientAvailableFor(IEditor *editor);

  // The file of the editor was loaded. The manager only finds the server of the
  // file (IEditor::GeLspServerKey()), starting it when there is none, and gives
  // the call to its client (LspClient::NotifyOpened()). Returns whether the
  // server has the file now. False when there is no client yet (nothing is
  // kept: the editor tells it again when wxEVT_LSP_SERVER_READY comes), or the
  // client could not send the file (see LspClient::NotifyOpened()).
  bool NotifyOpened(IEditor *editor);

  // The file of the editor is going to have another name (Save As): the servers
  // that have it open under the name that it has now are told that it is
  // closed. A page that is removed is told by the page event.
  void NotifyClosed(IEditor *editor);

  // The editor wants the semantic highlights of its text. The manager only
  // finds the server of the file (IEditor::GeLspServerKey()) and gives the call
  // to its client (LspClient::GetSemanticHighlightsFor()): it starts the server
  // when there is none (check, install if the user agrees, launch, handshake).
  // The answer comes as wxEVT_LSP_SEMANTIC_TOKENS with the returned ID. Nothing
  // (std::nullopt) when the server is not ready, or will never be (no language
  // server for the file, no session holds it, the user declined it, it failed):
  // nothing is kept, and the editor asks again when wxEVT_LSP_SERVER_READY says
  // that the server is.
  std::optional<RequestID> GetSemanticHighlightsFor(IEditor *editor);

  // The editor wants to know where the symbol at a place of its text is
  // defined (`line` and `character` from 0, `character` in bytes). Like
  // GetSemanticHighlightsFor(), the manager only gives the call to the client
  // of the server of the file (LspClient::GetDefinitionFor()); the answer comes
  // as wxEVT_LSP_DEFINITION with the returned ID. Nothing (std::nullopt) when
  // the server is not ready, or will never be, or does not have the file.
  std::optional<RequestID> GetDefinitionFor(IEditor *editor, int line,
                                            int character);

  // The editor wants the outline of its file. Like GetDefinitionFor(), the
  // manager only gives the call to the client of the server of the file
  // (LspClient::GetDocumentSymbolsFor()); the answer comes as
  // wxEVT_LSP_DOCUMENT_SYMBOLS with the returned ID. Nothing (std::nullopt)
  // when the server is not ready, or will never be, or does not have the file.
  std::optional<RequestID> GetDocumentSymbolsFor(IEditor *editor);

  // The editor wants to know where the symbol at a place of its text is used.
  // Like GetDefinitionFor(), the manager only gives the call to the client of
  // the server of the file (LspClient::GetReferencesFor()); the answer comes as
  // wxEVT_LSP_REFERENCES with the returned ID. Nothing (std::nullopt) when the
  // server is not ready, or will never be, or does not have the file.
  std::optional<RequestID> GetReferencesFor(IEditor *editor, int line,
                                            int character);

  // The editor wants the words that complete its text at a place (`line` and
  // `character` as for GetDefinitionFor()). `triggerCharacter` is the character
  // that was typed when it is one of GetCompletionTriggers(); empty when the
  // user asked. Like GetDefinitionFor(), the manager only gives the call to the
  // client of the server of the file (LspClient::GetCompletionsFor()); the
  // answer comes as wxEVT_LSP_COMPLETION with the returned ID. Nothing
  // (std::nullopt) when the server is not ready, or will never be, or does not
  // have the file.
  std::optional<RequestID> GetCompletionsFor(IEditor *editor, int line,
                                             int character,
                                             const wxString &triggerCharacter);
  // The characters after which the server of the file of `editor` offers words
  // by itself (`.`, `>`, `:`...). Empty when it has no server that runs: no
  // server is started for it.
  wxString GetCompletionTriggers(const IEditor &editor) const;

  // The editor wants the signatures of the function that is called at a place
  // (`line` and `character` as for GetDefinitionFor()). As for
  // GetCompletionsFor(), the call goes to the client of the server of the file
  // (LspClient::GetSignatureHelpFor()); the answer comes as
  // wxEVT_LSP_SIGNATURE_HELP with the returned ID.
  std::optional<RequestID>
  GetSignatureHelpFor(IEditor *editor, int line, int character,
                      const LspSignatureContext &context);
  // Whether the server of the file of `editor` is ready for a request now: the
  // calls above give nothing when it is not. Never starts a server.
  bool IsServerReady(const IEditor &editor) const;
  // The characters that open or update the signature help of the server of the
  // file of `editor`. Empty when it has no server that runs: no server is
  // started for it.
  LspSignatureTriggers GetSignatureTriggers(const IEditor &editor) const;

  // The editor wants the symbols of the whole workspace of its server that fit
  // `query` (what the user typed: the server filters and orders them). Like
  // GetDefinitionFor(), the manager only gives the call to the client of the
  // server of the file (LspClient::GetWorkspaceSymbolsFor()); the answer comes
  // as wxEVT_LSP_WORKSPACE_SYMBOLS with the returned ID. Nothing (std::nullopt)
  // when the server is not ready, or will never be, or the editor has no
  // server. An answer comes for each call, also for one that was replaced by a
  // newer query: the caller keeps the last ID and drops the others. What a
  // server answers to an empty query is up to it (some give nothing, some give
  // everything, cut at LspWorkspaceSymbols::kMaxSymbols).
  std::optional<RequestID> GetWorkspaceSymbolsFor(IEditor *editor,
                                                  const wxString &query);

  // The client of the server of `key` when it is ready. Otherwise an error that
  // says why (StatusCode):
  //  - kUnavailable: it is not ready yet (a server that is not known yet is
  //    started now: it is checked, installed if the user agrees, launched and
  //    initialized); try again when it says that it is ready.
  //  - kPermissionDenied: the user did not want it installed.
  //  - kNotAvailable: there is no server of this kind to install.
  //  - kUnknown: it failed, the message says why.
  StatusOr<std::shared_ptr<LspClient>> GetClientFor(const LspServerKey &key);

  // Ends every server (a running one is stopped) and forgets them all. For the
  // end of the application.
  void Shutdown();

  // The answer to wxEVT_LSP_INSTALL_NEEDED: install the server, or do not (also
  // the answer to the notice of a server that Kennel does not install:
  // Decline() there says that the notice was read). With `remember` the answer
  // is stored: the question is not asked again, here or the next time Kennel
  // starts, until the user takes the answer back in the Settings. Without it, a
  // "no" holds until Kennel ends, and a "yes" is asked again the next time.
  void Install(const LspServerKey &key, bool remember);
  void Decline(const LspServerKey &key, bool remember);

  // Starts to listen to the page events (wxEVT_PAGE_ADDED and the others): the
  // manager keeps what pages are open, and ends a server when no page needs it
  // any more. Call it once, before the first page is made.
  void Initialize();

private:
  LspManager() = default;

  // An open page, as the page events tell it. A server is needed while a page
  // matches it: a session or a terminal that works in the folder of the server
  // (same machine, the same working directory), or a file that is inside that
  // folder.
  struct Page {
    PageType m_type{PageType::kSession};
    // Account::GetId(): the machine.
    wxString m_machine;
    // A session or a terminal: its working directory. A file: the folder of the
    // file.
    wxString m_workingDir;
    // A file: its full path.
    wxString m_path;
    // A session or a terminal: its name.
    SessionRef m_ref;
  };

  // The client of the server of the file of `editor`, when it is ready: starts
  // the server when there is none. Null when it is not ready (or never will
  // be).
  std::shared_ptr<LspClient> GetReadyClientFor(IEditor *editor);
  // The client of the server of the file of `editor`, or null when the server
  // is not known. Never starts a server.
  std::shared_ptr<LspClient> FindClient(const IEditor &editor) const;
  // A file was saved: the client that has it open tells its server (see
  // LspClient::OnDocumentSaved()).
  void OnFileSaved(FileEvent &event);
  void OnPageAdded(SessionPageEvent &event);
  void OnPageRemoved(SessionPageEvent &event);
  void OnPageRenamed(SessionPageEvent &event);
  void OnPageMoved(SessionPageEvent &event);
  void OnPagesCleared(wxCommandEvent &event);

  // Whether an open page needs the server of `key`.
  bool IsNeeded(const LspServerKey &key) const;
  // Ends the servers that no open page needs (what the user declined stays).
  // With `force` every server is ended, without looking at the pages.
  void EndUnusedServers(bool force = false);

  // One server of the manager (see LspManager.cpp).
  class Entry;

  // The timer: every entry looks at its process.
  void OnTimer(wxTimerEvent &event);

  // The key is LspServerKey::GetKey().
  std::map<wxString, std::unique_ptr<Entry>> m_entries;
  // The pages that are open.
  std::vector<Page> m_pages;
  // Made with the first server, ended by Shutdown().
  std::unique_ptr<wxTimer> m_timer;
  // Shutdown() was called: GetClientFor() starts nothing any more.
  bool m_isShutdown{false};
};
