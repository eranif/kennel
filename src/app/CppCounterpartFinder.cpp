#include "app/CppCounterpartFinder.hpp"

#include "core/SftpClient.h"
#include "core/WslPath.h"

#include <algorithm>
#include <utility>
#include <wx/filename.h>

wxDEFINE_EVENT(wxEVT_CPP_COUNTERPART_FOUND, CppCounterpartEvent);

CppCounterpartFinder::CppCounterpartFinder(Account account, wxString path)
    : m_account(std::move(account)), m_path(std::move(path)) {}

bool CppCounterpartFinder::IsKnownCppFile() const {
  return IsHeader() || GetExtension() == "c" || GetExtension() == "cc" ||
         GetExtension() == "cpp" || GetExtension() == "cxx";
}

bool CppCounterpartFinder::IsHeader() const {
  const wxString extension = GetExtension();
  return extension == "h" || extension == "hh" || extension == "hpp" ||
         extension == "hxx";
}

StatusOr<wxString>
CppCounterpartFinder::Find(const std::atomic<bool> &stop) const {
  for (const wxString &candidate : GetCandidates()) {
    if (stop.load()) {
      return Status::Error(StatusCode::kUnavailable,
                           "Counterpart check stopped");
    }
    const StatusOr<bool> exists = Check(candidate);
    if (!exists.ok()) {
      return exists.status();
    }
    if (exists.value()) {
      return candidate;
    }
  }
  return wxString{};
}

StatusOr<bool> CppCounterpartFinder::Check(const wxString &path) const {
  if (m_account.IsRemote()) {
    return SftpClient::Exists(m_account.GetName(), m_account.GetUser(), path);
  }
  const wxString local =
      m_account.IsWSL() ? wsl::ToWindowsPath(m_account.GetName(), path) : path;
  return wxFileName::FileExists(local);
}

wxString CppCounterpartFinder::GetExtension() const {
  const int slash = std::max(m_path.Find('/', true), m_path.Find('\\', true));
  const int dot = m_path.Find('.', true);
  return dot == wxNOT_FOUND || dot < slash ? wxString{}
                                           : m_path.Mid(dot + 1).Lower();
}

std::vector<wxString> CppCounterpartFinder::GetCandidates() const {
  const wxString base = m_path.BeforeLast('.');
  if (IsHeader()) {
    return {base + ".cpp", base + ".cc", base + ".cxx", base + ".c",
            base + ".CPP", base + ".CC", base + ".CXX", base + ".C"};
  }
  return {base + ".h", base + ".hh", base + ".hpp", base + ".hxx",
          base + ".H", base + ".HH", base + ".HPP", base + ".HXX"};
}
