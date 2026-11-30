#include "core/FileOrigin.h"

#include "core/WslPath.h"

FileOrigin::FileOrigin(const wxString &path,
                       const RemoteHostDetails &remoteHost)
    : m_path(path), m_remoteHost(remoteHost) {}

Account FileOrigin::GetAccount() const {
  if (!m_remoteHost.host.empty()) {
    return Account::Remote(m_remoteHost.host, m_remoteHost.user);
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
  if (m_remoteHost.host.empty() &&
      wsl::ParseSharePath(m_path, &distro, &linuxPath)) {
    return linuxPath;
  }
  return m_path;
}
