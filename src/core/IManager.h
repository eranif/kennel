#pragma once

#include "core/IEditor.h"
#include "core/ISession.h"

#include <vector>

// What the core classes (the LspManager and its clients) can ask of the
// application, to reach what is live in it instead of keeping a copy: the
// editors that are open, and the sessions. The application implements it
// (KennelManager) and gives it to the core with SetKennelManager() (see
// Globals.hpp). GUI-free.
class IManager {
public:
  virtual ~IManager() = default;

  // The editor that the user works in, or null when the page that is showing is
  // not an editor.
  virtual IEditor *GetActiveEditor() const = 0;
  // Whether the focus is in the terminal pane below the page that is showing:
  // the keys are then the ones of the terminal.
  virtual bool IsTerminalPaneFocused() const = 0;
  // Every editor that is open.
  virtual std::vector<IEditor *> GetAllEditors() const = 0;
  // The editor with this ID (see IEditor::GetEditorUID()), or null when it is
  // not open.
  virtual IEditor *FindEditorByUID(FilePageUID uid) const = 0;
  // Closes the editor with this ID after the event that is being handled: the
  // editor is destroyed, and it may ask a question first (unsaved changes).
  // Nothing when it is not open any more.
  virtual void ScheduleEditorClose(FilePageUID uid) = 0;
  // Closes the editors of the session `session`, but for the editor `kept` (0:
  // none is kept), one after the other, after the event that is being handled:
  // each may ask about its unsaved changes, and the user can cancel.
  virtual void ScheduleCloseSessionEditors(SessionUID session,
                                           FilePageUID kept) = 0;

  // The session of the tab of the top bar that is showing, whichever of its
  // pages (the session or one of its files) is selected. When no tab is
  // selected, the first session. Null when there is no session.
  virtual ISession *GetActiveSession() const = 0;
  // Every session that is open, in the order of the pages of the top bar.
  virtual std::vector<ISession *> GetAllSessions() const = 0;
  // The session with this ID (see ISession::GetSessionUID()), or null when it
  // is not open.
  virtual ISession *FindSessionByUID(SessionUID uid) const = 0;

  // Return the selected text, regardless of its source (it can be from a
  // terminal, editor etc).
  virtual std::optional<wxString> GetSelectedText() const = 0;
};
