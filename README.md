<div align="center">

# Kennel

![Version](https://img.shields.io/badge/version-3.1.0-blue)
![License](https://img.shields.io/badge/license-BSD--3--Clause-green)
![Platforms](https://img.shields.io/badge/platforms-macOS%20%7C%20Linux%20%7C%20Windows-informational)

### An IDE for the new AI era

**Give a coding agent a task. Review what it builds, refine it together, and move on to the next one.**

| Platform | Download |
|---|---|
| **macOS** (Apple Silicon) | **[kennel-macOS_26.5.2_arm64.zip](https://github.com/eranif/kennel/releases/download/3.1.0/kennel-macOS_26.5.2_arm64.zip)** |
| **Windows 11** | **[kennel-3.1.0-amd64-installer.exe](https://github.com/eranif/kennel/releases/download/3.1.0/kennel-3.1.0-amd64-installer.exe)** |
| **Linux** | [Build from source](BUILDING.md) |

<p align="center">
  <a href="https://eranif.github.io/kennel/#demo">
    <img src="media/screenshots/kennel-3.0.png" alt="Watch Kennel promo video. Kennel is shown with an agent session, file explorer, Git, and activity panels.">
  </a>
</p>

**[▶ Watch Kennel promo video](https://eranif.github.io/kennel/#demo)**

</div>

---

## From Editing Files to Reviewing Changes

Traditional IDEs organize work around a project and the files you're editing. With coding agents,
the task becomes the starting point. You describe what needs to change, the agent writes a first
pass, and you review the result in the context of the codebase.

Kennel gives each task its own **session**, with the agent conversation, files, terminal, search,
code navigation, and Git tools together. A session can run an agent or a plain shell locally, in
WSL, or on a remote machine over SSH. When you switch tasks, the tools follow you to the right
folder and machine.

## The Development Cycle in Kennel

1. **Give the agent a task.** Describe the change and let the agent implement it. Follow its
   progress and step in when it needs a decision.
2. **Review and refine the code.** Inspect the diff, jump to the relevant files, and run checks in
   the session terminal. Make edits yourself or ask the agent for another pass.
3. **Commit and move on.** Once you're satisfied, stage and commit the change. Pick up another
   session with its conversation and open files in place.

---

## One Window, Multiple Workspaces and Machines

- **A workspace for every task.** Start a session for each task, repository, or branch, then switch
  between them with a click or keystroke. Each session retains its own files, tools, and state.
- **Consistent local, WSL, and remote workflows.** Whether a session runs locally, in a WSL
  distribution, or on an SSH host, Kennel provides the same agent, file, source-control, search,
  and code-intelligence workflow. Remote files open and save as naturally as local files.
- **Session-aware views.** Switching sessions also switches the file explorer, source-control view,
  and searches to the appropriate folder and machine.
- **Files remain in context.** Files open in the session they belong to, alongside the agent
  working on them, and close with that session.
- **Persistent workspaces.** After restarting Kennel or your computer, sessions and their files are
  restored, and agents resume their conversations. WSL and remote sessions run in tmux (3.3 or
  newer) and continue running while Kennel is closed.
- **Archiving.** Archive sessions that are not currently needed and restore them later with their
  files intact.

---

## Tools for Every Step of the Cycle

### Works with AI command-line agents

Kennel discovers **Claude Code**, **OpenAI Codex**, **Kiro CLI**, and **OpenCode** on your computer,
in WSL, and on remote machines when it first starts. It can also be configured for other
command-line tools.

New Claude Code agents start with `--permission-mode auto`, and new Codex agents with
`--approve-for-me`. The Codex argument requires **Codex 0.147.0 or later**: with an earlier
version, clear it from the agent's launch arguments in Edit Agents.

### Run tasks in parallel

Keep multiple agent sessions in one window and see which agents are working, finished, or waiting
for your input, even when their sessions are not visible.

### A terminal and more for every session

An agent session can open a terminal below it, on the agent's machine and in its folder. You
can duplicate a session with a summary of its work, or broadcast one message to several agents.

### Get a second pass with Review Buddy

**Review Buddy** starts a second agent to review the diff and send findings back to the coding
agent. Follow the review and stop it whenever you're ready to take over.

### Read and edit in context

Read, review, and refine agent-generated code in an editor with syntax highlighting, multiple
carets, bookmarks, word and brace highlighting, indentation guides, per-file indentation detection,
line-ending and indentation conversion, and search and replace. Files that change on disk, for
example when an agent edits them, are reloaded (local and WSL files).

### Code intelligence in every workspace

Kennel connects each session to a language server on the machine where the code resides. Features
include **code completion**, **signature help**, semantic highlighting (not for Python), **Find
Definition**, **Find References**, a **Document Outline**, and workspace symbol search. C/C++, Rust,
and PHP work locally, in WSL, and on remote machines; Go and Python work on local files.

### Find anything in any workspace

- **Goto Anything** finds any command in the application.
- **Open Resource** finds files and symbols in the workspace.
- **Find in Files** searches the workspace quickly, wherever it is hosted.
- A page switcher returns you to recently used pages.

### Review the diff and commit

See what changed, inspect history and file blame, and stage and commit when you're satisfied.
Push and pull from the same Git view for local, WSL, and remote repositories.

### A fast terminal

Every session includes a full terminal emulator, GPU-accelerated on macOS and Windows, that handles
high-volume agent output and full-screen programs. It supports mouse input, the clipboard, progress
reporting, and clickable file paths that open at the relevant line.

### Scheduled jobs

Run a command or send a prompt to an agent on an interval or at a scheduled time, whether or not you
are at your desk.

### Native on macOS, Windows, and Linux

Kennel is a native desktop application that follows each platform's conventions. It starts quickly
and remains responsive without relying on a web application shell.

### Highly customizable

Choose color themes and fonts, arrange the window and tabs, and tailor the editor to your workflow.

---

## Getting Started

1. **Install Kennel** from the download links at the top of this page, or
   [build it from source](BUILDING.md).
2. **Launch Kennel.** It looks for AI agents installed on your computer and can also search WSL and
   remote machines. Each discovered agent receives a toolbar button.
3. **Start a session.** Press **`Ctrl`+`T`** (**`Cmd`+`T`** on macOS), choose an agent, give the
   session a name, and choose its folder: locally, in WSL, or on a remote machine.
4. **Give the agent a task and review its work.** Open files directly from the agent's output or
   the session's file explorer. Inspect the diff, run checks, and refine the change before you
   commit.

---

## Keyboard Shortcuts

`Ctrl` is `Cmd` on macOS, except where noted.

| Action | Shortcut |
|---|---|
| Start a session | `Ctrl`+`T` |
| Start a terminal | `Ctrl`+`E` |
| Goto Anything | `Ctrl`+`Shift`+`P` |
| Open Resource | `Ctrl`+`Shift`+`R` |
| Find in Files | `Ctrl`+`Shift`+`F` |
| Code completion | `Ctrl`+`Space` (the `Ctrl` key, also on macOS) |
| Signature help | `Ctrl`+`Shift`+`Space` (the `Ctrl` key, also on macOS) |
| Find Definition | `F12` |
| Find References | `Shift`+`F12` |
| Document Outline | `Ctrl`+`Shift`+`O` |
| Switch pages, most recently used first | `Ctrl`+`Tab` (the `Ctrl` key, also on macOS) |
| Start Review Buddy | `Ctrl`+`Shift`+`U` |
| Archived sessions | `Ctrl`+`Shift`+`A` |
| Show or hide the side bar | `Ctrl`+`M` (the `Ctrl` key, also on macOS) |
| Show or hide the session terminal | `F6` |
| Show or hide the Output View | `Ctrl`+`` ` `` (`Ctrl`+`§` on macOS, the `Ctrl` key) |

Every other command and shortcut is available through **Goto Anything**.

---

## Learn More

- **[Release notes](release-notes/RELEASE_NOTES_3_0.md)**: what is new in Kennel 3.0. Earlier
  releases: [2.0](release-notes/RELEASE_NOTES_2_0.md), [1.4](release-notes/RELEASE_NOTES_1_4.md),
  [1.3](release-notes/RELEASE_NOTES_1.3.0.md).
- **[Building Kennel](BUILDING.md)**: build instructions and contribution guidance.
- **[Releases](https://github.com/eranif/kennel/releases)**: all available downloads.

---

## License

Kennel is free and open source under the **BSD 3-Clause License**. See [`LICENSE`](LICENSE).

Created by **[Eran Ifrah](https://github.com/eranif)**, author of the
[CodeLite IDE](https://codelite.org). Built with [wxWidgets](https://www.wxwidgets.org) and
[wxTerminalEmulator](https://github.com/eranif/wxTerminalEmulator).
