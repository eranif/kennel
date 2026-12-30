# Building Kennel

This document covers building Kennel from source and the conventions to follow when
contributing. For what Kennel is and how to use it, see [`README.md`](README.md).

## macOS

### Prerequisites

1. Install **Homebrew** – <https://brew.sh/>
2. Run `brew install cmake git`
3. Download the latest Xcode from the App Store
4. In Xcode, open **Preferences → Downloads** and install the Command Line Tools (adds `clang`/`clang++` to `/usr/bin`)

### Build

```bash
mkdir -p $HOME/devl
cd $HOME/devl
git clone https://github.com/eranif/kennel.git
cd kennel
./build.sh
```

The first build also downloads and compiles a static OpenSSL (used by libssh) into
`.build-release/local_builds`; this takes a few minutes and is skipped on later builds.

### Run It

```bash
open $HOME/devl/kennel/.build-release/kennel.app
```

## Windows

### Prerequisites

1. Install **MSYS2** from <https://www.msys2.org/>
2. Open the MSYS2 **CLANG64** terminal. `./build.sh` installs the packages below for you
   (`pacman -S --needed`; it does not update the ones already installed: run `pacman -Syu`
   for that, and set `KENNEL_SKIP_PACMAN=1` to skip the step). To install them by hand:

```bash
pacman -Sy git                                  \
           mingw-w64-clang-x86_64-toolchain     \
           mingw-w64-clang-x86_64-python3       \
           mingw-w64-clang-x86_64-cmake         \
           mingw-w64-clang-x86_64-libffi        \
           mingw-w64-clang-x86_64-jq            \
           mingw-w64-clang-x86_64-libxml2       \
           mingw-w64-clang-x86_64-llvm-openmp   \
           mingw-w64-clang-x86_64-ntldd         \
           mingw-w64-clang-x86_64-zlib          \
           mingw-w64-clang-x86_64-openssl       \
           mingw-w64-clang-x86_64-glew          \
           unzip
```

### Build

```bash
mkdir -p $HOME/devl
cd $HOME/devl
git clone https://github.com/eranif/kennel.git
cd kennel
./build.sh
```

### Run It

```bash
$HOME/devl/kennel/.build-release/installer/bin/kennel.exe
```

### Installer and CI

`./build.sh package` also creates the installer (`.build-release/kennel-<version>-<arch>-installer.exe`)
with [Inno Setup](https://jrsoftware.org/). The GitHub Actions workflow
`.github/workflows/msys2.yml` does the same on two Windows runners, x64 (MSYS2 clang64) and ARM (MSYS2 clangarm64),
for every push to `main`, pull request and `v*` tag. It uploads the installer as a build
artifact and installs it silently as a smoke test. The first run builds wxWidgets (slow); later runs
restore it from the cache, which changes whenever `build.sh` changes.

## Project Structure

```
kennel/
├── src/
│   ├── app/                  # UI layer (wxWidgets)
│   └── core/                 # Core logic (GUI-free; wxBase types only)
├── assets/                   # SVG icons, terminal themes, app icon
├── media/                    # Screenshots and the promo video (see media/AGENTS.md)
├── CMakeLists.txt
└── LICENSE                   # BSD 3-Clause
```

## Architecture

Kennel is layered:

1. **UI layer** (`src/app/`) — wxWidgets. `MainFrame` hosts the window, menu, and
   toolbar; `MainView` owns the pages (one tab each), the side bar
   (`SideView`: the file explorer, git and activity tabs), the Output View at the bottom
   (`OutputView`: the git terminals and the find results tabs) and the terminal area;
   `SessionPage` is a `wxPanel` that embeds a `wxTerminalViewCtrl` and launches the
   agent's child process.
2. **Core layer** (`src/core/`) — GUI-free business logic: paths, config, the agent
   registry, the workspace/session registry, JSON persistence, the output detector, and
   logging. It uses only wxBase types (`wxString`, `wxFileName`) so it stays portable and
   testable.
3. **Terminal emulation** — the `wxTerminalEmulator` library (fetched automatically at
   build time via CMake FetchContent) provides PTY spawning, ANSI rendering, and
   scrollback.

### Design Principles

- **No C++ exceptions.** Errors flow through `Status` / `StatusOr<T>` (absl-style).
- **GUI-free core.** `kennel_core` avoids GUI dependencies so session/agent logic can be
  reasoned about and tested independently of the UI.
- **Config-driven agents.** Agents are JSON definitions, not hardcoded — adding one needs
  no code change.
- **Fail-safe persistence.** Corrupt `config.json` / `workspace.json` self-recover: the
  bad file is backed up (`*.bak-<timestamp>`) and safe defaults are used, so the app
  always launches.

## Code Conventions

### Naming & Style

- **Methods:** PascalCase (`LogsDir()`, `Load()`, `OnSessionExited()`).
- **Formatting:** all sources MUST be `clang-format`-clean before committing, except the
  generated wxCrafter files (`src/app/UI.cpp`, `UI.hpp`, `UI_app_bitmaps.cpp`) and the
  vendored `src/core/json.hpp`: those must stay as their tool wrote them. The root
  `.clang-format` uses `IndentWidth: 2`. `.clang-format-ignore` lists the files to skip
  (clang-format 18 or newer reads it); the `! -name` filters below do the same with an
  older clang-format:

```bash
find src -type f \( -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) \
  ! -name 'json.hpp' ! -name 'UI.cpp' ! -name 'UI.hpp' ! -name 'UI_app_bitmaps.cpp' \
  | xargs clang-format -i
```

### Data Types

- **Strings:** prefer `wxString` in interfaces and storage; convert at the JSON/std
  boundary with `s.ToStdString(wxConvUTF8)` and `wxString::FromUTF8(s)`.
- **Paths:** prefer `wxFileName`.
- **JSON:** `nlohmann/json`, vendored as a single header at `src/core/json.hpp`. Keep the
  include confined to `.cpp` files — do **not** put it in public headers.

### Error Handling

```cpp
#include "core/Status.h"

// Operations returning nothing:
if (Status st = DoSomething(); !st.ok()) {
  KLOG_ERROR() << "Failed: " << st.message();
  return st;
}

// Operations returning a value:
StatusOr<int> count = CountItems();
if (!count.ok()) {
  return count.status();
}
int n = count.value();
```

### Logging

Use the streaming logger, **not** `wxLog*`:

```cpp
#include "core/Logger.h"

KLOG_DEBUG() << "Session created: " << name;
KLOG_INFO()  << "Launched agent " << agentName;
KLOG_WARN()  << "Config not found, using defaults";
KLOG_ERROR() << "Failed to write workspace: " << st.message();
```

Output goes to `~/.kennel/logs/kennel.log`; the newline is appended automatically.

## Contributing

1. **Build and verify** with CMake before pushing.
2. **Format** your changes with `clang-format` (command above).
3. **No C++ exceptions** — use `Status` / `StatusOr<T>`.
4. Keep `kennel_core` GUI-free; session/UI logic belongs in the app layer.

[1]: https://brew.sh/
[2]: https://wxwidgets.org/downloads/
[3]: https://www.wxwidgets.org/downloads
