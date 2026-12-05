#include "core/WorkspaceStore.h"

#include <wx/datetime.h>
#include <wx/filefn.h>

#include "core/JsonUtil.h"
#include "core/Logger.h"

namespace {

using jsonutil::GetInt;
using jsonutil::GetStr;
using jsonutil::ReadFileUtf8;
using jsonutil::ToUtf8;
using jsonutil::WriteFileUtf8;
using nlohmann::json;

json SessionToJson(const Session &s) {
  json entry = {
      {"name", ToUtf8(s.name)},
      {"agentName", ToUtf8(s.agentName)},
      {"workingDir", ToUtf8(s.workingDir)},
      {"groupName", ToUtf8(s.groupName)},
  };
  if (!s.sideDir.empty()) {
    entry["sideDir"] = ToUtf8(s.sideDir);
  }
  if (s.plainTerminal) {
    entry["plainTerminal"] = true;
    entry["loginShell"] = ToUtf8(s.loginShell);
  }
  if (!s.remoteHost.empty()) {
    entry["remoteHost"] = ToUtf8(s.remoteHost);
    if (!s.remoteUser.empty()) {
      entry["remoteUser"] = ToUtf8(s.remoteUser);
    }
  }
  if (!s.tmuxName.empty()) {
    entry["tmuxName"] = ToUtf8(s.tmuxName);
  }
  if (s.terminalPane) {
    entry["terminalPane"] = true;
    entry["terminalPaneShown"] = s.terminalPaneShown;
  }
  return entry;
}

json SessionRefToJson(const SessionRef &r) {
  json entry = {
      {"groupName", ToUtf8(r.groupName)},
      {"name", ToUtf8(r.name)},
  };
  if (!r.agentName.empty()) { // A file has none
    entry["agentName"] = ToUtf8(r.agentName);
  }
  return entry;
}

json FileToJson(const SessionFile &f) {
  json entry = {{"path", ToUtf8(f.path)}};
  if (!f.remoteHost.empty()) {
    entry["remoteHost"] = ToUtf8(f.remoteHost);
    entry["remoteUser"] = ToUtf8(f.remoteUser);
  }
  if (!f.owner.name.empty()) {
    entry["owner"] = SessionRefToJson(f.owner);
  }
  return entry;
}

json FilesToJson(const std::vector<SessionFile> &files) {
  json array = json::array();
  for (const SessionFile &f : files) {
    array.push_back(FileToJson(f));
  }
  return array;
}

json ToJson(const Workspace &ws) {
  json sessions = json::array();
  for (const Session &s : ws.sessions) {
    if (!s.IsPersistent())
      // do not persist one-shot job runs
      continue;
    sessions.push_back(SessionToJson(s));
  }
  json archived = json::array();
  for (const ArchivedSession &a : ws.archived) {
    json entry = SessionToJson(a.session);
    entry["archivedAt"] = ToUtf8(a.archivedAt);
    if (!a.files.empty()) {
      entry["files"] = FilesToJson(a.files);
    }
    archived.push_back(std::move(entry));
  }
  json recent = json::array();
  for (const SessionRef &r : ws.recentSessions) {
    recent.push_back(SessionRefToJson(r));
  }
  json tabOrder = json::array();
  for (const SessionRef &r : ws.tabOrder) {
    tabOrder.push_back(SessionRefToJson(r));
  }
  return json{
      {"version", ws.version},
      {"workspace",
       {{"sessions", sessions},
        {"files", FilesToJson(ws.files)},
        {"recent", recent},
        {"tabOrder", tabOrder},
        {"archived", archived}}},
  };
}

Session ParseSession(const json &j) {
  Session s;
  s.name = GetStr(j, "name");
  s.agentName = GetStr(j, "agentName");
  s.workingDir = GetStr(j, "workingDir");
  s.groupName = GetStr(j, "groupName", _("Default"));
  if (auto it = j.find("plainTerminal"); it != j.end() && it->is_boolean()) {
    s.plainTerminal = it->get<bool>();
  }
  s.loginShell = GetStr(j, "loginShell");
  s.sideDir = GetStr(j, "sideDir");
  s.tmuxName = GetStr(j, "tmuxName");     // An older file has none: no tmux
  s.remoteHost = GetStr(j, "remoteHost"); // Only a terminal on a remote host
  s.remoteUser = GetStr(j, "remoteUser");
  if (auto it = j.find("terminalPane"); it != j.end() && it->is_boolean()) {
    s.terminalPane = it->get<bool>();
  }
  if (auto it = j.find("terminalPaneShown");
      it != j.end() && it->is_boolean()) {
    s.terminalPaneShown = it->get<bool>();
  }
  return s;
}

SessionRef ParseSessionRef(const json &j) {
  SessionRef r;
  r.groupName = GetStr(j, "groupName", _("Default"));
  r.name = GetStr(j, "name");
  r.agentName = GetStr(j, "agentName");
  return r;
}

SessionFile ParseSessionFile(const json &j) {
  SessionFile f;
  f.path = GetStr(j, "path");
  f.remoteHost = GetStr(j, "remoteHost");
  f.remoteUser = GetStr(j, "remoteUser");
  if (auto it = j.find("owner"); it != j.end() && it->is_object()) {
    f.owner = ParseSessionRef(*it);
  }
  return f;
}

std::vector<SessionFile> ParseSessionFiles(const json &array) {
  std::vector<SessionFile> files;
  if (!array.is_array()) {
    return files;
  }
  for (const auto &f : array) {
    SessionFile file = f.is_object() ? ParseSessionFile(f) : SessionFile{};
    if (!file.path.empty()) {
      files.push_back(std::move(file));
    }
  }
  return files;
}

Workspace ParseWorkspace(const json &root) {
  Workspace ws;
  ws.version = GetInt(root, "version", 1);
  if (auto wsIt = root.find("workspace");
      wsIt != root.end() && wsIt->is_object()) {
    if (auto sIt = wsIt->find("sessions");
        sIt != wsIt->end() && sIt->is_array()) {
      for (const auto &s : *sIt) {
        if (s.is_object()) {
          ws.sessions.push_back(ParseSession(s));
        }
      }
    }
    if (auto aIt = wsIt->find("archived");
        aIt != wsIt->end() && aIt->is_array()) {
      for (const auto &a : *aIt) {
        if (a.is_object()) {
          ws.archived.push_back(ArchivedSession{
              ParseSession(a), GetStr(a, "archivedAt"),
              ParseSessionFiles(a.value("files", json::array()))});
        }
      }
    }
    ws.files = ParseSessionFiles(wsIt->value("files", json::array()));
    if (auto rIt = wsIt->find("recent");
        rIt != wsIt->end() && rIt->is_array()) {
      for (const auto &r : *rIt) {
        if (r.is_object()) {
          ws.recentSessions.push_back(ParseSessionRef(r));
        }
      }
    }
    if (auto tIt = wsIt->find("tabOrder");
        tIt != wsIt->end() && tIt->is_array()) {
      for (const auto &r : *tIt) {
        if (r.is_object()) {
          ws.tabOrder.push_back(ParseSessionRef(r));
        }
      }
    }
  }
  ws.CompleteRefs();
  return ws;
}

bool BackupCorruptFile(const wxString &path) {
  wxDateTime now = wxDateTime::UNow();
  const wxString backup = path + ".bak-" + now.Format("%Y%m%d-%H%M%S");
  KLOG_WARN() << "workspace.json is corrupt; backing up to " << backup;
  return wxRenameFile(path, backup, /*overwrite=*/false);
}

} // namespace

WorkspaceStore::WorkspaceStore(AppPaths paths) : m_paths(std::move(paths)) {}

StatusOr<Workspace> WorkspaceStore::Load() {
  const wxString path = m_paths.WorkspaceFile().GetFullPath();

  if (!wxFileExists(path)) {
    return Workspace{};
  }

  std::string raw;
  if (!ReadFileUtf8(path, &raw)) {
    return Status::Error(
        wxString::Format("Could not read workspace file: %s", path));
  }

  json root = json::parse(raw, /*cb=*/nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object()) {
    if (!BackupCorruptFile(path)) {
      return Status::Error(wxString::Format(
          "workspace.json is corrupt and could not be backed up: %s", path));
    }
    return Workspace{};
  }

  return ParseWorkspace(root);
}

Status WorkspaceStore::Save(const Workspace &ws) {
  const wxString path = m_paths.WorkspaceFile().GetFullPath();
  const std::string text = ToJson(ws).dump(2);
  if (!WriteFileUtf8(path, text)) {
    return Status::Error(
        wxString::Format("Could not write workspace file: %s", path));
  }
  return Status::Ok();
}
