#include "core/FileOrigin.h"

#include "core/WslPath.h"

FileOrigin::FileOrigin(const wxString &path, const Account &remoteAccount)
    : m_path(path), m_remoteAccount(remoteAccount) {}

Account FileOrigin::GetAccount() const {
  if (m_remoteAccount.IsRemote()) {
    return m_remoteAccount;
  }
  wxString distro;
  wxString linuxPath;
  if (wsl::ParseSharePath(m_path, &distro, &linuxPath)) {
    return Account::WSL(distro);
  }
  return Account::LocalHost();
}

wxString FileOrigin::GetAccountPath() const {
  wxString distro;
  wxString linuxPath;
  if (!m_remoteAccount.IsRemote() &&
      wsl::ParseSharePath(m_path, &distro, &linuxPath)) {
    return linuxPath;
  }
  return m_path;
}
