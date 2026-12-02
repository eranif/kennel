#include "app/KennelManager.hpp"

#include "app/FilePage.hpp"
#include "app/MainFrame.h"
#include "app/MainNotebook.hpp"
#include "app/MainView.hpp"
#include "app/SessionHost.hpp"
#include "app/SessionPage.hpp"

IEditor *KennelManager::GetActiveEditor() const {
  // No window while the application starts and ends.
  if (GetMainFrame() == nullptr) {
    return nullptr;
  }
  return GetMainView()->GetSessionsBook()->GetActiveFilePage();
}

bool KennelManager::IsTerminalPaneFocused() const {
  return GetMainFrame() != nullptr &&
         GetMainView()->GetSessionsBook()->FindFocusedTerminalPage() != nullptr;
}

std::vector<IEditor *> KennelManager::GetAllEditors() const {
  std::vector<IEditor *> editors;
  if (GetMainFrame() == nullptr) {
    return editors;
  }
  for (FilePage *page : GetMainView()->GetSessionsBook()->GetFiles()) {
    editors.push_back(page);
  }
  return editors;
}

IEditor *KennelManager::FindEditorByUID(FilePageUID uid) const {
  for (IEditor *editor : GetAllEditors()) {
    if (editor->GetEditorUID() == uid) {
      return editor;
    }
  }
  return nullptr;
}

void KennelManager::ScheduleEditorClose(FilePageUID uid) {
  if (GetMainFrame() == nullptr) {
    return; // No window while the application starts and ends
  }
  MainNotebook *book = GetMainView()->GetSessionsBook();
  book->CallAfter(&MainNotebook::CloseEditorByUID, uid);
}

void KennelManager::ScheduleCloseSessionEditors(SessionUID session,
                                                FilePageUID kept) {
  if (GetMainFrame() == nullptr) {
    return; // No window while the application starts and ends
  }
  MainNotebook *book = GetMainView()->GetSessionsBook();
  book->CallAfter(&MainNotebook::CloseSessionFiles, session, kept);
}

ISession *KennelManager::GetActiveSession() const {
  if (GetMainFrame() == nullptr) {
    return nullptr;
  }
  const SessionHost *host = GetMainView()->GetSessionsBook()->GetActiveHost();
  return host != nullptr ? host->GetSessionPage() : nullptr;
}

std::vector<ISession *> KennelManager::GetAllSessions() const {
  std::vector<ISession *> sessions;
  if (GetMainFrame() == nullptr) {
    return sessions;
  }
  for (SessionPage *page : GetMainView()->GetSessionsBook()->GetSessions()) {
    sessions.push_back(page);
  }
  return sessions;
}

ISession *KennelManager::FindSessionByUID(SessionUID uid) const {
  for (ISession *session : GetAllSessions()) {
    if (session->GetSessionUID() == uid) {
      return session;
    }
  }
  return nullptr;
}

std::optional<wxString> KennelManager::GetSelectedText() const {
  if (GetMainFrame() == nullptr) {
    return std::nullopt;
  }
  const SessionHost *host = GetMainView()->GetSessionsBook()->GetActiveHost();
  if (host == nullptr)
    return std::nullopt;
  return host->GetSelectedText();
}
