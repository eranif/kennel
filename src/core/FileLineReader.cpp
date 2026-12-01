#include "core/FileLineReader.h"

#include "core/Logger.h"
#include "core/SftpClient.h"
#include "core/WslPath.h"

#include <algorithm>
#include <wx/ffile.h>

wxDEFINE_EVENT(wxEVT_LINES_READ_BATCH, LineReadEvent);
wxDEFINE_EVENT(wxEVT_LINES_READ_DONE, LineReadEvent);

namespace {
// The longest line that is kept, in characters.
constexpr size_t kMaxTextLength = 400;
} // namespace

FileLineReader::FileLineReader(wxEvtHandler *handler) : m_handler(handler) {}

FileLineReader::~FileLineReader() {
  Cancel();
  if (m_future.valid()) {
    m_future.wait();
  }
}

bool FileLineReader::IsRunning() const {
  return m_future.valid() && !m_reported;
}

void FileLineReader::Cancel() { m_cancel = true; }

Status FileLineReader::Start(const Account &account,
                             std::vector<LinePlace> places) {
  if (IsRunning()) {
    return Status::Error(_("Lines are already being read"));
  }
  if (m_future.valid()) {
    m_future.wait(); // The last worker is about to return
  }
  m_cancel = false;
  m_reported = false;
  const int generation = ++m_generation;
  m_future =
      std::async(std::launch::async, [this, account, places = std::move(places),
                                      generation]() mutable {
        Run(account, std::move(places), generation);
      });
  return Status::Ok();
}

void FileLineReader::Run(Account account, std::vector<LinePlace> places,
                         int generation) {
  // Each file once (in the order of the paths).
  std::map<wxString, std::vector<LinePlace>> byFile;
  for (LinePlace &place : places) {
    byFile[place.path].push_back(std::move(place));
  }
  for (const auto &[path, filePlaces] : byFile) {
    if (m_cancel) {
      break;
    }
    const StatusOr<std::string> content = ReadContent(account, path);
    if (!content.ok()) {
      KLOG_DEBUG() << "Lines: " << path << ": " << content.status().message();
      continue;
    }
    SendBatch(generation, MakeTexts(*content, filePlaces));
  }
  SendDone(generation);
}

StatusOr<std::string> FileLineReader::ReadContent(const Account &account,
                                                  const wxString &path) const {
  if (account.IsRemote()) {
    auto read = SftpClient::ReadFile(account.GetName(), account.GetUser(), path,
                                     {}, kMaxFileBytes);
    if (!read.ok()) {
      return read.status();
    }
    return std::move(read.value().content);
  }
  return ReadLocalFile(
      account.IsWSL() ? wsl::ToWindowsPath(account.GetName(), path) : path);
}

StatusOr<std::string>
FileLineReader::ReadLocalFile(const wxString &path) const {
  wxFFile file(path, "rb");
  const wxFileOffset length = file.IsOpened() ? file.Length() : wxInvalidOffset;
  if (length < 0 || static_cast<size_t>(length) > kMaxFileBytes) {
    return Status::Error(_("The file cannot be read"));
  }
  std::string bytes(static_cast<size_t>(length), '\0');
  if (file.Read(bytes.data(), bytes.size()) != bytes.size()) {
    return Status::Error(_("The file cannot be read"));
  }
  return bytes;
}

std::vector<LineText>
FileLineReader::MakeTexts(const std::string &content,
                          const std::vector<LinePlace> &places) const {
  std::vector<size_t> starts = {0};
  for (size_t i = 0; i < content.size(); ++i) {
    if (content[i] == '\n') {
      starts.push_back(i + 1);
    }
  }
  std::vector<LineText> texts;
  for (const LinePlace &place : places) {
    LineText text;
    if (MakeText(content, starts, place, &text)) {
      texts.push_back(std::move(text));
    }
  }
  return texts;
}

std::string FileLineReader::GetLine(const std::string &content,
                                    const std::vector<size_t> &starts,
                                    int line) const {
  const size_t begin = starts[line - 1];
  size_t end = static_cast<size_t>(line) < starts.size()
                   ? starts[line] - 1 // Without the '\n'
                   : content.size();
  if (end > begin && content[end - 1] == '\r') {
    --end;
  }
  return content.substr(begin, end - begin);
}

bool FileLineReader::MakeText(const std::string &content,
                              const std::vector<size_t> &starts,
                              const LinePlace &place, LineText *text) const {
  if (place.line < 1 || static_cast<size_t>(place.line) > starts.size()) {
    return false;
  }
  const std::string raw = GetLine(content, starts, place.line);
  size_t indent = 0;
  while (indent < raw.size() && (raw[indent] == ' ' || raw[indent] == '\t')) {
    ++indent;
  }
  const size_t column = std::max(place.column, 1) - 1;
  text->index = place.index;
  text->text = Decode(raw.substr(indent)).Left(kMaxTextLength);
  text->matchStart = std::max(0, CountChars(raw, indent, column));
  text->column = CountChars(raw, 0, column) + 1;
  return true;
}

wxString FileLineReader::Decode(const std::string &bytes) const {
  wxString decoded = wxString::FromUTF8(bytes.data(), bytes.size());
  if (decoded.empty() && !bytes.empty()) {
    // Not UTF-8 (a file in a code page): shown byte by byte.
    decoded = wxString(bytes.data(), wxConvISO8859_1, bytes.size());
  }
  return decoded;
}

int FileLineReader::CountChars(const std::string &text, size_t from,
                               size_t to) const {
  to = std::min(to, text.size());
  int count = 0;
  for (size_t i = from; i < to; ++i) {
    if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
      ++count;
    }
  }
  return count;
}

void FileLineReader::SendBatch(int generation, std::vector<LineText> lines) {
  if (lines.empty() || m_cancel) {
    return;
  }
  auto *event = new LineReadEvent(wxEVT_LINES_READ_BATCH);
  event->SetInt(generation);
  event->Lines() = std::move(lines);
  m_handler->QueueEvent(event);
}

void FileLineReader::SendDone(int generation) {
  auto *done = new LineReadEvent(wxEVT_LINES_READ_DONE);
  done->SetInt(generation);
  // Before the event, so that its handler can start another reading.
  m_reported = true;
  m_handler->QueueEvent(done);
}
