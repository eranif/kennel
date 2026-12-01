#pragma once

#include "core/Account.h"
#include "core/Status.h"

#include <atomic>
#include <future>
#include <map>
#include <string>
#include <vector>
#include <wx/event.h>
#include <wx/string.h>

// A place whose line is wanted: `index` is the caller's own number for it (it
// comes back with the text).
struct LinePlace {
  size_t index{0};
  wxString path;
  int line{1};   // From 1
  int column{1}; // From 1, in bytes of the line (as a language server says it)
};

// The text of a line of a file.
struct LineText {
  size_t index{0};
  // The line without its indentation and its end, cut when it is very long.
  wxString text;
  // Where the place is in `text`, in characters from 0 (0 when the place is in
  // the indentation).
  int matchStart{0};
  // The column of the place in the whole line (the indentation is in it), in
  // characters from 1.
  int column{1};
};

// The answers of FileLineReader. Sent to the handler given to FileLineReader,
// on its thread (the UI thread).
class LineReadEvent : public wxCommandEvent {
public:
  explicit LineReadEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : wxCommandEvent(type, id) {}
  LineReadEvent(const LineReadEvent &) = default;
  wxEvent *Clone() const override { return new LineReadEvent(*this); }

  // wxEVT_LINES_READ_BATCH: the lines of one file. A place whose file or line
  // could not be read is not in it.
  const std::vector<LineText> &GetLines() const { return m_lines; }
  std::vector<LineText> &Lines() { return m_lines; }

private:
  std::vector<LineText> m_lines;
};

// Both events carry the number of their reading in GetInt(): the
// FileLineReader::GetGeneration() of the Start() that began it (see
// FindInFiles).
// Sent while the reading runs, once for each file.
wxDECLARE_EVENT(wxEVT_LINES_READ_BATCH, LineReadEvent);
// Sent once, last, whatever the outcome.
wxDECLARE_EVENT(wxEVT_LINES_READ_DONE, LineReadEvent);

// Reads the lines of some places of the files of an account (the text of each
// reference that a language server found), each file once, on a thread of its
// own, and reports with LineReadEvent. One reading at a time. A file of this
// machine and of a WSL distribution is read through the file system, one of a
// remote host with SftpClient. A file that is bigger than kMaxFileBytes or that
// cannot be read is skipped.
//
// The handler must outlive this object. The destructor cancels and waits for
// the worker. GUI-free.
class FileLineReader {
public:
  static constexpr size_t kMaxFileBytes = 8 * 1024 * 1024;

  explicit FileLineReader(wxEvtHandler *handler);
  ~FileLineReader();

  FileLineReader(const FileLineReader &) = delete;
  FileLineReader &operator=(const FileLineReader &) = delete;

  // Starts reading the lines of `places`. An error (and no event) when a
  // reading runs. Otherwise a wxEVT_LINES_READ_DONE always comes.
  Status Start(const Account &account, std::vector<LinePlace> places);

  // Asks the running reading to stop. wxEVT_LINES_READ_DONE still comes.
  void Cancel();

  bool IsRunning() const;

  // The number of the last reading that Start() began (1 for the first). Only
  // the UI thread calls Start() and this.
  int GetGeneration() const { return m_generation; }

private:
  void Run(Account account, std::vector<LinePlace> places, int generation);
  // The bytes of the file at `path` of the account.
  StatusOr<std::string> ReadContent(const Account &account,
                                    const wxString &path) const;
  StatusOr<std::string> ReadLocalFile(const wxString &path) const;
  // The texts of `places` (all of one file) in `content`.
  std::vector<LineText> MakeTexts(const std::string &content,
                                  const std::vector<LinePlace> &places) const;
  // The line `place.line` of `content` (`starts` has where each line starts),
  // or false when the file has no such line.
  bool MakeText(const std::string &content, const std::vector<size_t> &starts,
                const LinePlace &place, LineText *text) const;
  // The line `line` (from 1) of `content`, without its end.
  std::string GetLine(const std::string &content,
                      const std::vector<size_t> &starts, int line) const;
  // `bytes` as text: UTF-8, or byte by byte when it is not.
  wxString Decode(const std::string &bytes) const;
  // The characters of `text` from byte `from` up to byte `to`.
  int CountChars(const std::string &text, size_t from, size_t to) const;
  void SendBatch(int generation, std::vector<LineText> lines);
  void SendDone(int generation);

  wxEvtHandler *m_handler;
  std::atomic<bool> m_cancel{false};
  // The worker has queued wxEVT_LINES_READ_DONE (see FindInFiles).
  std::atomic<bool> m_reported{false};
  int m_generation{0};
  std::future<void> m_future;
};
