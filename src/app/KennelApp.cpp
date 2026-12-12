#include <wx/app.h>
#include <wx/cmdline.h>
#include <wx/log.h>

#include "app/AppTheme.h"
#include "app/AssetBootstrap.h"
#include "app/KennelManager.hpp"
#include "app/MainFrame.h"
#include "core/AppManager.h"
#include "core/AppPaths.h"
#include "core/CrashHandler.h"
#include "core/FileWatcher.h"
#include "core/Globals.hpp"
#include "core/Logger.h"
#include "core/PromptFileRemover.h"
#include "core/SessionFolderCleaner.h"
#include "core/lsp/LspManager.h"

#ifdef __WXMSW__
#include "app/TreeBook.hpp"
#include <wx/apptrait.h>

namespace {
class KennelAppTraits final : public wxGUIAppTraits {
  wxRendererNative *CreateRenderer() override {
    return TreeBook::CreateSelectionRenderer();
  }
};
} // namespace
#endif

// wxWidgets application entry point. Creates and shows the main window.
class KennelApp : public wxApp {
public:
  int OnExit() override {
    SetKennelManager(nullptr);
    FileWatcher::Get().Clear(); // No page is left to tell
    // The windows are gone: a page that went may have left a remote file to
    // delete (PromptFileRemover). Not longer than a few seconds: a host that
    // does not answer does not keep Kennel open.
    PromptFileRemover::Get().Flush(std::chrono::seconds(5));
    m_folderCleaner.Stop(); // Before wxWidgets cleans up
    return wxApp::OnExit();
  }

  void OnInitCmdLine(wxCmdLineParser &parser) override {
    wxApp::OnInitCmdLine(parser);
    parser.AddOption(
        "d", wxEmptyString,
        "Home directory to use instead of the real user home; Kennel data "
        "is stored under <dir>/.kennel. Lets multiple instances run "
        "side by side with separate data.",
        wxCMD_LINE_VAL_STRING);
    parser.AddOption("l", "log-level",
                     "How much to log: trace, debug, info (the default), warn "
                     "or error.",
                     wxCMD_LINE_VAL_STRING);
    parser.AddSwitch("", "stdout",
                     "Also write the log to the console (the standard "
                     "output).");
  }

  bool OnCmdLineParsed(wxCmdLineParser &parser) override {
    if (!wxApp::OnCmdLineParsed(parser)) {
      return false;
    }
    parser.Found("d", &m_homeOverride);
    wxString level;
    if (parser.Found("log-level", &level) &&
        !Logger::ParseLevel(level, &m_logLevel)) {
      parser.Usage();
      return false;
    }
    if (parser.Found("stdout")) {
      Logger::Get().SetStdout(true);
    }
    return true;
  }

  bool OnInit() override {
    if (!wxApp::OnInit()) {
      return false;
    }
    // Resolve ~/.kennel (or <-d value>/.kennel) and create its directory
    // tree before anything else touches config/workspace/log files.
    const AppPaths paths = m_homeOverride.empty()
                               ? AppPaths::Default()
                               : AppPaths::WithHome(m_homeOverride);
    if (!CreateDataDirectories(paths)) {
      return false;
    }
    DisableWxLogging();
    StartFileLogging(paths);
    InitServices(paths);
    RemoveUnusedSessionFolders();
    ShowMainFrame();
    return true;
  }

private:
#ifdef __WXMSW__
  wxAppTraits *CreateTraits() override { return new KennelAppTraits; }
#endif

  bool CreateDataDirectories(const AppPaths &paths) const {
    wxString error;
    if (!paths.EnsureDirectories(&error)) {
      // The log file lives under the very directory we failed to make,
      // so fall back to a dialog for this one case.
      wxLogError("Kennel could not initialize its data directory:\n%s", error);
      return false;
    }
    return true;
  }

  // No wxWidgets logging, from any thread, so that it can show no dialog:
  // Kennel logs with KLOG_*.
  void DisableWxLogging() const {
    wxLog::EnableLogging(false); // This thread (the main one)
    // A background thread has a switch of its own, which stays on: without a
    // log target its messages are dropped.
    wxLog::DontCreateOnDemand();
    delete wxLog::SetActiveTarget(nullptr);
  }

  // Brings up file logging (~/.kennel/logs exists now) and the crash handler.
  void StartFileLogging(const AppPaths &paths) const {
    wxFileName logFile = paths.LogsDir();
    logFile.SetFullName("kennel.log");
    Logger::Get().SetLogFile(logFile.GetFullPath());
    Logger::Get().SetLevel(m_logLevel);
    KLOG_INFO() << "Kennel starting; data dir: " << paths.Root();

    // Install crash handler before any further initialization so that even
    // early failures produce a backtrace in ~/.kennel/logs/crash_<epoch>.log.
    CrashHandler::Install(paths.LogsDir().GetPath());
  }

  // What the first window needs.
  void InitServices(const AppPaths &paths) {
    // Before any window or font is created.
    LoadBundledFonts();

    // Load config, workspace, and UI prefs into the process-wide AppManager.
    // UI code reaches all of these via AppManager::Get().
    AppManager::Get().Initialize(paths);

    // The core reaches what is live in the application through it.
    SetKennelManager(&m_manager);

    // Before the first page is made: it follows the pages that are open.
    LspManager::Get().Initialize();

    // Before the first window is created.
    ApplyAppTheme(AppManager::Get().GetPrefs().appTheme);
  }

  // Deletes the folders of ~/.kennel/sessions that no session of the workspace
  // (open or archived) uses, on a worker thread. Not for an empty workspace:
  // it may be one that could not be read, and every folder would go.
  void RemoveUnusedSessionFolders() {
    const Workspace &ws = AppManager::Get().InitialWorkspace();
    if (ws.sessions.empty() && ws.archived.empty()) {
      return;
    }
    std::vector<wxString> used;
    for (const Session &session : ws.sessions) {
      const std::vector<wxString> folders = session.GetFolders();
      used.insert(used.end(), folders.begin(), folders.end());
    }
    for (const ArchivedSession &archived : ws.archived) {
      const std::vector<wxString> folders = archived.session.GetFolders();
      used.insert(used.end(), folders.begin(), folders.end());
    }
    m_folderCleaner.RemoveUnused(used);
  }

  void ShowMainFrame() {
    auto *frame = new MainFrame();
    frame->Show(true);
    SetTopWindow(frame);
  }

  KennelManager m_manager;
  // The startup scan of ~/.kennel/sessions (RemoveUnusedSessionFolders()).
  SessionFolderCleaner m_folderCleaner;
  wxString m_homeOverride;
  LogLevel m_logLevel{LogLevel::kInfo};
};

wxIMPLEMENT_APP(KennelApp);
