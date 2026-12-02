<div align="center">

# 🐾 Kennel

### An IDE for the new AI era

**Built around sessions. Runs everywhere your code lives.**

| Platform | Download |
|---|---|
| **macOS** (Apple Silicon) | **[kennel-macOS_26.5.2_arm64.zip](https://github.com/eranif/kennel/releases/download/2.0.0/kennel-macOS_26.5.2_arm64.zip)** |
| **Windows 11** | **[kennel-2.0.0-amd64-installer.exe](https://github.com/eranif/kennel/releases/download/2.0.0/kennel-2.0.0-amd64-installer.exe)** |
| **Linux** | [Build from source](BUILDING.md) |

![Version](https://img.shields.io/badge/version-3.0.0-blue)
![License](https://img.shields.io/badge/license-BSD--3--Clause-green)
![Platforms](https://img.shields.io/badge/platforms-macOS%20%7C%20Linux%20%7C%20Windows-informational)

</div>

---

## Why Kennel?

The way we write software has changed. AI agents now write a large part of the code, and our work
has moved from typing it to directing it: starting agents, following what they do, reviewing their
changes and fixing what they missed. Most often, several agents work at the same time, on different
tasks, in different repositories, and sometimes on different machines.

Classic IDEs were not built for this. They open one project, put an editor in the middle and a
terminal at the bottom. **Kennel puts the agent in the middle.**

In Kennel, your work is organized in **sessions**. A session is an AI agent (or a plain shell)
working in a folder, on this computer, in WSL or on a remote machine. Each session is a complete
workspace: the agent, its files, its source control, its code navigation and its searches. Run as
many sessions as you need, side by side, in one window.

---

## One Window, Many Workspaces, Many Machines

- **A workspace for every task.** Start a session for each task, each repository or each branch,
  and switch between them in a click or a keystroke. Each one keeps its own files, its own tools
  and its own state.
- **Local, WSL or remote: it is all the same.** Whether a session runs on your computer, in a WSL
  distribution or on a server over SSH, Kennel works with it in the same way: the agent, the
  files, source control, search and code intelligence. Remote files open and save as if they were
  local.
- **Everything follows the session.** When you switch sessions, the file explorer, the source
  control view and the searches switch with you, to the right folder on the right machine.
- **Files stay with their session.** A file opens inside the session it belongs to, next to the
  agent that works on it, and closes with it.
- **Pick up where you left off.** Close Kennel, restart your computer, and every session comes back
  with its files, and every agent continues its conversation. A session on a remote machine or in
  WSL can also keep running while Kennel is closed.
- **Put work aside without losing it.** Archive a session when you do not need it now, and restore
  it later, with its files.

---

## Features

### 🤖 Works with any AI agent

Kennel finds **Claude Code**, **OpenAI Codex**, **Kiro CLI** and **OpenCode** on your computer, in
WSL and on your remote machines the first time it starts. It is not limited to them: Kennel can be
set up for any command-line tool you use, in a few steps.

### 🚦 Know what every agent is doing

Kennel keeps track of the work of all your agents. You see at a glance which agents are working,
which ones have finished, and which ones are waiting for you, even when they are not on screen.

### 🧑‍⚖️ A second agent that reviews the first

**Review Buddy** starts a reviewer agent next to your session. It reviews the changes, the first
agent fixes what it found, and the two continue until the work is clean, without you passing
messages between them. You can follow the review and stop it at any time.

### ✏️ An advanced editor

Read, review and fix the code your agents write, in an editor made for it. Its features include,
among many others, syntax highlighting for the popular languages, multiple carets, bookmarks, word
and brace highlighting, indentation guides, indentation that is detected from each file, a converter
for line endings and indentation, and search and replace.

### 🧠 Code intelligence in every workspace

Kennel connects each session to a language server on the machine where the code lives, for features
such as **code completion**, semantic highlighting, **Find Definition**, **Find References**, a
**Document Outline** and a search of every symbol in the workspace. It works on your computer, in
WSL and on remote machines.

### 🔎 Find anything, in any workspace

- **Goto Anything** finds any command of the application.
- **Open Resource** finds any file or symbol of the workspace.
- **Find in Files** searches the workspace, on whatever machine it is, fast.
- A page switcher takes you back to what you used last.

### 🌿 Source control built in

Check the status of the workspace, view diffs, stage, commit, push and pull, look at the log and
the blame of a file, and more, for local, WSL and remote repositories.

### ⚡ A GPU-accelerated terminal

Every session runs in a full terminal emulator, drawn by the GPU for fast rendering, even when an
agent prints a lot or a full-screen program runs. It supports, among others, the mouse, the
clipboard, progress reporting and clickable file paths that open the file at the right line.

### 🗓️ Scheduled jobs

Run a command, or send a prompt to an agent, every few hours or at a set time of the day, whether or
not you are at your desk.

### 🖥️ Native on macOS, Windows and Linux

Kennel is a native desktop application with the look and feel of each system. It starts fast, stays
responsive, and is not a web page in a window.

### 🎨 Highly customizable

Choose from many color themes, set your fonts, arrange the window and the tabs the way you like,
and tune the editor to your style.

---

## Getting Started

1. **Install Kennel** from the download links at the top of this page, or
   [build it from source](BUILDING.md).
2. **Start it.** Kennel looks for the AI agents installed on your computer, and offers to look in
   WSL and on your remote machines as well. Each agent it finds gets a button in the toolbar.
3. **Start a session.** Press **`Ctrl`+`T`** (**`Cmd`+`T`** on macOS), choose an agent, give the
   session a name and pick its folder: on your computer, in WSL or on a remote machine.
4. **Work with your agent.** Talk to it in the terminal. Click a file path in its output, or use the
   file explorer, to open the file in the same session. Start more sessions whenever you need them.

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
| Find Definition | `F12` |
| Find References | `Shift`+`F12` |
| Document Outline | `Ctrl`+`Shift`+`O` |
| Switch pages, most recently used first | `Ctrl`+`Tab` (the `Ctrl` key, also on macOS) |
| Start Review Buddy | `Ctrl`+`Shift`+`U` |
| Archived sessions | `Ctrl`+`Shift`+`A` |
| Show or hide the side bar | `Ctrl`+`M` (the `Ctrl` key, also on macOS) |

Every other command, with its shortcut, is one search away in **Goto Anything**.

---

## Learn More

- **[Release notes](release-notes/RELEASE_NOTES_3_0.md)**: what is new in Kennel 3.0. Earlier
  releases: [2.0](release-notes/RELEASE_NOTES_2_0.md), [1.4](release-notes/RELEASE_NOTES_1_4.md),
  [1.3](release-notes/RELEASE_NOTES_1.3.0.md).
- **[Building Kennel](BUILDING.md)**: how to build Kennel from source, and how to contribute.
- **[Releases](https://github.com/eranif/kennel/releases)**: all the downloads.

---

## License

Kennel is free and open source, under the **BSD 3-Clause License**. See [`LICENSE`](LICENSE).

Made by **[Eran Ifrah](https://github.com/eranif)**, the author of the
[CodeLite IDE](https://codelite.org). Built with [wxWidgets](https://www.wxwidgets.org) and
[wxTerminalEmulator](https://github.com/eranif/wxTerminalEmulator).
