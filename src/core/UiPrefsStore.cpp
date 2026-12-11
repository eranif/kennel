#include "core/UiPrefsStore.h"

#include "core/JsonUtil.h"
#include "core/Logger.h"

#include <algorithm>

namespace {

using jsonutil::GetBool;
using jsonutil::GetInt;
using jsonutil::GetSizeT;
using jsonutil::GetStr;
using jsonutil::ReadFileUtf8;
using jsonutil::ToUtf8;
using jsonutil::WriteFileUtf8;
using nlohmann::json;

} // namespace

class UiPrefsStore::JsonCodec {
public:
  explicit JsonCodec(json &root) : m_root(root) {}

  void ToJson(const UiPrefs &p) {
    WriteWindow(p);
    WriteTabs(p);
    WriteThemesAndReview(p);
    WriteEditor(p);
    WriteTerminalAndFind(p);
  }

  void ParsePrefs(UiPrefs &p) const {
    ReadWindow(p);
    ReadTabBehaviour(p);
    ReadTabAppearance(p);
    ReadThemes(p);
    ReadTerminalAndFind(p);
    ReadEditor(p);
    ReadIndentationAndReview(p);
    ReadStrings("recentWorkingDirs", p.recentWorkingDirs);
    ReadStrings("recentHosts", p.recentHosts);
  }

private:
  json GetJsonArrayFrom(const std::vector<wxString> &values) const {
    json result = json::array();
    for (const wxString &value : values) {
      result.push_back(ToUtf8(value));
    }
    return result;
  }

  void ReadStrings(const char *key, std::vector<wxString> &values) const {
    if (auto it = m_root.find(key); it != m_root.end() && it->is_array()) {
      for (const auto &item : *it) {
        if (item.is_string()) {
          values.push_back(wxString::FromUTF8(item.get<std::string>()));
        }
      }
    }
  }

  void WriteWindow(const UiPrefs &p) {
    m_root.update({
        {"version", p.version},
        {"window",
         {{"x", p.window.x},
          {"y", p.window.y},
          {"width", p.window.width},
          {"height", p.window.height},
          {"maximized", p.window.maximized}}},
        {"auiLayout", p.auiLayout},
        {"sideBookLayout", ToUtf8(p.sideBookLayout)},
        {"scrollbackLines", p.scrollbackLines},
        {"customProgressColours", p.customProgressColours},
        {"progressEdgeColour", ToUtf8(p.progressEdgeColour)},
        {"progressColour", ToUtf8(p.progressColour)},
    });
  }

  void WriteTabs(const UiPrefs &p) {
    m_root.update({
        {"tabHasCloseButton", p.tabHasCloseButton},
        {"sessionCloseAction", static_cast<int>(p.sessionCloseAction)},
        {"localAgentsScanned", p.localAgentsScanned},
        {"remoteScanOffered", p.remoteScanOffered},
        {"lastTerminalShell", ToUtf8(p.lastTerminalShell)},
        {"tabOutlineColour", p.tabOutlineColour},
        {"tabPosition", static_cast<int>(p.tabPosition)},
        {"treeBookSashPosition", p.treeBookSashPosition},
        {"tabHeight", static_cast<int>(p.tabHeight)},
        {"sideBarTabPosition", static_cast<int>(p.sideBarTabPosition)},
        {"lastSelectedSession", ToUtf8(p.lastSelectedSession)},
    });
  }

  void WriteThemesAndReview(const UiPrefs &p) {
    m_root.update({
        {"terminalTheme", ToUtf8(p.terminalTheme)},
        {"terminalFontDesc", ToUtf8(p.terminalFontDesc)},
        {"appTheme", ToUtf8(p.appTheme)},
        {"terminalOptimizedDrawing", p.terminalOptimizedDrawing},
        {"checkForUpdatesOnStartup", p.checkForUpdatesOnStartup},
        {"reviewMaxRounds", p.reviewMaxRounds},
        {"reviewTimeoutMinutes", p.reviewTimeoutMinutes},
        {"closeReviewBuddyOnDismiss", p.closeReviewBuddyOnDismiss},
        {"recentWorkingDirs", GetJsonArrayFrom(p.recentWorkingDirs)},
        {"recentHosts", GetJsonArrayFrom(p.recentHosts)},
    });
  }

  void WriteEditor(const UiPrefs &p) {
    m_root.update({
        {"blockCursor", p.blockCursor},
        {"wrapLines", p.wrapLines},
        {"groupTabs", p.groupTabs},
        {"fileTabShowsFolder", p.fileTabShowsFolder},
        {"switcherAllSessions", p.switcherAllSessions},
        {"gitSignoff", p.gitSignoff},
        {"highlightBraces", p.highlightBraces},
        {"highlightIndentLines", p.highlightIndentLines},
        {"showIndentWhitespace", p.showIndentWhitespace},
        {"showLineNumbers", p.showLineNumbers},
        {"highlightWord", p.highlightWord},
        {"indentWithTabs", p.indentWithTabs},
        {"indentSize", p.indentSize},
    });
  }

  void WriteTerminalAndFind(const UiPrefs &p) {
    m_root.update({
        {"terminalLoginShell", ToUtf8(p.terminalLoginShell)},
        {"terminalHomeDir", ToUtf8(p.terminalHomeDir)},
        {"findPattern", ToUtf8(p.findPattern)},
        {"findRegex", p.findRegex},
        {"findMatchCase", p.findMatchCase},
        {"findWholeWord", p.findWholeWord},
        {"findInclude", ToUtf8(p.findInclude)},
        {"findExclude", ToUtf8(p.findExclude)},
        {"findFolder", ToUtf8(p.findFolder)},
        {"tmuxEnabled", p.tmuxEnabled},
        {"tmuxAgentSettings", ToUtf8(p.tmuxAgentSettings)},
        {"tmuxTerminalSettings", ToUtf8(p.tmuxTerminalSettings)},
    });
  }

  void ReadWindow(UiPrefs &p) const {
    p.version = GetInt(m_root, "version", p.version);
    if (auto it = m_root.find("window");
        it != m_root.end() && it->is_object()) {
      p.window.x = GetInt(*it, "x", p.window.x);
      p.window.y = GetInt(*it, "y", p.window.y);
      p.window.width = GetInt(*it, "width", p.window.width);
      p.window.height = GetInt(*it, "height", p.window.height);
      p.window.maximized = GetBool(*it, "maximized", p.window.maximized);
    }
    p.auiLayout = GetStr(m_root, "auiLayout", p.auiLayout);
    p.sideBookLayout = GetStr(m_root, "sideBookLayout", p.sideBookLayout);
  }

  void ReadTabBehaviour(UiPrefs &p) const {
    p.tabHasCloseButton =
        GetBool(m_root, "tabHasCloseButton", p.tabHasCloseButton);
    {
      const int action = GetInt(m_root, "sessionCloseAction",
                                static_cast<int>(p.sessionCloseAction));
      if (action >= static_cast<int>(CloseAction::Ask) &&
          action <= static_cast<int>(CloseAction::Close)) {
        p.sessionCloseAction = static_cast<CloseAction>(action);
      }
    }
    // A prefs file from before the agents were looked for is not a first run:
    // the user has set up Kennel already, and an agent they removed must not
    // come back. Only a missing file (no one ran Kennel here) is a first run.
    p.localAgentsScanned = GetBool(m_root, "localAgentsScanned", true);
    p.remoteScanOffered = GetBool(m_root, "remoteScanOffered", true);
    p.lastTerminalShell =
        GetStr(m_root, "lastTerminalShell", p.lastTerminalShell);
  }

  void ReadTabAppearance(UiPrefs &p) const {
    p.tabOutlineColour = GetStr(m_root, "tabOutlineColour", p.tabOutlineColour);
    p.tabPosition = static_cast<wxDirection>(
        GetInt(m_root, "tabPosition", static_cast<int>(p.tabPosition)));
    p.treeBookSashPosition = std::max(
        1, GetInt(m_root, "treeBookSashPosition", p.treeBookSashPosition));
    {
      const int height =
          GetInt(m_root, "tabHeight", static_cast<int>(p.tabHeight));
      if (height >= static_cast<int>(TabHeight::Short) &&
          height <= static_cast<int>(TabHeight::Small)) {
        p.tabHeight = static_cast<TabHeight>(height);
      }
    }
    p.sideBarTabPosition = static_cast<wxDirection>(GetInt(
        m_root, "sideBarTabPosition", static_cast<int>(p.sideBarTabPosition)));
  }

  void ReadThemes(UiPrefs &p) const {
    p.scrollbackLines = GetSizeT(m_root, "scrollbackLines", p.scrollbackLines);
    p.customProgressColours =
        GetBool(m_root, "customProgressColours", p.customProgressColours);
    p.progressEdgeColour =
        GetStr(m_root, "progressEdgeColour", p.progressEdgeColour);
    p.progressColour = GetStr(m_root, "progressColour", p.progressColour);
    p.lastSelectedSession =
        GetStr(m_root, "lastSelectedSession", p.lastSelectedSession);
    p.terminalTheme = GetStr(m_root, "terminalTheme", p.terminalTheme);
    p.terminalFontDesc = GetStr(m_root, "terminalFontDesc", p.terminalFontDesc);
    p.appTheme = GetStr(m_root, "appTheme", p.appTheme);
  }

  void ReadTerminalAndFind(UiPrefs &p) const {
    p.terminalLoginShell =
        GetStr(m_root, "terminalLoginShell", p.terminalLoginShell);
    p.terminalHomeDir = GetStr(m_root, "terminalHomeDir", p.terminalHomeDir);
    p.findPattern = GetStr(m_root, "findPattern", p.findPattern);
    p.findRegex = GetBool(m_root, "findRegex", p.findRegex);
    p.findMatchCase = GetBool(m_root, "findMatchCase", p.findMatchCase);
    p.findWholeWord = GetBool(m_root, "findWholeWord", p.findWholeWord);
    p.findInclude = GetStr(m_root, "findInclude", p.findInclude);
    p.findExclude = GetStr(m_root, "findExclude", p.findExclude);
    p.findFolder = GetStr(m_root, "findFolder", p.findFolder);
    p.tmuxEnabled = GetBool(m_root, "tmuxEnabled", p.tmuxEnabled);
    p.tmuxAgentSettings =
        GetStr(m_root, "tmuxAgentSettings", p.tmuxAgentSettings);
    p.tmuxTerminalSettings =
        GetStr(m_root, "tmuxTerminalSettings", p.tmuxTerminalSettings);
    p.terminalOptimizedDrawing =
        GetBool(m_root, "terminalOptimizedDrawing", p.terminalOptimizedDrawing);
  }

  void ReadEditor(UiPrefs &p) const {
    p.blockCursor = GetBool(m_root, "blockCursor", p.blockCursor);
    p.wrapLines = GetBool(m_root, "wrapLines", p.wrapLines);
    p.groupTabs = GetBool(m_root, "groupTabs", p.groupTabs);
    p.fileTabShowsFolder =
        GetBool(m_root, "fileTabShowsFolder", p.fileTabShowsFolder);
    p.switcherAllSessions =
        GetBool(m_root, "switcherAllSessions", p.switcherAllSessions);
    p.gitSignoff = GetBool(m_root, "gitSignoff", p.gitSignoff);
    p.highlightBraces = GetBool(m_root, "highlightBraces", p.highlightBraces);
    p.highlightIndentLines =
        GetBool(m_root, "highlightIndentLines", p.highlightIndentLines);
    p.showIndentWhitespace =
        GetBool(m_root, "showIndentWhitespace", p.showIndentWhitespace);
    p.showLineNumbers = GetBool(m_root, "showLineNumbers", p.showLineNumbers);
    p.highlightWord = GetBool(m_root, "highlightWord", p.highlightWord);
    p.indentWithTabs = GetBool(m_root, "indentWithTabs", p.indentWithTabs);
  }

  void ReadIndentationAndReview(UiPrefs &p) const {
    p.indentSize = GetInt(m_root, "indentSize", p.indentSize);
    if (p.indentSize != 2 && p.indentSize != 4 && p.indentSize != 8) {
      p.indentSize = 0; // Not one of the sizes of the menu: none was chosen
    }
    p.checkForUpdatesOnStartup =
        GetBool(m_root, "checkForUpdatesOnStartup", p.checkForUpdatesOnStartup);
    p.closeReviewBuddyOnDismiss = GetBool(m_root, "closeReviewBuddyOnDismiss",
                                          p.closeReviewBuddyOnDismiss);
    p.reviewMaxRounds =
        std::max(GetInt(m_root, "reviewMaxRounds", p.reviewMaxRounds), 1);
    p.reviewTimeoutMinutes = std::max(
        GetInt(m_root, "reviewTimeoutMinutes", p.reviewTimeoutMinutes), 1);
  }

  json &m_root;
};

UiPrefsStore::UiPrefsStore(AppPaths paths) : m_paths(std::move(paths)) {}

Status UiPrefsStore::Load(UiPrefs &prefs) {
  const wxString path = m_paths.PersistFile().GetFullPath();

  std::string raw;
  if (Status status = ReadPrefsFile(path, raw); !status.ok()) {
    return status;
  }

  json root = json::parse(raw, /*cb=*/nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object()) {
    return Status::Error(
        "Ignoring corrupt .persist.json; using default UI prefs");
  }

  JsonCodec(root).ParsePrefs(prefs);
  return Status::Ok();
}

Status UiPrefsStore::ReadPrefsFile(const wxString &path,
                                   std::string &raw) const {
  if (!wxFileExists(path)) {
    return Status::Error("Prefs file not found");
  }
  if (!ReadFileUtf8(path, &raw)) {
    KLOG_WARN() << "Could not read .persist.json; using default UI prefs";
    return Status::Error("Failed to read prefs file");
  }

  return Status::Ok();
}

Status UiPrefsStore::Save(const UiPrefs &prefs) {
  const wxString path = m_paths.PersistFile().GetFullPath();
  json root = json::object();
  JsonCodec(root).ToJson(prefs);
  const std::string text = root.dump(2);
  if (!WriteFileUtf8(path, text)) {
    return Status::Error(
        wxString::Format("Could not write UI prefs file: %s", path));
  }
  return Status::Ok();
}
