# Kennel: the main classes

Kennel shows many **sessions** (an AI agent, a plain terminal or a job) and the **files** that belong
to each of them. All the classes below are in `src/app/`; the GUI-free logic is in `src/core/`.

## Containment

```
MainFrame                        the window: menu bar, main toolbar, status bar
└── MainView                     the content: the panes and their layout
    ├── SideView                 File Explorer, Git, Activity
    ├── OutputView               Git terminals, Find in Files, References, Language Servers
    └── MainNotebook             the top bar: one tab for each session
        └── SessionHost  (1..n)  a session and its files, in an inner tab bar
            ├── SessionPage (1)  the terminal of the session
            ├── FilePage (0..n)  an open file (an editor)
            └── SessionPage (0..1)  the terminal pane, below the tabs
```

## The classes

| Class | Role | Responsible for |
|---|---|---|
| `MainFrame` (`wxFrame`) | The top-level window | Menus, toolbar and status bar; passes commands on to the notebook and the view; startup work (agent scan, update check, job scheduler). Reached with `GetMainFrame()`. |
| `MainView` | The content of the window | Docks the side bar and the Output View around the notebook (`wxAuiManager`); shows, hides, saves and restores the layout. Reached with `GetMainView()`; `GetSessionsBook()` is the notebook. |
| `MainNotebook` | **The owner of the pages** | Starting, closing, archiving and restoring sessions; opening and closing files; tab groups; recently used order, Ctrl+Tab and Navigate Back/Forward; writing `workspace.json`. It is the only source of truth for which pages and groups exist. |
| `SessionHost` (`wxPanel`) | One top tab | An inner `wxAuiNotebook` with the session and its files. Its tab bar shows only while there is a file. The session tab is found by type (tabs can be moved) and cannot be closed from this bar. The menu of a file tab. The terminal pane below the tabs, shared by the session and its files. |
| `SessionPage` | A running session | The terminal and the program in it (this machine, WSL or ssh; tmux through `TmuxMachines`); its status (starting, running, exited, error, detached) and activity (working, done, blocked); review buddy, duplicate with summary, search in the terminal. |
| `FilePage` (`wxPanel`) | An open file | The editor (`Editor`), find and replace, bookmarks; loading and saving (a remote file is saved over SFTP on a thread of the page); the language server features: highlighting, completion, definition, references, outline. |

## Interfaces

| Interface | Implemented by | Used for |
|---|---|---|
| `ISession` (`src/core/`) | `SessionPage` | What the core and the menus ask of a session |
| `IEditor` (`src/core/`) | `FilePage` | The same for an editor (Edit menu, language servers) |
| `IManager` (`src/core/`) | `KennelManager` | The active session and editor, lookup by ID, the selected text |
| `SearchablePage` | `SessionPage`, `FilePage` | Find in the page that is showing |

## Main flows

- **Start a session:** `MainNotebook::LaunchSession()` makes a `SessionHost`, then a `SessionPage` in
  it. The page first creates its terminal, then starts its program (in tmux, once the machine is
  ready).
- **Open a file:** the notebook picks the session that fits best (same machine, the deepest working
  folder that holds the path), else the active one, and makes a `FilePage` in that host. A file that
  is open is shown, not opened again. A remote file is read on a worker thread first.
- **Show a page:** the notebook selects the host and the page in it, then sends a page event on the
  `EventNotifier`; the side views follow it.
- **Close or archive a session:** its files are closed first (Save / Discard / Cancel). Cancel keeps
  the session.
- **Restore:** sessions come back first, then each file goes to the session that it was saved with.

## Design rules

- **Events, not callbacks:** the parts talk with wxWidgets events, mostly on the `EventNotifier`
  (`core/PageViewEvent.hpp`).
- **Find, do not keep:** a page finds its host through its parent windows, and the core finds a
  session or an editor by its ID through `IManager`.
- **The window does not wait for slow work:** remote files, hosts and the file tree are handled on
  threads that their owner joins.
