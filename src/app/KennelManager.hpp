#pragma once

#include "core/IManager.h"

// The IManager of the application: the editors are the file pages of the main
// notebook, and the sessions are its session pages.
class KennelManager : public IManager {
public:
  IEditor *GetActiveEditor() const override;
  bool IsTerminalPaneFocused() const override;
  std::vector<IEditor *> GetAllEditors() const override;
  IEditor *FindEditorByUID(FilePageUID uid) const override;
  void ScheduleEditorClose(FilePageUID uid) override;
  void ScheduleCloseSessionEditors(SessionUID session,
                                   FilePageUID kept) override;
  ISession *GetActiveSession() const override;
  std::vector<ISession *> GetAllSessions() const override;
  ISession *FindSessionByUID(SessionUID uid) const override;
  std::optional<wxString> GetSelectedText() const override;
};
