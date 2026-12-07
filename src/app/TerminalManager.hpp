#pragma once

#include "terminal_view.h"

#include <map>
#include <optional>
#include <wx/colour.h>
#include <wx/string.h>

class wxWindow;
struct UiPrefs;

// What a terminal is made from.
struct TerminalOptions {
  // The command that starts the shell (or the ssh client, or wsl.exe...).
  // "%WORKING_DIRECTORY%" in it is replaced with `workingDir`.
  wxString shellCommand;
  // The folder that the shell runs in, as the shell sees it (a Linux path for
  // WSL or a remote host). Empty: "~".
  wxString workingDir;
  // The folder that the process of this machine starts in. Unset: where Kennel
  // is. Not for a remote host: the local shell that logs in there starts
  // where it starts.
  std::optional<wxString> cwd;
  // Added to the environment of this process, for the process of the terminal.
  // Empty: the terminal gets the environment as it is.
  std::map<wxString, wxString> env;
  // The colour of the progress bar, and of its edges (the head and the tail of
  // the moving bar). Unset: those of the theme.
  std::optional<wxColour> progressEdgeColour;
  std::optional<wxColour> progressColour;

  // Sets the colours of the progress bar that the user chose, if any.
  void SetProgressColoursFrom(const UiPrefs &prefs);
  // Adds what makes Claude Code draw images in the terminal to `env` (see
  // TerminalImagesEnv).
  void ForceTerminalImages();
};

// Makes the terminals of the application. A terminal made here has the
// settings of the preferences and the colours of the active theme; what the
// owner does with it (the layout, the events it listens to, when it starts) is
// the owner's.
class TerminalManager {
public:
  static TerminalManager &Get();

  // A terminal in `parent`, made from `options`. The parent owns it. It is not
  // started: the owner calls EnsureStarted() on it when it is ready (the
  // layout, the events and the theme are in place).
  wxTerminalViewCtrl *CreateTerminal(wxWindow *parent,
                                     const TerminalOptions &options);

  // Gives the progress bar of `terminal` the colours of `options`; an unset
  // one goes back to the colour of the theme.
  void ApplyProgressColours(wxTerminalViewCtrl *terminal,
                            const TerminalOptions &options) const;

private:
  // The settings of the preferences, the theme and the colours of `options`.
  void ApplySettings(wxTerminalViewCtrl *terminal,
                     const TerminalOptions &options) const;
  void FocusOnClick(wxTerminalViewCtrl *terminal) const;
  // The environment of this process, with `overrides` on top of it; nothing
  // when there are none (the terminal then takes the environment as it is).
  std::optional<wxTerminalViewCtrl::EnvironmentList>
  BuildEnvironment(const std::map<wxString, wxString> &overrides) const;
};
