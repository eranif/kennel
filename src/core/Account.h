#pragma once

#include <wx/intl.h>
#include <wx/string.h>
#include <optional>

// Where the files (and the programs) of a session live.
enum class HostType {
  kLocalHost, // This machine
  kRemote,    // Another machine, reached with ssh
  kWSL,       // A WSL distribution of this machine
};

// A place that has files: this machine, a remote host or a WSL distribution.
// The file views (FileTreeCtrl) are built from one, and the events about files
// (FileEvent) say which one the file is on.
class Account {
public:
  static Account LocalHost(const wxString &rootDir = wxEmptyString) {
    Account account;
    account.SetRootDir(rootDir);
    return account;
  }
  static Account WSL(const wxString &distro,
                     const wxString &rootDir = wxEmptyString) {
    Account account;
    account.SetType(HostType::kWSL);
    account.SetName(distro);
    account.SetRootDir(rootDir);
    return account;
  }
  static Account Remote(const wxString &host,
                        const wxString &user = wxEmptyString,
                        const wxString &rootDir = wxEmptyString) {
    Account account;
    account.SetType(HostType::kRemote);
    account.SetName(host);
    account.SetUser(user);
    account.SetRootDir(rootDir);
    return account;
  }

  HostType GetType() const { return m_type; }
  void SetType(HostType type) { m_type = type; }
  // Empty for localhost. The host name (or its ~/.ssh/config alias) for a
  // remote account, the name of the distribution (e.g. "Ubuntu-24.04") for WSL.
  const wxString &GetName() const { return m_name; }
  void SetName(const wxString &name) { m_name = name; }
  // A remote account: the ssh user. Empty means the ssh default.
  const wxString &GetUser() const { return m_user; }
  void SetUser(const wxString &user) { m_user = user; }
  // The folder a view of the account starts in. Empty means the default of the
  // kind of account: the home folder of this machine, the root of a WSL
  // distribution, the home folder of the remote user.
  const wxString
  GetRootDir(std::optional<wxString> defaultValue = std::nullopt) const {
    if (m_rootDir.empty() && defaultValue.has_value())
      return *defaultValue;
    return m_rootDir;
  }
  void SetRootDir(const wxString &rootDir) {
    m_rootDir = rootDir;
    m_rootDir.Replace("\\", "/");
  }

  bool IsLocalHost() const { return m_type == HostType::kLocalHost; }
  bool IsRemote() const { return m_type == HostType::kRemote; }
  bool IsWSL() const { return m_type == HostType::kWSL; }

  // The text that names the account to the user: "Local File System",
  // "WSL: Ubuntu-24.04", "user@host".
  wxString GetDisplayName() const {
    switch (m_type) {
    case HostType::kWSL:
      return wxString::Format(_("WSL: %s"), m_name);
    case HostType::kRemote:
      return m_user.empty() ? m_name : m_user + "@" + m_name;
    case HostType::kLocalHost:
      break;
    }
    return _("Local File System");
  }

  // Tells two accounts apart (the start folder does not count): "",
  // "wsl:<name>" or "ssh:<user>@<host>". Fit to be the key of a map.
  wxString GetId() const {
    switch (m_type) {
    case HostType::kWSL:
      return "wsl:" + m_name;
    case HostType::kRemote:
      return "ssh:" + m_user + "@" + m_name;
    case HostType::kLocalHost:
      break;
    }
    return wxEmptyString;
  }

  // Tells one file apart, on any account: `path` on this machine, and
  // "<GetId()>:<path>" on the others ("ssh:me@host:/src/a.cpp"). Fit to be the
  // key of a map.
  wxString GetFileKey(const wxString &path) const {
    return IsLocalHost() ? path : GetId() + ":" + path;
  }

  // Whether `path` (in the notation of the account) is the start folder or is
  // inside it. False when the account has no start folder.
  bool IsInRootDir(const wxString &path) const {
    wxString root = m_rootDir;
    wxString inside = path;
    root.Replace("\\", "/");
    inside.Replace("\\", "/");
    while (root.size() > 1 && root.EndsWith("/")) {
      root.RemoveLast();
    }
    if (root.empty()) {
      return false;
    }
#ifdef __WXMSW__
    if (IsLocalHost()) {
      // The file names of this machine do not care about the case.
      root.MakeLower();
      inside.MakeLower();
    }
#endif
    if (root == "/") {
      return inside.StartsWith("/");
    }
    return inside == root || inside.StartsWith(root + "/");
  }

  // `path` as the start folder sees it: from the folder, with `/`, when the
  // path is inside it (see IsInRootDir()); otherwise `path` as it is. The start
  // folder itself is not "inside": it comes back as it is.
  wxString GetPathInRootDir(const wxString &path) const {
    wxString root = m_rootDir;
    wxString inside = path;
    root.Replace("\\", "/");
    inside.Replace("\\", "/");
    while (root.size() > 1 && root.EndsWith("/")) {
      root.RemoveLast();
    }
    if (!IsInRootDir(path) || inside.length() <= root.length()) {
      return path;
    }
    return inside.Mid(root == "/" ? 1 : root.length() + 1);
  }

  bool operator==(const Account &other) const {
    return GetId() == other.GetId() && m_rootDir == other.m_rootDir;
  }

private:
  HostType m_type{HostType::kLocalHost};
  wxString m_name;
  wxString m_user;
  wxString m_rootDir;
};
