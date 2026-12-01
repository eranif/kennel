# Plan: files next to the session that owns them

Progress: `[x]` done, `[ ]` open. Tick a box when its commit is pushed.
Status as of 2026-11-30: decided with the user, nothing built yet.

## What it becomes
Today the main book (`MainNotebook::m_book`, a `GlyphBook`) has one tab for each page, sessions and
files side by side. After this work:

```
[ Test 1 (active) ] [ Kiro - Test 2 ] [ Claude Code - Test 23 ]      <- one tab for each session
-----------------------------------------------------------------
[ Claude Code ][ file.cpp ][ file2.cpp ] ..                         <- the inner bar of the session
-----------------------------------------------------------------
(the page that is showing)
```

- **Top bar**: sessions only (agents, plain terminals and jobs), with the group colours, the spinner
  and the status icon of today. No file in it, and no "Files" tab group.
- **Inner bar**: one tab is the session itself (the name of its agent, "Terminal" for a terminal);
  the others are the files the session owns. The session tab starts first, but **the user can
  move any tab, so nothing may assume that the session is at position 0** (find it by its type).
  **Hidden while the session has no file**, shown when the first one opens, hidden again when the
  last one is closed.
- A file belongs to one session for its whole life. One page for each file in the whole
  application: opening a file that is open shows it where it is.

## Rules (the user's decisions)
- **Who owns a file**
  - File -> Open File, a path clicked in a terminal or in the file explorer: the session that fits
    best, as `FindSessionAccountFor()` does today (same machine, working directory holds the path,
    the deepest one wins); otherwise the active session.
  - Untitled, a diff, a git text: the active session.
- **No session at all**: the actions that open a file are **disabled** (Open File, New File, the
  command line...). A workspace restores its sessions before its files.
- **Closing or archiving a session closes its files** (Save / Discard / Cancel as `CloseFile()`
  asks; Cancel stops the closing of the session). **Refresh (one or all) keeps them**: it is the
  same session.
- **A modified file marks the top tab of its session** with a small badge (drawn over the status
  icon, not instead of it), also on the active session. The inner tab of the file keeps its own
  modified icon.
- **Functions are under 20 lines** (CLAUDE.md). Every function written or touched obeys it: the
  long ones of `MainNotebook` that this work touches (`SwitchPage()`, `PageShown()`, `ShowPage()`,
  `RemovePage()`, `AddTab()`, `GroupPage()`...) are split into private methods with names that say
  what they do. No global helper, no anonymous-namespace helper, no `XxxOf` / `XxxFor` names.
- **No state that can be found or computed** (CLAUDE.md). Examples: "does this host have a modified
  file" is a loop over its files when asked, not a flag; "owner of a file" is the window parent chain
  of the page (`FilePage::GetOwnerHost()`), not a member; "is the inner bar shown" is "does the host
  have a file", not a bool. A cache has to say why it is one.

## Design
- **`SessionHost`** (`src/app/`, a `wxPanel`, one for each session): owns the inner notebook, a
  **`wxAuiNotebook` with `GlyphTabArt`** (`GlyphTabPainter::Style::Browser`), made like the one of
  `OutputView` and `SideView` (the art follows the theme, `prefs.tabOutlineColour` and the tab
  height: `wxEVT_APP_TAB_HEIGHT`; a new art for each theme). One page is the `SessionPage`, the
  others are `FilePage`s.
  - Style: tabs **fixed at the top** (`wxAUI_NB_TOP`, no `wxAUI_NB_TAB_SPLIT`: a tab cannot be
    dragged out into a split), **tabs can be re-ordered** (`wxAUI_NB_TAB_MOVE`).
  - **Closing**: no X on the tabs (no `wxAUI_NB_CLOSE_ON_ACTIVE_TAB` / `..._ON_ALL_TABS`). **A
    middle click on a tab closes it** (`wxAUI_NB_MIDDLE_CLICK_CLOSE`). **One X button on the bar,
    not on a tab** (`wxAUI_NB_CLOSE_BUTTON`: it closes the tab that is selected), if `GlyphTabArt`
    draws it (it takes the button drawing of `wxAuiTabArtBase`; to check in Phase 1): if it does
    not, it is left out for now.
  - The session tab is **found by its type** (`dynamic_cast<SessionPage *>` over the pages), never
    by an index. **Closing the session tab does nothing**: a veto on
    `wxEVT_AUINOTEBOOK_PAGE_CLOSE` when the page is the `SessionPage` (a middle click, the bar's X
    while the session tab is selected), with a message in the status bar: the session closes from
    its tab in the top bar. The inner tab does not close the session: that is destructive, and the
    top tab has it with the confirmation, the archive and the Save / Discard / Cancel of the
    files. The close event of a file page closes the file (`SessionHost::CloseFile()`: asks Save /
    Discard / Cancel).
  - It is a plain container around a custom drawn control, built in code like `MainNotebook` (not in
    `UI.wxcp`).
  - `GetSessionPage()`, `GetFiles()`, `FindFile(key)`, `AddFile(FilePage *)`, `CloseFile()`,
    `CloseAllFiles()`, `HasModifiedFiles()`, `ShowSession()`, `ShowFile(page)`, `GetPagesByRecency()`
    (see the switcher). The inner bar is shown when `GetFiles()` is not empty (computed, no flag).
  - Persisted: the order of the inner tabs (the files and the place of the session among them).
- **`MainNotebook`** keeps the top book, now of `SessionHost`s.
  - `GetPages()` -> `GetSessionHosts()`. `GetSessions()` stays (the session pages of all the
    hosts), and so does `FindFile(key)` (a loop over the hosts: the callers know a key, not a host)
    and one `GetAllFiles()` for the closing of the application, the workspace and the recents.
  - `FindSessionAccountFor(const FilePage *)` becomes **`FindOwnerHost(account, path)`**, which
    returns the `SessionHost *` (null when none fits). It takes an account and a path, not a page:
    the owner is needed before the page exists, because the page is created as a child of the inner
    book of its owner. The account for the language server comes from
    `host->GetSessionPage()->GetAccount()`.
  - `GetPageParent()` is for the session page only; a `FilePage` is created under its owner.
- **"Active" keeps its meaning**: `GetActiveSessionPage()` is not null only while the session tab of
  the active host is showing, `GetActiveFilePage()` only while a file tab is. So the menus and keys
  that ask (Find, Go to Line, `AcceleratorInterceptor`) need no change.
- **The page switcher (Ctrl+Tab, `PageSwitcherDlg`)** lists what the user can go to *from where
  they are*, so it has two scopes, chosen by the page that is showing (`GetActiveFilePage()`, no
  flag):
  - a **session** is showing -> the **sessions** (the top bar), most recently used first. The
    recency of a session is that of the latest page of its host in `m_recent`.
  - a **file** is showing -> the **inner tabs of the active session** (its files and the session
    tab itself, which is the way back to the terminal), most recently used first.
  - Choosing a session shows the page its host had selected last (the inner notebook keeps its
    selection: nothing is stored for it). Choosing an inner tab selects it.
  - `m_recent` stays one list of `SessionRef`s (sessions and files); the scope only filters it:
    `MainNotebook::GetSessionHostsByRecency()` and `SessionHost::GetPagesByRecency()`. The rows of
    the dialog get the **session name in the group column** for a file (it was "Files").
  - `PageSwitcherDlg` itself needs no new class: `SwitchPage(forward)` builds the rows
    (`DescribePage()` for a session, for a file) from the scope, and `OnPageSwitcherDone()` shows the
    chosen one. `SwitchPage()` is 28 lines now: split it (`GetSwitcherScope()`,
    `BuildSwitcherItems()`, `OpenSwitcher()`).
  - Open: from a file, to reach **another** session is two steps (Ctrl+Tab to the session tab,
    release, Ctrl+Tab again). The alternative is to add the other sessions after the inner tabs in
    the same list. To decide with the user.
- **`GetKennelManager()` (`IManager`) is the one place that answers "what is active"**, for the core
  and for the application. Today it knows editors only. It grows, GUI-free (`src/core/`):
  - a small interface **`ISession`** (the account with the working directory, the name, the group,
    `IsPlainTerminal()`, a UID like `FilePageUID`), implemented by `SessionPage`;
  - `IManager::GetActiveSession()` (the session of the host that is showing, whichever of its tabs
    is selected), `GetAllSessions()`, `FindSessionByUID()`;
  - `IEditor` gets `GetSession()` (the `ISession` of its host), which replaces what
    `FilePage::ResolveSessionAccount()` and `m_sessionAccount` do today: the owner is the window
    parent chain, nothing is kept.
  - `KennelManager` (`src/app/`) implements them with `GetMainView()->GetSessionsBook()`. The
    application code that needs the host itself (`SessionHost`, a GUI class) asks the notebook, not
    the core interface.
  - The switcher, the menus (`CanFind...`) and `FilePage` ask `GetKennelManager()` for the active
    session and editor instead of walking the notebook.
- **Page events** (`wxEVT_PAGE_ADDED`, ...) for a file are sent as today; the side views follow the
  page that is showing (`RevealFile()`).
- **Persistence**: `SessionFile` gets the owner (group and session name). An old `workspace.json`
  without it: the best match, else the first session. The saved order of the tabs and the recents keep
  naming sessions and files; a file is found through its host.

## Phases
Each phase builds and works on its own.

### Phase 1 - `SessionHost`, no visible change
Built on 2026-11-30 (not committed, **not run**): the build is clean. What it did:
`SessionHost` (`SessionHost.hpp/.cpp`, a `wxPanel` with the `wxAuiNotebook` + `GlyphTabArt`, the
veto of the session tab, the bar hidden with `SetTabCtrlHeight(0)`); `AddSessionPage()` makes the host
first; the top book holds hosts for the sessions and the files as before. The `m_book` calls that
take a page go through four small helpers (`GetTabWindowFrom()`, `GetPageFromTabWindow()`,
`FindTabIndex()`, `GetPageAtTab()`), so `GetPages()`, `GetSessions()`, `RefOf()`, `FindPage()` and
`GetCurrentPage()` keep their meaning and the host is only seen by the code that builds the tabs.
`GetSessionHosts()` is there. `SessionPage::GetHost()` (the parent chain, nothing kept) and
`SessionPage::Notify()` sends to the main notebook. The long functions that were touched
(`SyncWorkspaceToDisk()` was 100 lines, `GroupPage()`) were split.
Not verified: that `SetTabCtrlHeight(0)` hides the bar, that the bar's X is drawn, the layout of
the page in the inner notebook, and all the paths below by running.
- [ ] `SessionHost`: a `wxPanel` with the inner `wxAuiNotebook` (`GlyphTabArt`). The `SessionPage` is
      a page of that notebook **from the start**, and the tab bar is hidden
      (`SetTabCtrlHeight(0)`; `-1` shows it again). Nothing is re-parented when a file arrives:
      `SessionHost::UpdateTabBar()` (called after a file is added or removed) sets 0 or -1 from
      `GetFiles().empty()`. Check that 0 hides the bar completely.
- [ ] `AddSessionPage()` makes the host (parent: the top book), then the `SessionPage` with the inner
      notebook as its parent. The bottom-terminal clone of a session (`SessionPage::Clone()`, the
      `owner` argument) is not changed.
- [ ] The top book holds hosts for the sessions; every use of `m_book->` that takes a page (74 in
      `MainNotebook.cpp`) works on the host; `GetPages()` -> `GetSessionHosts()`; `RefOf()`,
      `FindPage()`, `GetCurrentPage()` return the session page of a host.
- [ ] Files stay for now as pages of the top book, next to the hosts (a mixed book, until Phase 2);
      `GetSessionHosts()` skips them.
- [ ] `SessionPage::Notify()` sends its events (`wxEVT_SESSION_EXITED`, `CLOSE_REQUESTED`,
      `PROGRAM`, `CWD`, `CHANGED`, `SUMMARY_READY`) to `GetParent()`, which was the notebook: it is
      the inner notebook now. Send them to the main notebook (found, not kept); check the other
      `GetParent()` uses of `SessionPage.cpp`.
- [ ] Closing in the inner notebook (see Design): no X on the tabs, a middle click closes a tab, the
      bar's X if `GlyphTabArt` draws it, and the session tab vetoes the close.
- [ ] `wxAuiNotebook` handles Ctrl+Tab as page navigation: check that the interceptor gets the key
      first (it opens the switcher) once an inner notebook has more than one page.
- [ ] Read every user of what changed (CLAUDE.md "Build & verify"), and the startup path: restoring
      the sessions; jobs, tmux, Duplicate, Restore archived.

### Phase 2 - Files in the hosts
Built on 2026-12-01 (not committed, **not run**). Done: `FileOrigin` (core), `SessionHost::OwnsFile()`,
`AddFile()`, `UpdateFileTab()`, `RemoveFile()`, `SelectPage()`; `FindOwnerHost()`, `GetActiveHost()`; the
four creation sites make the page under its host; `GetPages()` is gone; a click on an inner tab and the
close of an inner tab (middle click, the bar's X) go through the main notebook
(`wxEVT_SESSIONHOST_PAGE_SHOWN`, `CloseFileByKey()`); the openers are disabled, and say why, with no
session. From the review: **closing, archiving, closing a group and closing all sessions now close the
files of the session first** (Save / Discard / Cancel; Cancel keeps the session) - this is the
minimum of Phase 4; and the restore keeps the files of the last run in the workspace when no session
came back. `FindSessionAccountFor()` is gone: the owner of a page is its host. `kFilesGroupName` is
still the group of a file in a `SessionRef` (recents, the saved order, the switcher) until Phases 3
and 5; the tab group of the files is gone.
- [ ] `FindOwnerHost(account, path)`; `FindOrOpenFile()`, `OpenLocalFile()`, `OpenFileAt()`,
      `OpenRemoteFile()`/`ShowRemoteFile()`, `NewFile()`, the diff and git texts: all create the
      page under the owner (the rules above).
- [ ] The Files tab group goes away.
- [ ] The inner bar: shown while the host has a file.
- [ ] The actions that open a file are disabled with no session.

### Phase 3 - Showing a page, the switcher, the manager
- [ ] `ShowPage()`, `SelectTab()`, `PageShown()`, `GetCurrentPage()`, `GetFallbackPage()`: select
      the host, then the inner tab (found by type, not by index).
- [x] `ISession`, `IManager::GetActiveSession()`, `GetAllSessions()`, `FindSessionByUID()`,
      `IEditor::GetSession()`; `KennelManager` implements them; `FilePage` drops
      `m_sessionAccount` and `ResolveSessionAccount()`.
- [ ] The page switcher: DECIDED (2026-12-01) to keep it as it is for now: one list of every session and file by recency (top and inner tabs). The two scopes above are not built. Open: the group column of a file (now "Files") could show its session.
- [ ] The files of a closed file: the page used before is shown (in its host).

### Phase 4 - Closing
- [ ] Closing and archiving a session closes its files first (Save / Discard / Cancel); Cancel stops
      the whole closing. Closing a file removes its inner tab only. Close All.
- [ ] Refresh keeps the files (check whether it rebuilds the `SessionPage`: then the host swaps
      page 0 and leaves the files alone).

### Phase 5 - Persistence
- [ ] The owner in `workspace.json`; restore (local files at once, remote ones when they arrive);
      the order of the tabs; the recents. An old file without an owner.

### Phase 6 - Details
- [ ] Tab labels and tooltips of the inner bar; the session tab cannot be closed from the inner
      bar (the session closes from the top tab); the context menus of the tabs and of the bar;
      the inner tabs follow the theme, the outline colour and the tab height like the other books.
- [ ] The modified badge on the top tab (`HasModifiedFiles()` is a loop; check whether `TabIcon`
      takes another badge next to `GetTabBadge()`).
- [ ] Release notes and README.

## Risks
- `wxAuiNotebook` (unlike `GlyphBook`) lets the user drag tabs: the style must keep the tabs from
  leaving the notebook, and the host must not assume an order. Check `wxAuiNotebook` events
  (`wxEVT_AUINOTEBOOK_PAGE_CHANGED`, `..._PAGE_CLOSE`, `..._END_DRAG`) for the session tab. The
  veto of `..._PAGE_CLOSE` must hold for every way to close.
- `MainNotebook` is about 3,000 lines of bookkeeping (pages, recents, restore, remote fetches). Phase 1
  first, so a wrong assumption shows early.
- The restore of remote files (they arrive after the sessions) and the keys of `m_restoringFiles`,
  `m_fetchingRemote`, `m_gotoAfterFetch`.
- A page that is destroyed from a native callback: use `CallAfter` as the notebook does now.

## Not in this plan
Moving a file to another session (drag between inner bars), a file with no owner.
