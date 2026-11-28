#include "core/lsp/LspUri.h"

#include <algorithm>
#include <cctype>
#include <string>

std::string LspUriPath::DecodePercent(const std::string &text) const {
  std::string decoded;
  for (size_t i = 0; i < text.size(); ++i) {
    const bool escaped =
        text[i] == '%' && i + 2 < text.size() &&
        std::isxdigit(static_cast<unsigned char>(text[i + 1])) &&
        std::isxdigit(static_cast<unsigned char>(text[i + 2]));
    if (escaped) {
      decoded +=
          static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      decoded += text[i];
    }
  }
  return decoded;
}

std::string LspUriPath::FixDrive(const std::string &path) const {
  // "/c:/x" is the drive C of Windows: the letter is upper case, as the files
  // of Kennel have it.
  const bool drive = path.size() >= 3 && path[0] == '/' &&
                     std::isalpha(static_cast<unsigned char>(path[1])) &&
                     path[2] == ':';
  if (!drive) {
    return path;
  }
  std::string fixed = path.substr(1);
  fixed[0] =
      static_cast<char>(std::toupper(static_cast<unsigned char>(fixed[0])));
  return fixed;
}

wxString LspUriPath::GetPath() const {
  static const std::string kScheme = "file://";
  const std::string uri = m_uri.ToStdString(wxConvUTF8);
  if (uri.compare(0, kScheme.size(), kScheme) != 0) {
    return wxEmptyString;
  }
  // After the scheme: the host (usually none), then the path.
  const std::string rest = uri.substr(kScheme.size());
  const size_t slash = rest.find('/');
  std::string host = rest.substr(0, slash);
  std::transform(host.begin(), host.end(), host.begin(), [](char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  });
  // A path on another host (a UNC path) is not a path of this machine.
  if (slash == std::string::npos || (!host.empty() && host != "localhost")) {
    return wxEmptyString;
  }
  return wxString::FromUTF8(FixDrive(DecodePercent(rest.substr(slash))));
}

wxString LspUri::GetUri() const {
  std::string path = m_path.ToStdString(wxConvUTF8);
  for (char &c : path) {
    if (c == '\\') {
      c = '/';
    }
  }
  const bool drive = path.size() >= 2 &&
                     std::isalpha(static_cast<unsigned char>(path[0])) &&
                     path[1] == ':';

  std::string uri = "file://";
  if (drive || path.empty() || path[0] != '/') {
    uri += '/';
  }
  static const char kHex[] = "0123456789ABCDEF";
  for (size_t i = 0; i < path.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(path[i]);
    if ((drive && i == 1) || c == '/' || c == '-' || c == '.' || c == '_' ||
        c == '~' || std::isalnum(c)) {
      uri += static_cast<char>(c);
      continue;
    }
    uri += '%';
    uri += kHex[c >> 4];
    uri += kHex[c & 0x0F];
  }
  return wxString::FromUTF8(uri);
}
