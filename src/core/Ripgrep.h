#pragma once

#include "core/Account.h"
#include "core/RemoteInstaller.h"
#include "core/Status.h"
#include "core/ToolDescription.h"

#include <wx/string.h>

class wxWindow;

// ripgrep, the engine of Find in Files.
//
// Kennel installs the pinned release into ~/.kennel/bin of the machine of the
// search: this machine (Windows, macOS or Linux), a WSL distribution, or a
// remote host that runs Linux or macOS (see RemoteInstaller). We never use an
// rg that is somewhere else on the machine, so that the version is always the
// one the results were tested with, on every system.
namespace ripgrep {

// The release Kennel was built for.
const ToolDescription &Tool();

// The folder that Kennel installs tools into, on any machine, in the notation
// of a shell: "$HOME/.kennel/bin" (RemoteInstaller takes it for this machine on
// Windows too).
wxString InstallDir();

// Where the rg of `account` is, or empty if it is not installed there (or the
// home folder is not known). A Linux path in shell notation for a remote
// host, the Linux path for WSL, a native path for this machine.
wxString FindExecutablePath(const Account &account);

// Where `installer` is in the steps that make ripgrep ready on a machine.
enum class Readiness {
  kReady,      // ripgrep is on the machine
  kInstalling, // The user agreed: wait for the next wxEVT_INSTALL_DONE
  kDeclined,   // The user does not want it installed
  kFailed,     // The check or the install did not work
};

// What CheckInstalledOrPrompt() found, and the text for the user to read (the
// status line): the error for kFailed, empty for kDeclined.
struct CheckOutcome {
  Readiness readiness{Readiness::kFailed};
  wxString message;
};

// Starts the check for ripgrep on `account` with `installer`. Nothing is put
// on the machine: the answer comes as wxEVT_INSTALL_DONE, for
// CheckInstalledOrPrompt(). An error (and no event) when `installer` is busy.
Status StartCheck(RemoteInstaller &installer, const Account &account);

// Asks whether Kennel may download ripgrep and put it on `account` (a question
// box, `parent` owns it).
bool AskToInstall(const Account &account, wxWindow *parent);

// Asks, and when the answer is yes starts the install with `installer`.
CheckOutcome StartInstallIfAgreed(RemoteInstaller &installer,
                                  const Account &account, wxWindow *parent);

// The one place that decides what happens with ripgrep. Call it from the
// handler of wxEVT_INSTALL_DONE of an `installer` that was started with
// StartCheck() (a cancelled event is for the caller to ignore):
//  - the check found ripgrep: kReady;
//  - it is not there: the user is asked (`parent` owns the question), and the
//    install starts when the answer is yes (kInstalling: the next
//    wxEVT_INSTALL_DONE comes here again, and ends in kReady), or kDeclined;
//  - an error: kFailed.
CheckOutcome CheckInstalledOrPrompt(RemoteInstaller &installer,
                                    const Account &account,
                                    const InstallEvent &event,
                                    wxWindow *parent);

} // namespace ripgrep
