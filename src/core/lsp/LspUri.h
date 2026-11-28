#pragma once

#include <string>
#include <wx/string.h>

// The `file://` URI of a file, as the Language Server Protocol writes it.
// GUI-free.
class LspUri {
public:
  // `path` is a path on the machine of the server: a Linux path ("/home/me/x")
  // or a Windows one ("C:\x" or "C:/x").
  explicit LspUri(const wxString &path) : m_path(path) {}

  // "file:///home/me/x", "file:///C:/x". Everything but the letters, the
  // digits, `-._~` and `/` is written as %XX (UTF-8 bytes).
  wxString GetUri() const;

private:
  wxString m_path;
};

// The path of a `file://` URI, as a server writes it in an answer: the opposite
// of LspUri::GetUri(). GUI-free.
class LspUriPath {
public:
  explicit LspUriPath(const wxString &uri) : m_uri(uri) {}

  // The path on the machine of the server: a Linux path ("/home/me/x") or a
  // Windows one with `/` ("C:/x", the drive letter in upper case). Empty when
  // the text is not a `file://` URI, or the file is on another host
  // (`localhost` and no host are this machine).
  wxString GetPath() const;

private:
  // `text` with each %XX written as the byte that it stands for.
  std::string DecodePercent(const std::string &text) const;
  // "/c:/x" as "C:/x"; any other path as it is.
  std::string FixDrive(const std::string &path) const;

  wxString m_uri;
};
