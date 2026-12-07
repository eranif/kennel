#pragma once

#include <wx/arrstr.h>
#include <wx/filename.h>
#include <wx/string.h>

#include <map>
#include <vector>

#include "core/Job.h"

wxString GetDefaultFontFamily();
// The face name of the font shipped with Kennel, once it is loaded. It then is
// the default font family. Empty (the default) means: use the system font.
void SetBundledFontFace(const wxString &face);
int GetDefaultFontSize();

template <typename Container>
inline wxString JoinStrings(const Container &c, const wxString &glue = " ") {
  if (c.empty()) {
    return wxEmptyString;
  }
  wxString result;
  for (const auto &e : c) {
    result << e << glue;
  }
  result.RemoveLast(glue.length());
  return result;
}

struct GlobalSettings {};

// ---------------------------------------------------------------------------
// Agent definition (config.json -> "agents[]").
// ---------------------------------------------------------------------------
struct AgentDef {
  wxString name;
  wxString executable;
  std::vector<wxString> baseArgs;
  wxString resumeArg;
  // Flag that puts this agent into non-interactive/one-shot mode (e.g.
  // "-p" for claude, "exec" for codex). Used only when a "Prompt" job runs
  // this agent; empty means the agent cannot be used for prompt jobs.
  wxString nonInteractiveArg;
  wxString iconPath;
  std::vector<wxString> extraArgs;
  std::map<wxString, wxString> env;
  wxString remoteHost;
  wxString remoteUser;
  wxString loginShell;
  inline bool IsRemote() const { return !remoteHost.empty(); }
  inline bool IsWSL() const { return loginShell.Contains(R"(wsl.exe)"); }
  inline bool IsBash() const { return loginShell.Contains("bash"); }
  bool IsCodex() const;
  // A copy of this agent with the variable of TerminalImagesEnv in `env`, for
  // the `export` lines of its command line.
  AgentDef GetWithTerminalImages() const;
  // The launch arguments that a new agent of this tool starts with (the user
  // may change them). Empty for a tool that has none.
  std::vector<wxString> GetDefaultLaunchArgs() const;
  // How long to wait before Enter, after a prompt was typed into this agent:
  // text and Enter that arrive together are a paste, where Enter is a new line.
  int GetPromptEnterDelayMs() const;
};

// ---------------------------------------------------------------------------
// Whole config.json document.
// ---------------------------------------------------------------------------
struct AppConfig {
  int version = 1;
  GlobalSettings global;
  std::vector<AgentDef> agents;
  std::vector<JobDef> jobs;

  wxArrayString GetAgentNames() const;

  void Merge(const AppConfig &other);
};

AppConfig DefaultConfig();
