#include "core/FileEvent.hpp"
#include "core/WslPath.h"

#include <unordered_set>

namespace {
// The extensions of the files that the built-in editor cannot show.
const std::unordered_set<wxString> kDefaultAppExtensions = {
    // Images
    "bmp", "png", "gif", "jpg", "jpeg", "ico", "icns", "webp", "tif", "tiff",
    // Movies
    "mp4", "m4v", "mov", "avi", "mkv", "webm", "wmv", "flv", "mpg", "mpeg",
    // Documents and archives
    "pdf", "zip", "tar", "gz", "tgz", "bz2", "tbz2", "xz", "txz", "zst", "7z",
    "rar",
    // Fonts
    "ttf", "otf", "ttc", "woff", "woff2", "eot", "fon", "fnt",
    // Databases
    "db", "sqlite", "sqlite3"};
} // namespace

wxString FileEvent::GetLocalPath() const {
  return m_account.IsWSL() ? wsl::ToWindowsPath(m_account.GetName(), m_path)
                           : m_path;
}

bool FileEvent::NeedsDefaultApp() const {
  if (IsRemote() || m_openInEditor || m_line > 0) {
    return false;
  }
  const wxString name = m_path.AfterLast('/').AfterLast('\\');
  return name.Contains(".") &&
         kDefaultAppExtensions.count(name.AfterLast('.').Lower()) != 0;
}

wxDEFINE_EVENT(wxEVT_FILE_SAVE_STARTED, FileEvent);
wxDEFINE_EVENT(wxEVT_FILE_SAVE_DONE, FileEvent);
wxDEFINE_EVENT(wxEVT_FILE_SAVED, FileEvent);
wxDEFINE_EVENT(wxEVT_FILE_REVEAL_REQUESTED, FileEvent);
wxDEFINE_EVENT(wxEVT_CLOSE_ALL_FILES_STARTED, wxCommandEvent);
wxDEFINE_EVENT(wxEVT_CLOSE_ALL_FILES_ENDED, wxCommandEvent);
wxDEFINE_EVENT(wxEVT_FILE_MODIFIED_CHANGED, FileEvent);
wxDEFINE_EVENT(wxEVT_FILE_PATH_CHANGED, FileEvent);
