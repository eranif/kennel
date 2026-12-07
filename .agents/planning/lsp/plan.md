# Plan: LSP support in Kennel

Progress: `[x]` done, `[ ]` open. Tick a box when its commit is pushed.
Status as of 2026-12-07 (everything below marked done is pushed, up to `a8c32e4`, except signature help).
clangd works on this machine from start to end: the install question, launch, handshake,
`didOpen` / `didChange` / `didSave` / `didClose`, semantic highlights for C and C++, the watcher
with its backoff, the dead-server flow, and ending the servers that no page needs. The user saw
the highlights work. Verified by running (2026-11-28): local, WSL and ssh files (install,
handshake, highlights); a killed server is restarted and the pages register again; quitting
with C++ files open. Not verified by running: Save As and reload.
Built since, not tried by running yet: the servers for Go, Rust, Python and PHP (Phase 9), Find
Definition (Phase 4), the Document Outline (Phase 5) and signature help (Phase 8). The user says
that Ctrl+Space (code completion) works.

## Context
Kennel opens files in `FilePage` (an `Editor`, a `wxStyledTextCtrl`) for this machine, a WSL
distribution and an ssh host. Before LSP the editor had syntax colours and brace matching only.
LSP (Language Server Protocol) adds what a language server knows: semantic colours, go to
definition, find references, completion, rename, document symbols.

Kennel is not an IDE: the main use is reading and reviewing what an AI agent wrote. So the order
is **read features first** (semantic highlighting, go to definition, document outline, workspace
symbols, find references), and the editing features (code completion, rename) come later.

Rules to keep (CLAUDE.md, and what the user said in this work):
- **Ask, do not assume**: a class, a place, a name or a behaviour that the user did not give is the
  user's decision. Do what was named, nothing more.
- Never hand-edit `UI.cpp/UI.hpp` (use the `wxcrafter` skill); no exceptions (`Status` /
  `StatusOr`); `src/core/` GUI-free; **never a detached thread**; helpers are methods of the object
  (not free functions, not anonymous namespaces, not `XxxOf` / `XxxFor` unless the user named it);
  `KLOG_*`; no mirrored state (ask the runtime); build and `clang-format` before every commit;
  commits signed off (`-s`), no Co-Authored-By, no push without approval.
- **Events go through `EventNotifier`** (not to a window, not to `wxTheApp`), so that `src/core/`
  can handle them too. Event classes that the core needs live in `src/core/`.
- **No UI component is cached** by a core class: no `IEditor *`, no `weak_ptr` to a page. What the
  core needs it copies at the call, or fetches from the live application (`IManager`).

## What is already there
- `Process::StartInteractive` + `Write` + `Stop`: a child with stdin open and an output callback.
  This is how **every** server runs (see `LspServer`). It delivers chunks, not messages (framing
  is `JsonRpcFramer`'s). It has no "the process ended" notification: the manager polls
  `IsRunning()`.
- `wsl.exe -d <distro> --exec <cmd>` and `ssh <host> <cmd>` through `Process`: a WSL or ssh server
  is a local child of `wsl.exe` or `ssh`.
- `RemoteInstaller` + `ToolDescription`: installs a pinned tool into `~/.kennel/bin` of an account
  (used for clangd 23.1.0, binary only, limit 256 MB).
- `Account` (this machine / WSL / ssh), `FilePage::GetAccount()` and `GetAccountPath()`.
- `DialogAnswers` (`dialog-answers.json`) and the "Answers" page in Settings: a stored "No" to the
  install question, taken back by the user.
- Page events (`PageViewEvent`, `src/core/`): `wxEVT_PAGE_ADDED/REMOVED/RENAMED/MOVED/...`, for
  sessions, terminals and files, with the working directory, the page type, the path, the old file
  path and, for a file, the ID of its editor.
- `FileEvent` (`src/core/`): `wxEVT_FILE_SAVED` carries the editor ID; the save events
  (`SAVE_STARTED`, `SAVE_DONE`) go through the `EventNotifier`.

## Design

All LSP classes are in `src/core/lsp/` (GUI-free). What the core knows of the application is only
`IEditor` and `IManager` (both in `src/core/`); the application implements them.

**The interfaces (`src/core/`)**
- `IEditor` (implemented by `FilePage`): `GetAccount()`, `GetFilePath()` (in the notation of the
  account, a Linux path for WSL), `GetLanguageId()` (an `LspLanguage`), `GetText()`,
  `GetChangeCounter()` (counts inserts and deletes, never goes back), `GetEditorUID()`
  (`FilePageUID`, unique, never zero), `GetSessionAccount()` (the account of the session that
  holds the file, found once when the file is loaded), `NotifyLspTerminated()`. `GetServerKey()`
  is a method of the interface: it builds the `LspServerKey` from `GetSessionAccount()` and the
  language.
- `IManager` (implemented by `KennelManager` in `src/app/`): `GetActiveEditor()`,
  `GetAllEditors()`, `FindEditorByUID()`. `KennelApp` gives it to the core with
  `SetKennelManager()`; the core gets it with `GetKennelManager()` (`core/Globals.hpp`).

**The LSP classes (`src/core/lsp/`)**
1. `JsonRpcFramer`: cuts the output of the server into `Content-Length` messages on a thread of its
   own, and gives them to `LspClient::OnParsed()` on the UI thread.
2. `LspServer`: one server process (`kLocal` / `kWsl` / `kSsh`). `LspServerKey` is
   `{ Account (with the m_rootDir of a session), LspKind }`, with `GetKey()` (a readable text),
   `GetProgram()`, the install question and its answer key.
3. `LspClient`: owns one `LspServer` and one `JsonRpcFramer`; does the handshake (it asks for
   `utf-8` positions and semantic tokens) and **all the work of the editors**:
   - `NotifyOpened(editor)`: `didOpen` (or `didChange` for a reload); returns whether the server
     has the file. The version is the change counter.
   - `GetSemanticHighlightsFor(editor)`: `didChange` when the change counter moved, then
     `textDocument/semanticTokens/full`. Returns a `RequestID`. The answer is decoded
     (`LspSemanticTokens`) against the text of the live editor (fetched with `FindEditorByUID`),
     dropped if the text changed, and sent as `wxEVT_LSP_SEMANTIC_TOKENS`.
   - `CloseDocument(editor)`, `OnDocumentSaved(editor)` (`didClose`, `didSave`),
     `NotifyTerminated()` (tells every editor that has a file open on it).
   - It keeps only a map `FilePageUID -> change counter` (what the server has) and the requests
     that wait. No text, no editor.
4. `LspManager`: a **thin** owner of the servers (`LspManager::Get()`), one `Entry` per
   `LspServerKey`: a state machine (`kChecking`, `kAwaitingConsent`, `kInstalling`, `kInitializing`,
   `kReady`, `kRestarting`, `kDeclined`, `kFailed`) that owns the `RemoteInstaller` and the client.
   - `GetClientFor(key)` returns the client when ready and starts what is missing otherwise;
     `IsClientAvailableFor(editor)`; `NotifyOpened(editor)`; `NotifyClosed(editor)` (Save As);
     `GetSemanticHighlightsFor(editor)`. They find the server with `editor->GetServerKey()` and
     give the call to its client. **Nothing is queued or kept**: when the client is not ready the
     answer is "not available", and the editor asks again on `wxEVT_LSP_SERVER_READY`.
   - It listens to the page events: it keeps the list of open pages, ends the servers that no page
     needs (a session or terminal in the folder of the server, or a file inside it), and forwards
     a removed file (`didClose`) and a saved file (`didSave`) to the client.
   - One timer for all servers (1 s): a dead process is noticed (`IsRunning()`), the client tells
     the editors (`NotifyTerminated()`), and the server starts again with a backoff (1 s, doubling,
     60 s at most, 5 failures give up, a run of 60 s starts the count again).
   - `Shutdown()` (from `~MainFrame`) stops every server.
5. Events: `LspManagerEvent` (`wxEVT_LSP_INSTALL_NEEDED`, `wxEVT_LSP_SERVER_READY`,
   `wxEVT_LSP_SERVER_FAILED`) and `LspEvent` (the base of the answers: `RequestID`, account, path)
   with `LspSemanticTokensEvent` (`wxEVT_LSP_SEMANTIC_TOKENS`, the words by kind:
   `{ kClass => {...}, kFunction => {...}, kVariable => {...} }`). Later answers (completions,
   symbols, outline) derive from `LspEvent`.
6. `LspUri`, `LspLanguage`, `LspSemanticTokens` (token types -> words), `Clangd` (the
   `ToolDescription`).

**The editor side (`src/app/`)**
- `FilePage`: after the content is loaded (`LoadLocal`, `LoadRemote`, Save As) it resolves its
  session account once (`ResolveSessionAccount()`, the deepest session whose working directory
  holds the file), then `NotifyLanguageServer()`. Its state is `EditorLspState`: `kInit`,
  `kPendingReady` (no client yet: waits for `wxEVT_LSP_SERVER_READY`), `kRegistered`. It keeps the
  `RequestID`s that it waits for in a set and takes an answer only for its own ID. A page with no
  session looks again when a session is added (`wxEVT_PAGE_ADDED`).
- `Editor`: counts the changes (`GetChangeCounter()`, text inserts and deletes only) and colours
  the words: functions in keyword set 1 (`wxSTC_C_WORD2`), classes in set 3 (`wxSTC_C_GLOBALCLASS`),
  variables in a substyle of `wxSTC_C_IDENTIFIER` (as CodeLite does), re-applied when the theme
  rebuilds the lexer.

Where the server runs follows the file: a local file -> local server; WSL file -> server inside
the distro (Linux paths); ssh file -> server on the host. The working directory of the server is
**the one of a session** (no search for `.git` or other markers).

Never install anything without the user: a missing server is offered ("Install clangd on X?"
through `RemoteInstaller`, with a short title and the details in the extended message); a "No" is
stored in `DialogAnswers` and the user takes it back in Settings.

### The flow of a file
1. The file is loaded. `FilePage::ResolveSessionAccount()` finds the session that holds it. No
   session, or no language server for the file: the page waits for nothing (`kInit`), or looks
   again when a session is added.
2. `NotifyLanguageServer()`: `LspManager::IsClientAvailableFor()` starts the server when there is
   none (check, install question, launch, handshake). Not ready: the page is `kPendingReady`.
3. When `wxEVT_LSP_SERVER_READY` comes, a waiting page runs step 2 again.
4. Ready: `LspManager::NotifyOpened()` -> `LspClient::NotifyOpened()` sends `didOpen`; then
   `GetSemanticHighlightsFor()` sends the changes since (`didChange`) and the request.
5. The answer is decoded and sent as `wxEVT_LSP_SEMANTIC_TOKENS` with the `RequestID`; the page
   whose set holds the ID colours the words.
6. A save sends `didSave`; closing the page sends `didClose`; Save As closes the old path before
   the name changes and registers the new file as a file of its own.
7. The last page that needs a server closes: the manager ends it. The process dies: the clients
   tell the editors, which go back to waiting, and the restarted server brings the ready event.

`StatusCode` (`core/Status.h`): `kUnknown`, `kUnavailable` (not ready, on its way), `kPermissionDenied`
(the user said no), `kNotAvailable` (nothing to use, waiting does not help).

## Phases

### Phase 1 - Server, client, manager (`src/core/lsp/`)
- [x] `JsonRpcFramer`, `LspServer` (local, WSL, ssh as local processes).
- [x] `LspClient`: handshake, requests, responses, notifications, the files that are open.
- [x] `LspManager`: `GetClientFor()` and the flow (check, install, launch, handshake), the install
      question in `MainFrame`, the stored answer and the "Answers" page, the watcher with its
      backoff, ending the servers that no page needs, `Shutdown()`.
- [x] clangd `ToolDescription` (23.1.0), `StatusCode`, `LspUri`, the logging (`LSP | `, `--log-level`,
      `--stdout`).
- [x] The page events in `src/core/` (`PageViewEvent`), for sessions, terminals and files.

### Phase 2 - Document sync
- [x] `didOpen`, `didChange` (the whole text, from the change counter), `didSave`, `didClose`.
- [x] `IEditor`, `IManager`, `KennelManager`; the editor ID; `FileEvent` in `src/core/`.
- [x] A server that dies: `NotifyTerminated()`, the editors register again on the ready event.
- [x] Remote files (ssh) and WSL files: tried, they work (the upload chunk of `SftpClient::PutFile`
      was raised from 32 KiB to 4 MiB: it was very slow).

### Phase 3 - Semantic highlighting (C and C++)
- [x] `textDocument/semanticTokens/full`, the legend, `utf-8` positions asked for (a server that
      counts in UTF-16 is not refused, see Decision 4), words by kind, keyword sets and a substyle in the C++ lexer.
- [x] When the editor asks for highlights: after the load, a reload, a Save As and a Save. Not
      while the user types: the request is expensive. The user decided that (2026-12-01).
- [x] Other languages, built (not tried by running yet): go (gopls), rust (rust-analyzer), python
      (pyright), php (phpantom_lsp), each with its `LspKind`, `LspLanguage` and a mapping in
      `Editor::ApplySemanticWords()` (one method for each lexer): Go uses the C++ lexer like C++,
      Rust the keyword sets 3 to 5, Python three substyles of the identifiers, PHP two substyles of
      the keywords (`$variables` are coloured by the lexer). New `EditorLang::kGo` / `kPhp`
      (the PHP lexer is `wxSTC_LEX_PHPSCRIPT`; wx has no Go lexer).

### Phase 4 - Go to definition
- [x] `textDocument/definition` through `LspManager::GetDefinitionFor()` (the manager gives the
      call to `LspClient::GetDefinitionFor()`, which sends the changes first) and the answer
      `wxEVT_LSP_DEFINITION` (`LspDefinitionEvent`: the locations, or the reason in
      `GetString()`; read by `LspDefinition`, with `LspUriPath` for the `file://` URI). Built, not
      tried by running.
- [x] The ways to ask: F12 and **Search → Find Definition** (enabled while a file is showing), the
      context menu of the editor (Find Definition, Undo, Redo, Cut, Copy, Paste, Select All; it
      replaces the menu of Scintilla), and **Alt+click** (while Alt is down the word under the
      mouse is underlined with a hand: `Editor::ShowLink()`). Ctrl+click is not used (Alt+click
      was chosen).
- [x] The answer: one place opens its file with the word at the place selected
      (`FileLocation::selectWord`, also for a remote file that is fetched first); several places
      are listed in a popup menu at the caret (up to 40, paths from the folder of the session); no
      place or an error says so in the status bar. `FilePage` keeps the ID of its last request and
      drops an older answer.
- [x] Back / forward after a jump: `NavigationHistory` (core: two stacks of places, the account
      with a path and a line and column; at most 100), owned by `MainNotebook` (`JumpTo()`,
      `NavigateBack()`, `NavigateForward()`). The place that is kept is the caret where F12 was
      pressed (taken with the request, so it does not depend on the page showing when the answer
      comes). Back and Forward open a file that was closed again (a remote one is fetched
      again). Keys: Alt+Left / Alt+Right (Ctrl+[ and Ctrl+] on macOS), in a group of the Search
      menu and as two tools of the file toolbar (blue and green arrows); enabled only while a
      file with a name is showing, so a terminal keeps Alt+Left. Built, not tried by running.
- Known limits: `character` is a byte offset, as for the semantic tokens (Decision 4: wrong on a
  UTF-16 server on a line with non-ASCII text); the link look (hand, underline) shows in every
  file, also where there is no language server; only the jumps of Find Definition are kept (not a
  click in the file explorer, a search result, Go to Line or a compiler error); the places are
  lines, so editing a file moves what they point at; the history is not kept when Kennel ends;
  a file that does not open on Back or Forward has already moved from one stack to the other.

### Phase 5 - Document outline
- [x] `textDocument/documentSymbol` through `LspManager::GetDocumentSymbolsFor()` (the manager gives
      the call to `LspClient::GetDocumentSymbolsFor()`, which sends the changes first) and the
      answer `wxEVT_LSP_DOCUMENT_SYMBOLS` (`LspDocumentSymbolEvent`: the symbols, or the reason in
      `GetString()`; read by `LspDocumentSymbols`, which flattens a tree of `DocumentSymbol` with a
      depth, and also reads a flat `SymbolInformation` list). The client asks for the tree
      (`hierarchicalDocumentSymbolSupport`) and all the 26 kinds. Built, not tried by running.
- [x] A stale answer is refused: when the text changed since the request (`changeCounter`) the status
      bar says "Document Outline failed: The file changed, try again". A symbol that cannot be read
      does not hide its children.
- [x] The dialog `OutlineDlg` (`OutlineDlgBase` in `UI.wxcp`, a `wxDialog`: made with `new`, it
      shows and destroys itself, `wxEVT_OUTLINE_DONE` carries the line and the column to the
      `FilePage`, which jumps). It is over the editor: at its top, centred horizontally, half of
      its width and height. A search box (every word in the name or the kind) above a list with an
      icon and the name, the `detail` and the kind. The symbol that holds the caret is selected
      when it opens. Up / Down / Page Up / Page Down move, Enter chooses, Esc or another window
      getting the focus closes. The depth is empty space in front of the icon (made once for each
      icon and depth, with the scale factor of the screen); a typed filter shows no indent.
- [x] 18 icons `assets/symbol-<name>.svg` for the 26 kinds (`LspSymbol::GetIconName()`), loaded by
      `Bitmaps::LoadSymbolIcons()`. A variable is a solid dot; the "f" of a function and the lines
      of a method are cut out of their shape (even-odd fill: nanosvg has no masks), so they are
      transparent.
- [x] The key: **Search -> Document Outline...** (`Ctrl+Shift+O`, enabled while a file is showing,
      so a terminal keeps the key). **Open File has no shortcut now** (the user's decision).
      The choice jumps through `MainNotebook::JumpTo()` (Navigate Back returns), selecting the
      word of the symbol.
- [x] A **Document Outline** tool in the file toolbar. A jump looks the name up on its line, for a
      server that counts in UTF-16.
- Built, not tried by running: how the icons look at 16 px.

### Phase 6 - Workspace symbols
- [x] Step 1, the backend (built, not tried by running): `LspManager::GetWorkspaceSymbolsFor(editor,
      query)` gives the call to `LspClient::GetWorkspaceSymbolsFor()` (the server of the editor; the
      text is not sent first, the server answers from its index), and the answer is
      `wxEVT_LSP_WORKSPACE_SYMBOLS` (`LspWorkspaceSymbolEvent`: `LspWorkspaceSymbol` = an `LspSymbol`
      plus the file, or the reason in `GetString()`; read by `LspWorkspaceSymbols`: a
      `SymbolInformation` or `WorkspaceSymbol` list, a location with no range gives 1:1). The
      client tells the server the 26 kinds (`workspace.symbol.symbolKind`).
      At most 500 symbols come (`LspWorkspaceSymbols::kMaxSymbols`).
- [x] Step 2, the dialog (built, not tried by running): **Search -> Open Resource...** (`Ctrl+Shift+R`;
      **Start Review Buddy moved to `Ctrl+Shift+U`**), enabled while a file is showing.
      `WorkspaceSymbolDlg` (`WorkspaceSymbolDlgBase` in `UI.wxcp`, a `wxDialog` like Goto Anything:
      a popup gets no keyboard on macOS): a `wxSearchCtrl` above a list (icon and name, kind,
      file), the server is asked 250 ms after the last key, up / down / page keys, Enter jumps
      (`JumpTo()`, Navigate Back returns). It keeps the ID of its last request and drops the rest.
      `IEditor` is found by its UID for each query.
- [x] The files of the project in the same list (built, not tried by running): `FileLister`
      (`src/core/FileLister.*`, like `FindInFiles`: `rg --files` in the folder of the session of the
      editor, on this machine, WSL or ssh, on a thread that the object owns, batches as
      `wxEVT_FILE_LIST_BATCH` / `wxEVT_FILE_LIST_DONE`, at most 100000 files; git-ignored and hidden
      files are left out). `WorkspaceSymbolDlg` lists it once when it opens and matches each word of
      the text in the path from the folder (at most 100 rows), a file is a row of the kind File.
      The files and the symbols are mixed by how well their name fits the text (the same, starts
      with it, holds it, the rest), the symbols first at the same rank. A file opens at its top.
      rg must be installed on the machine (Find in Files installs it): else the status bar says so.
- [ ] Still open from step 2: `$/cancelRequest` for a request that was replaced; what an empty
      query shows (now: nothing, the list is cleared); hide the command when the server has no
      `workspaceSymbolProvider` (`LspClient::GetServerCapabilities()`); show that clangd is still
      indexing (`$/progress`): symbols of files it did not parse yet are not found.

### Phase 7 - Find references
- [x] `textDocument/references` (built, not tried by running): `LspManager::GetReferencesFor()` gives
      the call to `LspClient::GetReferencesFor()` (the changes are sent first; the declaration is
      included) and the answer is `wxEVT_LSP_REFERENCES` (`LspReferencesEvent`: the locations of
      `LspDefinition`, or the reason in `GetString()`).
- [x] The results are in a new **References** tab of the Output View (a page of `OutputViewBase` in
      `UI.wxcp`): `FindResultsView` in its `Kind::kReferences` form (no Stop button), made with
      `ShowResults()`. The places are grouped by file as `line:column`, a click or Enter opens one.
      The tab comes to the front. **Search -> Find References** (`Shift+F12`) and the entry
      **Find References** of the context menu of the editor, both for a file that is showing.
- [x] The text of each line: the places show at once as `line:column`, and `FileLineReader`
      (`src/core/FileLineReader.*`, a thread that the object owns, like `FileLister`) reads the
      files in the background (this machine, WSL through its share, a remote host with
      `SftpClient`; each file once, at most 8 MiB) and the view shows the lines a moment later
      (at most every 250 ms) with the word marked; a click then selects the word. A line that
      could not be read stays as `line:column`.
      Known limits: a remote host gets one `SftpClient::ReadFile()` (one connection) for each file,
      and a big list of references on ssh is slow (a batched read on one connection, like
      `ReadFirstLines()`, would fix it); the position of a reference is in bytes, as for Find
      Definition (Decision 4), so it is off after non-ASCII text on the line for a server that counts
      in UTF-16.
- [x] The editor colours the code of every `#if` section: the lexer does not follow the
      preprocessor any more (`lexer.cpp.track.preprocessor` is 0), so a section that depends on a
      macro it does not know is not shown as inactive code (without colours).

### Phase 8 - Editing features
- [x] Code completion (`textDocument/completion`): `LspManager::GetCompletionsFor()`,
      `wxEVT_LSP_COMPLETION`, `EditorCompletion` and our own popup `CompletionPopup`
      (`UI.wxcp`). It opens on Ctrl+Space, after a trigger character of the server and on a pause
      in a word of 3 letters or more.
- [ ] Completion: `completionItem/resolve`.
- [x] Signature help (`textDocument/signatureHelp`): committed (`dfdfe71`, `caffd2b`), not tried
      by running. `LspManager::GetSignatureHelpFor()`,
      `wxEVT_LSP_SIGNATURE_HELP`, `EditorSignatureHelp`, `SignatureHelpPopup` (`UI.wxcp`) and
      `SignatureText`. It opens on a trigger character of the server or Ctrl+Shift+Space, shows
      above the line with the active parameter in bold, and Up / Down choose an overload. It closes
      on Esc, a scroll, a focus change, a server that ends, or when the server has no signature
      there. The request has its `context`; a request of the user stays `Invoked` until the popup
      shows. Not shown: the documentation of a signature.
- [ ] To try by running: nested calls (`f(g(x), y)`); typing `(` at the right edge of the editor;
      scrolling right after `(`; a long C++ signature, also in dark mode; the completion list and
      the signature help open together; Ctrl+Shift+Space inside a Go string.
- [ ] Rename (a `WorkspaceEdit` across files; the riskiest, last).

### Phase 9 - Servers and install
- [x] clangd: `ToolDescription`, the ask-before-install message box, the remembered "No".
- [x] A server that is installed on this machine is used as it is (`platform::Which()` in
      `Helpers.cpp`: the `PATH` first, then MSYS2 on Windows, the usual folders on macOS and
      Linux, Homebrew's llvm and Xcode's tools included). Nothing is asked, so the install question
      and a stored "No" apply only when none is found. For WSL and ssh the install flow is
      unchanged. Tried on Windows (MSYS2 clangd: the colours are right, the headers are found).
- A version check of the clangd that was found: none (accepted risk).
- [x] rust-analyzer (release 2026-11-23: `.gz` on Linux and macOS, `.zip` on Windows) and
      phpantom_lsp (1.1.0: `.tar.gz` / `.zip`) are installed like clangd (`RemoteInstaller` reads a
      plain `.gz` now, `ReadGzFile()`); pinned with their checksums. gopls (`go install
      golang.org/x/tools/gopls@latest`) and pyright (`npm install -g pyright`, started as
      `pyright-langserver --stdio`) have no download: they are only looked for (`platform::Which`).
- [x] The question has a "Remember my answer" checkbox (a `wxRichMessageDialog`), for the install
      question and for the "not found" notice of the servers that are not installed. Remembered:
      the answer is stored and used the next time (a "yes" installs without asking). Not
      remembered: a "no" holds until Kennel ends, and a "yes" is asked again next time.
- [ ] A server that is only looked for (gopls, pyright) is looked for on this machine only: for a
      WSL distribution or an ssh host it fails with a message. It needs a shell on the machine (a
      login shell: `command -v`, run on a worker thread).
- [ ] pyright on Windows is a `.cmd` file of npm: starting it is not tried yet.

### Phase 10 - Polish and release
- [ ] A Settings page for the servers (list, enable or disable, restart, log level).
- [ ] The traffic of the server in the log behind a debug switch.
- [ ] Manual checks (no test suite). Done: local, WSL, ssh; a server that crashes (killed, restarts);
      quitting with C++ files open. Open: emoji and CJK (offsets); a big file; a server that is
      missing; two roots at once; Save As and reload; closing the last file; a file changed on
      disk (`workspace/didChangeWatchedFiles`).
- [x] Release notes (`release-notes/RELEASE_NOTES_3_0.md`) and README mention.
- [x] Signature help in the README and in the release notes of 3.2.0.

### Not scheduled
Diagnostics (`publishDiagnostics` is ignored today: squiggles, a "Problems" list), hover, code
actions, formatting. Add a phase when one is wanted.

## Open items and known limits
- A file that no session holds gets no server until a session that holds it is added.
- A failed server (`kFailed`) is not tried again: a warning is logged (the user's decision). A
  declined one stays declined until the user takes the answer back.
- `LspSemanticTokens::GetWords` parses the capabilities JSON on every answer, on the UI thread;
  cache the legend in the client if a big file shows a pause.
- A page that is destroyed without its remove event leaves its entry in the map of the client
  until the server ends (harmless).
- The review folder `828df2cb-...` is gone; its `response-1.md` still describes the older design.
- Completion and signature help send the column in bytes, like Find Definition (Decision 4): with
  a server that counts in UTF-16 (gopls) they can fail after non-ASCII text on the line. Code
  review raised it for signature help.

## Decisions (were open questions)
1. **Remote transport**: `ssh` runs as a local process, like WSL and local servers; needs the
   OpenSSH client and keys that work without a question (`BatchMode=yes`).
2. **One server per what**: per account, working directory (of a session) and language.
3. **Editing features** come after the read-only ones.
4. **Position encoding**: the client asks for `utf-8`; the offsets of the tokens are always taken
   as UTF-8 bytes, and a server that counts in UTF-16 is not refused (no converter: the offsets
   are right on a line that is ASCII; a word that is not valid text is skipped).
5. **A file with no session**: no server, until a session that holds it is added.
6. **Where the server is installed**: `$HOME/.kennel/bin/<server>`; the program path is built per
   machine (`LspServerKey::GetProgram()`).
7. **An installed server first**: on this machine `platform::Which()` is asked before anything;
   what it finds is used without a question and without a version check. The Kennel install
   (`~/.kennel/bin`) is for the machines where nothing is found, and for WSL and ssh. Reason:
   an installed clangd knows where the headers of its compiler are; the one that Kennel installs
   does not (no `--query-driver`), and without them the semantic tokens are missing.
8. **A "No" is remembered**: in `DialogAnswers`, per machine and server, shown in Settings.
9. **How the client learns that the server ended**: the manager polls `IsRunning()` once a second.
10. **UI components are not kept** by the core: a page is fetched from the live notebook by its
    editor ID (`IManager::FindEditorByUID()`).
