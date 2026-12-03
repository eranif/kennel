#pragma once

#include "core/Account.h"
#include "core/Status.h"

#include <atomic>
#include <vector>
#include <wx/event.h>

// Checks the same-folder C++ header/source candidates without opening them.
class CppCounterpartFinder {
public:
  CppCounterpartFinder(Account account, wxString path);

  bool IsKnownCppFile() const;
  bool IsHeader() const;
  StatusOr<wxString> Find(const std::atomic<bool> &stop) const;

private:
  StatusOr<bool> Check(const wxString &path) const;
  wxString GetExtension() const;
  std::vector<wxString> GetCandidates() const;

  Account m_account;
  wxString m_path;
};

class CppCounterpartEvent : public wxCommandEvent {
public:
  explicit CppCounterpartEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : wxCommandEvent(type, id) {}
  CppCounterpartEvent(const CppCounterpartEvent &) = default;

  wxEvent *Clone() const override { return new CppCounterpartEvent(*this); }

  const Status &GetStatus() const { return m_status; }
  void SetStatus(const Status &status) { m_status = status; }
  const wxString &GetPath() const { return m_path; }
  void SetPath(const wxString &path) { m_path = path; }

private:
  Status m_status;
  wxString m_path;
};

wxDECLARE_EVENT(wxEVT_CPP_COUNTERPART_FOUND, CppCounterpartEvent);
