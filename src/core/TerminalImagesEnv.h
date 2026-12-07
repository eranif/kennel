#pragma once

#include <wx/string.h>
#include <wx/utils.h>

#include <map>

// The environment variable that makes Claude Code draw images in the terminal,
// and the ways it gets to the program: the environment of the terminal's
// process, across into WSL, and an `export` in a shell (ssh, tmux).
//
// The value is "1", unless the environment of Kennel or the settings of the
// agent have one. What the profile of a remote host (or of a WSL distribution,
// for an agent in tmux) sets is replaced by the `export`: the line is typed
// into the login shell, which need not be POSIX (fish has no `${NAME-1}`).
class TerminalImagesEnv {
public:
  // Adds the variable to `env`. A value that is there already is kept.
  void AddTo(std::map<wxString, wxString> &env) const {
    env.insert({kName, GetValue()});
  }

  // Windows only: names the variable in WSLENV, without which it does not
  // cross into WSL. What WSLENV has already is kept.
  void AddToWslEnv(std::map<wxString, wxString> &env) const {
#ifdef __WXMSW__
    wxString list;
    if (const auto it = env.find("WSLENV"); it != env.end()) {
      list = it->second;
    } else {
      wxGetEnv("WSLENV", &list);
    }
    if (list.Contains(kName)) {
      return; // Inherited: Kennel was started from one of its terminals
    }
    if (!list.empty() && !list.EndsWith(":")) {
      list << ':';
    }
    env["WSLENV"] = list + kName + "/u";
#endif
  }

  // `export NAME=VALUE`, for a POSIX shell.
  wxString GetExportCommand() const {
    return wxString::Format("export %s=%s", kName, GetValue());
  }

private:
  // The value in the environment of this process, else "1".
  wxString GetValue() const {
    wxString value;
    return wxGetEnv(kName, &value) ? value : wxString("1");
  }

  static constexpr const char *kName = "CLAUDE_CODE_FORCE_TERMINAL_IMAGES";
};
