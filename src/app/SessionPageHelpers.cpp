#include "app/SessionPageHelpers.h"

#include "core/WslPath.h"

#include <cstring>
#include <wx/arrstr.h>
#include <wx/file.h>
#include <wx/filefn.h>
#include <wx/utils.h>

namespace session_page {
namespace detail {

// Whether `path` is absolute on the machine Kennel runs on: "C:\x", "C:/x" or
// "\\server\share" on Windows, "/x" elsewhere. A "/x" path on Windows belongs
// to another machine (a Linux host reached with ssh, say).
bool IsAbsoluteLocalPath(const wxString &path) {
#ifdef __WXMSW__
  if (path.length() >= 3 && wxIsalpha(path[0]) && path[1] == ':' &&
      (path[2] == '\\' || path[2] == '/')) {
    return true;
  }
  return path.StartsWith("\\\\") || path.StartsWith("//");
#else
  return path.StartsWith("/");
#endif
}

// A path of an msys2 / Git Bash shell ("/c/Users/x") as a Windows path
// ("C:/Users/x"). Other paths are returned as they are. It assumes an msys
// shell: a Linux path of an ssh shell with a one-letter top folder ("/d/x") is
// mapped to the wrong drive.
wxString MsysToWindowsPath(const wxString &path) {
#ifdef __WXMSW__
  if (path.length() >= 2 && path[0] == '/' && wxIsalpha(path[1]) &&
      (path.length() == 2 || path[2] == '/')) {
    return wxString(static_cast<wxChar>(wxToupper(path[1]))) + ":" +
           (path.length() == 2 ? wxString("/") : path.Mid(2));
  }
#endif
  return path;
}

// Resolve dot components without looking up anything on disk.
std::vector<wxString> NormalizePathParts(const wxString &path,
                                         size_t rootParts) {
  std::vector<wxString> parts;
  for (const wxString &part : wxSplit(path, '/')) {
    if (part.empty() || part == ".") {
      continue;
    }
    if (part == ".." && parts.size() > rootParts) {
      parts.pop_back();
    } else if (part != "..") {
      parts.push_back(part);
    }
  }
  return parts;
}

wxString JoinLocalPath(const wxString &base, const wxString &relative) {
  wxString all = base + "/" + relative;
#ifdef __WXMSW__
  all.Replace("\\", "/");
  const bool unc = all.StartsWith("//");
  const size_t rootParts = unc ? 2 : 1; // "server/share" or "C:"
  const wxString prefix = unc ? "\\\\" : "";
  return prefix + wxJoin(NormalizePathParts(all, rootParts), '\\', '\0');
#else
  return "/" + wxJoin(NormalizePathParts(all, 0), '/', '\0');
#endif
}

// A file or a folder of this machine, which a click on a path can open.
bool LocalPathExists(const wxString &path) {
  return ::wxFileExists(path) || ::wxDirExists(path);
}

wxString ExpandHome(const wxString &path) {
  if (path == "~" || path.StartsWith("~/")) {
    return wxGetHomeDir() + path.Mid(1);
  }
  return path;
}

bool IsRootedPath(const wxString &path) {
  return path.StartsWith("/") || path.StartsWith("\\");
}

wxString ResolveWslPath(const AgentDef &agent, const wxString &text,
                        std::vector<wxString> &baseDirs) {
  const wxString distro = wsl::DistroOf(agent.loginShell);
  if (baseDirs.empty()) {
    baseDirs.push_back(wxEmptyString);
  }
  for (const wxString &base : baseDirs) {
    const wxString linuxPath = wsl::ResolveLinuxPath(distro, text, base);
    if (linuxPath.empty()) {
      continue;
    }
    const wxString winPath = wsl::ToWindowsPath(distro, linuxPath);
    if (LocalPathExists(winPath)) {
      return winPath;
    }
  }
  return {};
}

wxString FindRelativeLocalPath(const wxString &text,
                               const std::vector<wxString> &baseDirs,
                               bool *foreignShell) {
  for (const wxString &dir : baseDirs) {
    const wxString base = ExpandHome(MsysToWindowsPath(dir));
    if (!IsAbsoluteLocalPath(base)) {
      // A rooted path in a foreign shell cannot anchor a local lookup.
      *foreignShell |= IsRootedPath(base);
      continue;
    }
    const wxString path = JoinLocalPath(base, text);
    if (LocalPathExists(path)) {
      return path;
    }
  }
  return {};
}

} // namespace detail

// Text we can show in the built-in editor: not huge and no NUL bytes in the
// first chunk (the same heuristic git uses to spot binary files).
bool LooksLikeTextFile(const wxString &path) {
  constexpr wxFileOffset kMaxEditableSize = 16 * 1024 * 1024;
  wxFile file(path);
  if (!file.IsOpened() || file.Length() > kMaxEditableSize) {
    return false;
  }
  char head[8192];
  const ssize_t n = file.Read(head, sizeof(head));
  if (n < 0) {
    return false;
  }
  return std::memchr(head, 0, static_cast<size_t>(n)) == nullptr;
}

// Resolve a clicked path on the local machine or through the WSL file share.
wxString ResolveLocalFile(const std::optional<AgentDef> &agent, wxString text,
                          std::vector<wxString> baseDirs, bool *foreignShell) {
  if (agent && agent->IsWSL()) {
    return detail::ResolveWslPath(*agent, text, baseDirs);
  }
  text = detail::MsysToWindowsPath(detail::ExpandHome(text));
  if (detail::IsAbsoluteLocalPath(text)) {
    return detail::LocalPathExists(text) ? text : wxString{};
  }
  if (detail::IsRootedPath(text)) {
    *foreignShell = true;
    return {};
  }
  if (baseDirs.empty()) {
    baseDirs.push_back(wxGetHomeDir());
  }
  return detail::FindRelativeLocalPath(text, baseDirs, foreignShell);
}

// The text of a terminal's header: "head | title | dir". The title is on one
// line; parts that are empty are left out.
wxString JoinHeader(wxString head, wxString title, const wxString &dir) {
  title.Replace("\n", " ");
  title.Trim().Trim(false);
  if (!title.empty()) {
    head << " | " << title;
  }
  if (!dir.empty()) {
    head << " | " << dir;
  }
  return head;
}

} // namespace session_page
