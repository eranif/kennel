#include "app/StartAgentDialog.hpp"

#include "app/FileBrowserDlg.hpp"
#include "app/MainFrame.h"
#include "app/PageNames.h"
#include "core/AdapterRegistry.h"
#include "core/AppManager.h"
#include "core/TmuxClient.h"
#include "core/UiPrefs.h"

#include "core/Helpers.h"
#include <wx/clntdata.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/textdlg.h>
#include <wx/utils.h>

namespace {
wxString NormaliseFilename(const wxString &str) {
  wxString fixed;
  fixed.reserve(str.size());
  for (const auto &ch : str) {
    if (wxIsalnum(ch) || ch == '-' || ch == '_' || ch == '.') {
      fixed << ch;
      continue;
    }
    fixed << '_';
  }
  return fixed;
}
} // namespace

StartAgentDialog::StartAgentDialog(wxWindow *parent)
    : StartAgentDialogBase(parent) {
  wxString existMessage;
  existMessage << wxT("⚠") << _(" Session name already exists");
  m_staticTextErrorMessage->SetLabel(existMessage);
  PopulateClients();
  PopulateRecentDirs();
  // The default is the setting; the box is shown for an agent that can run in
  // tmux, and follows the choice of the agent.
  m_checkBoxRunInTmux->SetValue(AppManager::Get().GetPrefs().tmuxEnabled);
  m_choiceClients->Bind(wxEVT_CHOICE, [this](wxCommandEvent &event) {
    event.Skip();
    UpdateTmuxChoice();
    UpdateNameError();
  });
  UpdateTmuxChoice();
  // Typing the name of the Terminals or Files container is not possible: the
  // text goes back to what it was.
  m_comboBoxGroup->Bind(wxEVT_TEXT, [this](wxCommandEvent &event) {
    const wxString text = m_comboBoxGroup->GetValue();
    if (IsReservedGroupName(text)) {
      m_comboBoxGroup->ChangeValue(m_lastGroupText);
      m_comboBoxGroup->SetInsertionPointEnd();
      return;
    }
    m_lastGroupText = text;
    UpdateNameError();
    event.Skip();
  });
  GetSizer()->Fit(this);
  Layout();
  CenterOnParent();
}

StartAgentDialog::~StartAgentDialog() {}

void StartAgentDialog::PopulateClients() {
  m_choiceClients->Clear();
  const AdapterRegistry &registry = AppManager::Get().Adapters();

  for (const wxString &name : registry.AgentNames()) {
    const int row = m_choiceClients->Append(name);
    m_choiceClients->SetClientObject(row, new wxStringClientData(name));
  }

  if (!m_choiceClients->IsEmpty()) {
    m_choiceClients->SetSelection(0);
  }

  // Existing logical groups. Excludes "Terminals".
  m_comboBoxGroup->Clear();
  m_comboBoxGroup->Append(
      GetMainFrame()->GetMainView()->GetSessionsBook()->GetGroupNames());
  if (m_comboBoxGroup->GetCount() > 0) {
    m_comboBoxGroup->SetSelection(0);
  }

  CenterOnParent();
  Move(GetPosition().x, GetParent()->GetPosition().y);
}

void StartAgentDialog::PopulateRecentDirs() {
  // The folders the user picked before, the latest first.
  m_comboBoxWorkingDir->Clear();
  for (const wxString &dir : AppManager::Get().GetPrefs().recentWorkingDirs) {
    m_comboBoxWorkingDir->Append(dir);
  }
  if (m_comboBoxWorkingDir->GetCount() > 0) {
    m_comboBoxWorkingDir->SetSelection(0);
  }
}

wxString StartAgentDialog::GetCustomWorkingDir() const {
  if (!UsingCustomWorkingDir()) {
    return wxString{};
  }
  wxString dir = m_comboBoxWorkingDir->GetValue();
  dir.Trim().Trim(false);
  return dir;
}

wxString StartAgentDialog::SelectedAgentId() const {
  const int sel = m_choiceClients->GetSelection();
  if (sel == wxNOT_FOUND) {
    return wxString{};
  }
  auto *data =
      static_cast<wxStringClientData *>(m_choiceClients->GetClientObject(sel));
  return data ? data->GetData() : wxString{};
}

bool StartAgentDialog::SetSelectedClientName(const wxString &name) {
  for (unsigned int i = 0; i < m_choiceClients->GetCount(); ++i) {
    auto *data =
        static_cast<wxStringClientData *>(m_choiceClients->GetClientObject(i));
    if (data && data->GetData() == name) {
      m_choiceClients->SetSelection(static_cast<int>(i));
      UpdateTmuxChoice();
      return true;
    }
  }
  return false;
}

void StartAgentDialog::SetSelectedGroup(const wxString &name) {
  m_comboBoxGroup->SetValue(name);
}

void StartAgentDialog::SetSessionName(const wxString &name) {
  m_textCtrlName->SetValue(name);
  m_textCtrlName->SelectAll();
}

void StartAgentDialog::OnOkUI(wxUpdateUIEvent &event) {
  wxString name = m_textCtrlName->GetValue();
  name.Trim().Trim(false);
  event.Enable(!name.IsEmpty() &&
               !GetMainFrame()->GetMainView()->GetSessionsBook()->IsNameExist(
                   name, MakeGroupName(), SelectedAgentId()));
}

wxString StartAgentDialog::MakeGroupName() const {
  wxString groupName = m_comboBoxGroup->GetValue();
  if (groupName.empty()) {
    groupName = _("Default");
  }
  return groupName;
}

bool StartAgentDialog::UsingCustomWorkingDir() const {
  return m_checkBoxUseCustomDir->IsChecked();
}

wxString StartAgentDialog::MakeWorkingDir() const {
  if (UsingCustomWorkingDir()) {
    // If user requested a custom working directory, use it.
    wxString dir = GetCustomWorkingDir();
    wxString name = m_textCtrlName->GetValue();
    name.Trim().Trim(false);
    if (m_checkBoxSessionFolder->IsChecked() && !dir.empty() && !name.empty()) {
      // A folder of the session name in it: /tmp + "my-session" is
      // /tmp/my-session.
      if (!dir.EndsWith("/") && !dir.EndsWith("\\")) {
        dir << GetAgentPathSeparator();
      }
      dir << NormaliseFilename(name);
    }
    return dir;
  }

  if (SelectedAgentId().empty())
    return wxEmptyString;

  const auto *a = AppManager::Get().Adapters().FindAgent(SelectedAgentId());
  if (a == nullptr)
    return wxEmptyString;

  wxString folder;
  if (a->IsRemote()) {
    folder = "$HOME/.kennel/sessions";
  } else {
    folder = AppManager::Get().Paths().SessionsDir().GetPath();
  }

  // Session names are only unique within their group, so the default folder
  // must include the group name too — otherwise same-named sessions in
  // different groups would collide on disk.
  folder << "/" << NormaliseFilename(MakeGroupName()) << "_"
         << NormaliseFilename(m_textCtrlName->GetValue());
  return folder;
}

NewSessionRequest StartAgentDialog::GetRequest() const {
  return NewSessionRequest{
      .name = m_textCtrlName->GetValue(),
      .agentName = SelectedAgentId(),
      .workingDir = MakeWorkingDir(),
      .resume = m_checkBoxResume->IsChecked(),
      .groupName = MakeGroupName(),
      // The box is hidden when the agent runs where there is no tmux.
      .runInTmux = m_checkBoxRunInTmux->IsShown()
                       ? std::optional<bool>(m_checkBoxRunInTmux->IsChecked())
                       : std::nullopt,
  };
}

void StartAgentDialog::UpdateTmuxChoice() {
  // Whether the agent runs where tmux can: not for a Windows shell of this
  // machine (see Session::GetTmuxAccount() and TmuxClient::IsAvailableFor()).
  bool available = false;
  if (const AgentDef *agent =
          AppManager::Get().Adapters().FindAgent(SelectedAgentId())) {
    Session session;
    session.agentName = agent->name;
    available = TmuxClient::IsAvailableFor(session.GetTmuxAccount(
        *agent, AppManager::Get().GetPrefs().terminalLoginShell));
  }
  if (m_checkBoxRunInTmux->IsShown() == available) {
    return;
  }
  m_checkBoxRunInTmux->Show(available);
  // The minimum size follows the box; a size that the user chose is kept.
  GetSizer()->SetSizeHints(this);
  Layout();
}

void StartAgentDialog::OnNameUpdated(wxCommandEvent &event) {
  wxUnusedVar(event);
  UpdateNameError();
}

void StartAgentDialog::UpdateNameError() {
  wxString name = m_textCtrlName->GetValue();
  name.Trim().Trim(false);
  const bool taken =
      GetMainFrame()->GetMainView()->GetSessionsBook()->IsNameExist(
          name, MakeGroupName(), SelectedAgentId());
  if (m_staticTextErrorMessage->IsShown() == taken) {
    return;
  }
  m_staticTextErrorMessage->Show(taken);
  GetSizer()->Fit(this);
  GetSizer()->Layout();
}

void StartAgentDialog::OnBrowseWD(wxCommandEvent &event) {
  auto agentName = SelectedAgentId();
  const AgentDef *agent = AppManager::Get().Adapters().FindAgent(agentName);
  if (agent && agent->IsRemote()) {
    auto remote =
        std::make_shared<KennelRemote>(agent->remoteHost, agent->remoteUser);
    auto provider = std::make_unique<RemoteFilesProvider>(
        remote, agent->remoteHost, agent->remoteUser, wxEmptyString, true);
    FileBrowserDlg dlg{this, std::move(provider)};
    if (dlg.ShowModal() == wxID_OK) {
      m_comboBoxWorkingDir->SetValue(dlg.GetPath());
    }
    return;
  } else if (agent && agent->IsWSL() &&
             ::FindShellNameByCommand(agent->loginShell).has_value()) {
    wxString wslname = *::FindShellNameByCommand(agent->loginShell);
    wslname = wslname.Mid(5);
    auto provider =
        std::make_unique<WSLFilesProvider>(wslname, wxEmptyString, true);
    FileBrowserDlg dlg{this, std::move(provider)};
    if (dlg.ShowModal() == wxID_OK) {
      m_comboBoxWorkingDir->SetValue(dlg.GetPath());
    }
    return;
  }

  // Create provider for directories only
  auto provider = std::make_unique<LocalFilesProvider>(::wxGetHomeDir(), true);
  FileBrowserDlg dlg{this, std::move(provider)};
  if (dlg.ShowModal() == wxID_OK) {
    m_comboBoxWorkingDir->SetValue(dlg.GetPath());
  }
}

void StartAgentDialog::OnWorkingDirPreviewUI(wxUpdateUIEvent &event) {
  wxUnusedVar(event);
  const wxString dir = MakeWorkingDir();
  wxString preview = wxString::Format(_("Working directory: %s"), dir);
  // Only when it changed: this runs whenever the dialog is idle.
  if (m_staticTextPreviewDir->GetLabelText() != preview) {
    // The text, not a label: a '&' in a path is no mnemonic.
    m_staticTextPreviewDir->SetLabelText(preview);
    // A long path is cut: the tooltip has all of it.
    m_staticTextPreviewDir->SetToolTip(preview);
  }
}

wxString StartAgentDialog::GetAgentPathSeparator() const {
  const AgentDef *agent =
      AppManager::Get().Adapters().FindAgent(SelectedAgentId());
  if (agent != nullptr && (agent->IsRemote() || agent->IsWSL())) {
    return "/";
  }
  return wxString(wxFileName::GetPathSeparator());
}

void StartAgentDialog::OnUseCustomWorkingDirUI(wxUpdateUIEvent &event) {
  event.Enable(m_checkBoxUseCustomDir->IsChecked());
}
