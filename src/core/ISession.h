#pragma once

#include "core/Account.h"
#include "core/SessionUID.h"
#include "core/Workspace.h"

#include <wx/string.h>

// What the core classes know of a session: where it runs, and what it is
// called. The page of the session implements it, and the core never sees the
// page or its controls. GUI-free.
class ISession {
public:
  virtual ~ISession() = default;

  // Where the files of the session are: this machine, a WSL distribution or a
  // remote host. The m_rootDir of the account is the working directory of the
  // session.
  virtual Account GetAccount() const = 0;
  virtual wxString GetSessionName() const = 0;
  virtual wxString GetGroupName() const = 0;
  virtual wxString GetAgentName() const = 0;
  // A terminal with no agent.
  virtual bool IsPlainTerminal() const = 0;
  // Tells this session from every other one, for as long as it lives: it is
  // given when the session is made, goes up with each session and is never
  // used twice. IManager::FindSessionByUID() finds the sessions of the top bar;
  // a page of a bottom pane (a terminal that a session opens) has an ID too,
  // but is not found by it.
  virtual SessionUID GetSessionUID() const = 0;

  SessionRef GetSessionRef() const {
    return SessionRef{
        .groupName = GetGroupName(),
        .name = GetSessionName(),
        .agentName = GetAgentName(),
    };
  }

  // Return the selected text, or nullopt of no selection exist.
  virtual std::optional<wxString> GetSelectedText() const = 0;
};
