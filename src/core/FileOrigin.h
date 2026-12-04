#pragma once

#include "core/Account.h"
#include "core/FileEvent.hpp"

#include <wx/string.h>

// Whose a file is, from the path it is opened with and the host it is read
// from: this machine, a WSL distribution (a path on its share, "\\wsl$\distro\
// ...", is a Linux path of that distribution) or a remote host. It is known
// before the page of the file exists, which is how the page is made in the
// session that owns the file. GUI-free.
class FileOrigin {
public:
  // `remoteAccount` is the remote account that the file is read from, or
  // Account::LocalHost() for a file of this machine or of a WSL share.
  FileOrigin(const wxString &path, const Account &remoteAccount);

  // Whose file it is: this machine, a WSL distribution or a remote host.
  Account GetAccount() const;
  // The path in the notation of GetAccount() (a Linux path for WSL).
  wxString GetAccountPath() const;

private:
  wxString m_path;
  Account m_remoteAccount;
};
