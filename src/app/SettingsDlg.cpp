#include "SettingsDlg.hpp"
#include "app/FileBrowserDlg.hpp"
#include "app/MainFrame.h"
#include "app/MainNotebook.hpp"
#include "app/ThemeManager.h"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/Helpers.h"
#include "core/Logger.h"
#include "core/TmuxCommands.h"
#include "terminal_view.h"
#include <wx/tokenzr.h>

/// A theme colour that the outline of the current tab can have.
struct TabOutlineColour {
  const char *label; ///< The name in the settings dialog.
  wxColour wxTerminalTheme::*member;
};

const std::vector<TabOutlineColour> &GetTabOutlineColours() {
  static const std::vector<TabOutlineColour> colours = {
      {"Text", &wxTerminalTheme::fg},
      {"Red", &wxTerminalTheme::red},
      {"Green", &wxTerminalTheme::green},
      {"Yellow", &wxTerminalTheme::yellow},
      {"Blue", &wxTerminalTheme::blue},
      {"Magenta", &wxTerminalTheme::magenta},
      {"Cyan", &wxTerminalTheme::cyan},
      {"White", &wxTerminalTheme::white},
      {"Bright Red", &wxTerminalTheme::brightRed},
      {"Bright Green", &wxTerminalTheme::brightGreen},
      {"Bright Yellow", &wxTerminalTheme::brightYellow},
      {"Bright Blue", &wxTerminalTheme::brightBlue},
      {"Bright Magenta", &wxTerminalTheme::brightMagenta},
      {"Bright Cyan", &wxTerminalTheme::brightCyan},
      {"Bright White", &wxTerminalTheme::brightWhite},
      {"Selection", &wxTerminalTheme::selectionBg},
      {"Search Match", &wxTerminalTheme::highlightBg},
      {"Cursor", &wxTerminalTheme::cursorColour},
      {"Link", &wxTerminalTheme::linkColour},
  };
  return colours;
}

wxColour SettingsDlg::GetTabOutlineColourOf(const wxTerminalTheme &theme,
                                            const wxString &key) {
  wxColour colour = theme.selectionBg;
  if (key == _("default")) {
    colour = theme.bg.ChangeLightness(theme.IsDark() ? 120 : 80);
  } else {
    for (const auto &entry : GetTabOutlineColours()) {
      if (key == entry.label) {
        colour = theme.*(entry.member);
        break;
      }
    }
  }

  // Some theme colours have alpha; the outline is solid.
  return wxColour{colour.Red(), colour.Green(), colour.Blue()};
}

wxArrayString GetTabOutlineColoursArray() {
  wxArrayString colours;
  for (const auto &entry : GetTabOutlineColours()) {
    colours.Add(entry.label);
  }
  colours.Add(_("default"));
  return colours;
}

namespace {
// The entries of the choices of the tab position (the strings are the ones of
// the dialog).
wxString LabelOf(wxDirection direction) {
  switch (direction) {
  case wxTOP:
    return "Top";
  case wxRIGHT:
    return "Right";
  case wxBOTTOM:
    return "Bottom";
  default:
    return "Left";
  }
}

constexpr wxDirection kTabPositions[] = {wxTOP, wxBOTTOM, wxLEFT, wxRIGHT};

// The tab heights in the order of the choices of the dialog (the saved value of
// a TabHeight does not follow this order, see UiPrefs.h).
constexpr TabHeight kTabHeights[] = {TabHeight::Short, TabHeight::Small,
                                     TabHeight::Medium, TabHeight::Tall};
} // namespace

TabHeight SettingsDlg::GetTabHeight() const {
  const int selection = m_choiceTabHeight->GetSelection();
  if (selection < 0 || selection >= static_cast<int>(std::size(kTabHeights))) {
    return TabHeight::Medium;
  }
  return kTabHeights[selection];
}

void SettingsDlg::SendTabHeight(TabHeight height) {
  wxCommandEvent preview(wxEVT_APP_TAB_HEIGHT);
  preview.SetInt(static_cast<int>(height));
  EventNotifier::Get()->ProcessEvent(preview);
}

void SettingsDlg::PreviewTabHeight() { SendTabHeight(GetTabHeight()); }

void SettingsDlg::RestoreTabHeight() {
  // The prefs have the height from before the dialog until it is accepted.
  SendTabHeight(AppManager::Get().GetPrefs().tabHeight);
}

void SettingsDlg::ConfigureMainTabs(const MainNotebook &notebook) {
  for (wxDirection direction : kTabPositions) {
    const int index =
        m_choiceTabPosition->FindString(wxGetTranslation(LabelOf(direction)));
    if (index != wxNOT_FOUND && !notebook.SupportsTabPosition(direction)) {
      m_choiceTabPosition->Delete(index);
    }
  }
  const auto saved = AppManager::Get().GetPrefs().tabPosition;
  const auto position = GetAvailableTabPosition(saved);
  m_choiceTabPosition->SetStringSelection(wxGetTranslation(LabelOf(position)));
  m_checkBoxCloseButtonOnTab->Enable(notebook.SupportsTabCloseButtons());
}

wxDirection SettingsDlg::GetAvailableTabPosition(wxDirection saved) const {
  const wxString label = wxGetTranslation(LabelOf(saved));
  return m_choiceTabPosition->FindString(label) == wxNOT_FOUND ? wxLEFT : saved;
}

void SettingsDlg::StorePrefs(UiPrefs &prefs) const {
  StoreTerminalPrefs(prefs);
  StoreTabPrefs(prefs);
  prefs.appTheme = GetAppThemeName();
  prefs.checkForUpdatesOnStartup = GetCheckForUpdatesOnStartup();
  prefs.reviewMaxRounds = GetReviewMaxRounds();
  prefs.reviewTimeoutMinutes = GetReviewTimeoutMinutes();
  StoreProgressColours(prefs);
}

void SettingsDlg::StoreTerminalPrefs(UiPrefs &prefs) const {
  prefs.terminalFontDesc = GetSelectedFont().GetNativeFontInfoDesc();
  prefs.terminalTheme = GetTheme();
  prefs.blockCursor = GetUseBlockCursor();
  if (prefs.terminalLoginShell != GetDefaultLoginShell()) {
    prefs.lastTerminalShell.clear();
  }
  prefs.terminalLoginShell = GetDefaultLoginShell();
  prefs.terminalHomeDir = GetDefaultHomeDir();
  prefs.terminalOptimizedDrawing = OptimizeTerminalDrawing();
  prefs.scrollbackLines = GetScrollBackLines();
  // Used by the sessions that start from now on.
  prefs.tmuxEnabled = GetTmuxEnabled();
  prefs.tmuxAgentSettings = GetTmuxAgentSettings();
  prefs.tmuxTerminalSettings = GetTmuxTerminalSettings();
}

void SettingsDlg::StoreTabPrefs(UiPrefs &prefs) const {
  prefs.tabHasCloseButton = IsCloseButtonOnTab();
  // Preserve a hidden preference when the displayed fallback is unchanged.
  if (const auto position = GetTabPosition();
      position != GetAvailableTabPosition(prefs.tabPosition)) {
    prefs.tabPosition = position;
  }
  prefs.tabHeight = GetTabHeight();
  prefs.sideBarTabPosition = GetSideBarTabPosition();
  prefs.tabOutlineColour = GetTabOutlineColour();
  prefs.groupTabs = GetGroupTabs();
  prefs.fileTabShowsFolder = GetFileTabShowsFolder();
  prefs.switcherAllSessions = GetSwitcherAllSessions();
}

SettingsDlg::SettingsDlg(wxWindow *parent) : SettingsDlgBase(parent) {
  const auto &prefs = AppManager::Get().GetPrefs();

  m_initialFont.SetNativeFontInfo(prefs.terminalFontDesc);
  m_fontPicker->SetSelectedFont(m_initialFont);

  m_choiceTabPosition->SetStringSelection(LabelOf(prefs.tabPosition));
  for (size_t i = 0; i < std::size(kTabHeights); ++i) {
    if (kTabHeights[i] == prefs.tabHeight) {
      m_choiceTabHeight->SetSelection(static_cast<int>(i));
    }
  }
  // Not in the generated dialog: the tabs show the height as it is picked.
  m_choiceTabHeight->Bind(wxEVT_CHOICE,
                          [this](wxCommandEvent &) { PreviewTabHeight(); });
  // The side bar has its tabs on the top or at the bottom only.
  m_choiceSideBarTabPosition->SetStringSelection(
      prefs.sideBarTabPosition == wxBOTTOM ? "Bottom" : "Top");
  m_checkBoxCloseButtonOnTab->SetValue(prefs.tabHasCloseButton);
  m_choiceTheme->Append(ThemeManager::Get().Names());
  int where = m_choiceTheme->FindString(prefs.terminalTheme);
  if (where == wxNOT_FOUND && !ThemeManager::Get().Themes().empty()) {
    where = 0;
  }

  if (where != wxNOT_FOUND) {
    m_initialTheme = prefs.terminalTheme;
    m_choiceTheme->SetSelection(where);
  }

  if (wxTerminalViewCtrl::IsOpenGLEnabled()) {
    m_checkBoxOptimizeDrawings->SetValue(false);
    m_checkBoxOptimizeDrawings->Enable(false);
  } else {
    m_checkBoxOptimizeDrawings->SetValue(prefs.terminalOptimizedDrawing);
  }

  auto result = ::FindShells();
  int selection{0};
  for (const auto &[shell_name, shell_cmd] : result.shells) {
    if (prefs.terminalLoginShell == shell_cmd) {
      selection = m_choiceShell->GetCount();
    }
    m_choiceShell->Append(shell_name, new wxStringClientData(shell_cmd));
  }
  m_choiceShell->SetSelection(selection);
  // Not in the generated dialog: it is added here (the last choice).
  m_choiceAppTheme->Append(_("Follow terminal theme"));
  if (prefs.appTheme == kAppThemeFollowTerminal) {
    m_choiceAppTheme->SetSelection(kChoiceFollowTerminal);
  } else {
    switch (ParseAppTheme(prefs.appTheme)) {
    case wxApp::Appearance::Dark:
      m_choiceAppTheme->SetSelection(1);
      break;
    case wxApp::Appearance::Light:
      m_choiceAppTheme->SetSelection(2);
      break;
    case wxApp::Appearance::System:
      m_choiceAppTheme->SetSelection(0);
      break;
    }
  }
  m_checkBoxGroupTabs->SetValue(prefs.groupTabs);
  m_checkBoxFileTabShowsFolder->SetValue(prefs.fileTabShowsFolder);
  m_checkBoxSwitcherAllSessions->SetValue(prefs.switcherAllSessions);
  m_choiceTabOutlineColour->Append(GetTabOutlineColoursArray());
  m_choiceTabOutlineColour->SetStringSelection(prefs.tabOutlineColour);

  m_checkBoxBlockCaret->SetValue(prefs.blockCursor);
  m_checkBoxForNewVersionOnStartup->SetValue(prefs.checkForUpdatesOnStartup);
  m_spinCtrlScrollBackLines->SetValue(prefs.scrollbackLines);
  ShowProgressColours(prefs);
  m_spinCtrlReviewRounds->SetValue(prefs.reviewMaxRounds);
  m_spinCtrlReviewTimeout->SetValue(prefs.reviewTimeoutMinutes);
  m_textCtrlShellWorkingDir->SetValue(prefs.terminalHomeDir);

  m_checkBoxTmuxEnabled->SetValue(prefs.tmuxEnabled);
  m_textCtrlTmuxAgentSettings->SetValue(prefs.tmuxAgentSettings);
  m_textCtrlTmuxTerminalSettings->SetValue(prefs.tmuxTerminalSettings);
  m_buttonResetTmuxAgentSettings->Bind(
      wxEVT_BUTTON, &SettingsDlg::OnResetTmuxAgentSettings, this);
  m_buttonResetTmuxTerminalSettings->Bind(
      wxEVT_BUTTON, &SettingsDlg::OnResetTmuxTerminalSettings, this);
  ShowAnswers();
  GetSizer()->Fit(this);
  PositionDialog(this);
}

SettingsDlg::~SettingsDlg() {}

void SettingsDlg::ShowProgressColours(const UiPrefs &prefs) {
  m_checkBoxProgressColours->SetValue(prefs.customProgressColours);
  m_colourPickerProgressEdge->SetColour(wxColour(prefs.progressEdgeColour));
  m_colourPickerProgressBar->SetColour(wxColour(prefs.progressColour));
}

void SettingsDlg::StoreProgressColours(UiPrefs &prefs) const {
  prefs.customProgressColours = m_checkBoxProgressColours->IsChecked();
  prefs.progressEdgeColour =
      m_colourPickerProgressEdge->GetColour().GetAsString(wxC2S_HTML_SYNTAX);
  prefs.progressColour =
      m_colourPickerProgressBar->GetColour().GetAsString(wxC2S_HTML_SYNTAX);
}

void SettingsDlg::OnProgressColourUI(wxUpdateUIEvent &event) {
  event.Enable(m_checkBoxProgressColours->IsChecked());
}

void SettingsDlg::OnChoiceTheme(wxCommandEvent &event) {
  int selection = event.GetSelection();
  wxString themeName = m_choiceTheme->GetString(selection);
  if (!themeName.empty())
    GetMainFrame()->GetMainView()->GetSessionsBook()->ApplyTheme(themeName);
}

void SettingsDlg::OnFontSelected(wxFontPickerEvent &event) {
  GetMainFrame()->GetMainView()->GetSessionsBook()->ApplyFont(event.GetFont());
}

void SettingsDlg::RestoreThemeAndFont() {
  if (m_initialFont.IsOk())
    GetMainFrame()->GetMainView()->GetSessionsBook()->ApplyFont(m_initialFont);
  if (!m_initialTheme.empty())
    GetMainFrame()->GetMainView()->GetSessionsBook()->ApplyTheme(
        m_initialTheme);
}

void SettingsDlg::OnBrowseForShellWorkingDir(wxCommandEvent &event) {
  wxUnusedVar(event);
  std::unique_ptr<FileProvider> provider{nullptr};
  if (m_choiceShell->GetStringSelection().StartsWith("WSL:")) {
    wxString distroName = m_choiceShell->GetStringSelection().Mid(4);
    distroName.Trim().Trim(false);
    provider =
        std::make_unique<WSLFilesProvider>(distroName, wxEmptyString, true);
  } else {
    provider = std::make_unique<LocalFilesProvider>(wxEmptyString, true);
  }
  FileBrowserDlg dlg(this, std::move(provider));
  if (dlg.ShowModal() == wxID_OK) {
    m_textCtrlShellWorkingDir->ChangeValue(dlg.GetPath());
  }
}

void SettingsDlg::OnResetTmuxAgentSettings(wxCommandEvent &) {
  m_textCtrlTmuxAgentSettings->SetValue(tmux::DefaultAgentSettings());
}

void SettingsDlg::OnResetTmuxTerminalSettings(wxCommandEvent &) {
  m_textCtrlTmuxTerminalSettings->SetValue(tmux::DefaultTerminalSettings());
}

void SettingsDlg::ShowAnswers() {
  m_listCtrlAnswers->DeleteAllItems();
  const auto &entries = AppManager::Get().GetDialogAnswers().GetEntries();
  for (size_t i = 0; i < entries.size(); ++i) {
    const long row = m_listCtrlAnswers->InsertItem(static_cast<long>(i),
                                                   entries[i].m_question);
    m_listCtrlAnswers->SetItem(row, 1, entries[i].m_yes ? _("Yes") : _("No"));
  }
}

void SettingsDlg::OnRemoveAnswerUI(wxUpdateUIEvent &event) {
  // Nothing to take back when the list is empty.
  event.Enable(m_listCtrlAnswers->GetItemCount() > 0);
}

void SettingsDlg::OnRemoveAllAnswersUI(wxUpdateUIEvent &event) {
  event.Enable(m_listCtrlAnswers->GetItemCount() > 0);
}

void SettingsDlg::OnRemoveAnswer(wxCommandEvent &) {
  const long row = m_listCtrlAnswers->GetNextItem(-1, wxLIST_NEXT_ALL,
                                                  wxLIST_STATE_SELECTED);
  const auto &entries = AppManager::Get().GetDialogAnswers().GetEntries();
  if (row < 0 || static_cast<size_t>(row) >= entries.size()) {
    return;
  }
  // A copy: the entry is gone when Remove() returns.
  const wxString key = entries[row].m_key;
  if (Status st = AppManager::Get().GetDialogAnswers().Remove(key); !st.ok()) {
    KLOG_WARN() << "Could not remove the answer: " << st.message();
  }
  ShowAnswers();
}

void SettingsDlg::OnRemoveAllAnswers(wxCommandEvent &) {
  if (Status st = AppManager::Get().GetDialogAnswers().RemoveAll(); !st.ok()) {
    KLOG_WARN() << "Could not remove the answers: " << st.message();
  }
  ShowAnswers();
}

void SettingsDlg::OnTabPosition(wxCommandEvent &event) {
  wxUnusedVar(event);
  // Apply the changes for a preview
}

void SettingsDlg::OnTabOutlineColour(wxCommandEvent &event) {
  wxUnusedVar(event);
  // Apply the changes for a preview
}

wxDirection SettingsDlg::GetTabPosition() const {
  const wxString label = m_choiceTabPosition->GetStringSelection();
  for (wxDirection direction : kTabPositions) {
    if (label == wxGetTranslation(LabelOf(direction))) {
      return direction;
    }
  }
  return wxLEFT;
}

wxDirection SettingsDlg::GetSideBarTabPosition() const {
  return m_choiceSideBarTabPosition->GetStringSelection() == "Bottom" ? wxBOTTOM
                                                                      : wxTOP;
}
