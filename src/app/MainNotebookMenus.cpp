// The context menus of the notebook: they ask for a menu for a page (a session
// or a file), or for empty space. The commands of a
// group are in the menu of each of its sessions (AppendGroupMenu()).
#include "app/MainNotebook.hpp"
#include "core/AppManager.h"

#include "app/FilePage.hpp"
#include "app/PageNames.h"
#include "app/SessionPage.hpp"
#include "core/Helpers.h"

#include <wx/menu.h>
#include <wx/textdlg.h>
#include <wx/xrc/xmlres.h>

namespace {
// The entries of the Tab Position menu (the same as Settings).
struct TabPlace {
  const char *id;
  const char *label;
  wxDirection direction;
};
const TabPlace kTabPlaces[] = {
    {"tab-position-top", "Top", wxTOP},
    {"tab-position-bottom", "Bottom", wxBOTTOM},
    {"tab-position-left", "Left", wxLEFT},
    {"tab-position-right", "Right", wxRIGHT},
};

// The entries of the Tab Height menu (the same as Settings).
struct TabHeightEntry {
  const char *id;
  const char *label;
  TabHeight height;
};
const TabHeightEntry kTabHeights[] = {
    {"tab-height-short", "Short", TabHeight::Short},
    {"tab-height-small", "Small", TabHeight::Small},
    {"tab-height-medium", "Medium", TabHeight::Medium},
    {"tab-height-tall", "Tall", TabHeight::Tall},
};
} // namespace

void MainNotebook::ShowPageMenu(wxWindow *page, wxWindow *on,
                                const wxPoint &position) {
  // A file has no tab in the top bar: the menu of its tab is the host's.
  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    ShowSessionMenu(session, on, position);
  }
}

void MainNotebook::ShowSessionMenu(SessionPage *page, wxWindow *on,
                                   const wxPoint &position) {
  CHECK_NOT_NULL_RETURN(page);
  wxMenu menu;
  AppendCloseItem(menu, page->GetSession().GetRef());
  menu.AppendSeparator();
  if (page->IsPlainTerminal()) {
    AppendTerminalItems(menu, page);
  } else {
    AppendAgentItems(menu, page);
  }
  AppendTmuxItems(menu, page);
  // Also here: with many tabs, the bar has no empty space for its own menu.
  AppendTabLayoutItems(menu);
  on->PopupMenu(&menu, position);
}

void MainNotebook::AppendCloseItem(wxMenu &menu, const SessionRef &ref) {
  menu.Append(XRCID("session-group-close-session"), _("Close"),
              _("Close Session"));
  menu.Bind(
      wxEVT_MENU,
      [ref, this](wxCommandEvent &) {
        // Deferred: see RemovePage. Like the close button of the tab: an agent
        // session offers to archive (a terminal just closes).
        CallAfter(&MainNotebook::CloseOrArchiveSession, ref);
      },
      XRCID("session-group-close-session"));
}

void MainNotebook::AppendTerminalItems(wxMenu &menu, SessionPage *page) {
  menu.Append(XRCID("rename-terminal"), _("Rename Terminal"),
              _("Rename Terminal"));
  menu.Bind(
      wxEVT_MENU, [page, this](wxCommandEvent &) { RenameSession(page); },
      XRCID("rename-terminal"));
  menu.AppendSeparator();
  menu.Append(wxID_ADD, _("New Terminal..."));
  menu.Bind(
      wxEVT_MENU, [this](wxCommandEvent &) { StartTerminal(); }, wxID_ADD);
}

void MainNotebook::AppendAgentItems(wxMenu &menu, SessionPage *page) {
  menu.Append(XRCID("rename-session"), _("Rename..."), _("Rename Session"));
  menu.Bind(
      wxEVT_MENU, [page, this](wxCommandEvent &) { RenameSession(page); },
      XRCID("rename-session"));
  AppendDuplicateItems(menu, page);
  AppendArchiveItem(menu, page->GetSession().GetRef());
  menu.AppendSeparator();
  menu.AppendSubMenu(CreateMoveToGroupMenu(page->GetSession()),
                     _("Move To Group"));
  AppendGroupMenu(menu, page->GetSession().groupName);
}

void MainNotebook::AppendDuplicateItems(wxMenu &menu, SessionPage *page) {
  menu.Append(XRCID("duplicate-session"), _("Duplicate..."),
              _("Duplicate Session"));
  menu.Bind(
      wxEVT_MENU, [page, this](wxCommandEvent &) { DuplicateSession(page); },
      XRCID("duplicate-session"));
  // The agent writes a summary of this session first: only while it waits
  // for the user (see SessionPage::CanStartHandoff()).
  menu.Append(XRCID("duplicate-session-summary"),
              _("Duplicate with Summary..."),
              _("Duplicate the session, and start the new one with a summary "
                "of this one"));
  menu.Enable(XRCID("duplicate-session-summary"), page->CanStartHandoff());
  // The dialog opens when the summary is there (OnSessionSummaryReady()).
  menu.Bind(
      wxEVT_MENU, [page](wxCommandEvent &) { page->StartHandoff(); },
      XRCID("duplicate-session-summary"));
}

void MainNotebook::AppendArchiveItem(wxMenu &menu, const SessionRef &ref) {
  menu.Append(XRCID("archive-session"), _("Archive"),
              _("Close the session and keep it in the archive"));
  menu.Bind(
      wxEVT_MENU,
      [ref, this](wxCommandEvent &) {
        // Deferred: see RemovePage.
        CallAfter(&MainNotebook::ArchiveSession, ref);
      },
      XRCID("archive-session"));
}

wxMenu *MainNotebook::CreateMoveToGroupMenu(const Session &session) {
  const SessionRef ref = session.GetRef();
  auto *moveMenu = new wxMenu;
  bool hasOthers = false;
  for (const wxString &groupName : GetGroupNames()) {
    if (groupName != session.groupName) {
      AppendMoveToGroupItem(*moveMenu, ref, groupName);
      hasOthers = true;
    }
  }
  if (hasOthers) {
    moveMenu->AppendSeparator();
  }
  AppendNewGroupItem(*moveMenu, ref, session.groupName);
  return moveMenu;
}

void MainNotebook::AppendMoveToGroupItem(wxMenu &menu, const SessionRef &ref,
                                         const wxString &groupName) {
  const int id =
      wxXmlResource::GetXRCID(wxString::Format("move-to-group-%s", groupName));
  menu.Append(id, groupName,
              wxString::Format(_("Move to group: %s"), groupName));
  menu.Bind(
      wxEVT_MENU,
      [groupName, ref, this](wxCommandEvent &) {
        // Deferred: see RemovePage.
        CallAfter(
            [this, ref, groupName] { MoveSessionToGroup(ref, groupName); });
      },
      id);
}

void MainNotebook::AppendNewGroupItem(wxMenu &menu, const SessionRef &ref,
                                      const wxString &currentGroupName) {
  menu.Append(XRCID("create-new-group"), _("New Group..."));
  menu.Bind(
      wxEVT_MENU,
      [ref, currentGroupName, this](wxCommandEvent &) {
        wxString newGroup = ::wxGetTextFromUser(_("New Group Name"), "Kennel",
                                                wxEmptyString, this);
        if (newGroup.empty() || newGroup == currentGroupName)
          return;
        // Deferred: see RemovePage.
        CallAfter([this, ref, newGroup] { MoveSessionToGroup(ref, newGroup); });
      },
      XRCID("create-new-group"));
}

void MainNotebook::AppendTmuxItems(wxMenu &menu, SessionPage *page) {
  if (!page->GetSession().IsTmuxSession()) {
    return;
  }
  const SessionRef ref = page->GetSession().GetRef();
  menu.AppendSeparator();
  menu.Append(XRCID("tmux-kill"), _("Kill tmux session and close"),
              _("End the tmux session and close the tab"));
  menu.Bind(
      wxEVT_MENU,
      [ref, this](wxCommandEvent &) {
        // Deferred: see RemovePage. No question about archiving: the tmux
        // session is ended, so there is nothing to keep. The files first: the
        // user may say Cancel, and tmux stays.
        CallAfter([this, ref] { StopAndCloseSession(ref); });
      },
      XRCID("tmux-kill"));
}

void MainNotebook::AppendGroupMenu(wxMenu &menu, const wxString &groupName) {
  if (!IsSessionGroupName(groupName)) {
    return;
  }

  auto *groupMenu = new wxMenu;
  groupMenu->Append(XRCID("group-start-agent"), _("Start Agent..."));
  groupMenu->AppendSeparator();
  groupMenu->Append(XRCID("rename-group"), _("Rename Group..."));
  groupMenu->AppendSeparator();
  groupMenu->Append(XRCID("close-group"), _("Close Group"));
  groupMenu->AppendSeparator();
  groupMenu->Append(XRCID("refresh-sessions"), _("Refresh Group"));

  // The "Default" group must always exist and cannot be renamed.
  if (groupName == kDefaultGroupName) {
    groupMenu->Enable(XRCID("rename-group"), false);
  }

  // A group is only its name: the sessions that share it.
  groupMenu->Bind(
      wxEVT_MENU,
      [groupName, this](wxCommandEvent &) {
        StartAgent(wxEmptyString, groupName);
      },
      XRCID("group-start-agent"));
  groupMenu->Bind(
      wxEVT_MENU,
      [groupName, this](wxCommandEvent &) { RenameGroup(groupName); },
      XRCID("rename-group"));
  groupMenu->Bind(
      wxEVT_MENU,
      [groupName, this](wxCommandEvent &) {
        CallAfter(&MainNotebook::DeleteGroupByName, groupName);
      },
      XRCID("close-group"));
  groupMenu->Bind(
      wxEVT_MENU,
      [groupName, this](wxCommandEvent &) { RefreshGroup(groupName); },
      XRCID("refresh-sessions"));
  menu.AppendSeparator();
  // The name is escaped: an "&" in it is not a mnemonic.
  wxString escaped = groupName;
  escaped.Replace("&", "&&");
  menu.AppendSubMenu(groupMenu, wxString::Format(_("Group \"%s\""), escaped));
}

void MainNotebook::ShowBackgroundMenu(wxWindow *on, const wxPoint &position) {
  wxMenu menu;
  menu.Append(wxID_ADD, _("Start Agent..."));
  menu.Append(XRCID("start-terminal"), _("New Terminal..."));
  menu.Bind(wxEVT_MENU, [this](wxCommandEvent &) { StartAgent(); }, wxID_ADD);
  menu.Bind(
      wxEVT_MENU, [this](wxCommandEvent &) { StartTerminal(); },
      XRCID("start-terminal"));
  AppendTabLayoutItems(menu);
  on->PopupMenu(&menu, position);
}

void MainNotebook::AppendTabLayoutItems(wxMenu &menu) {
  menu.AppendSeparator();
  if (m_book->SupportsTabGroups()) {
    AppendTabGroupsItems(menu);
  }

  if (HasTabPositionChoice() || m_book->SupportsTabHeight()) {
    menu.AppendSeparator();
  }

  if (HasTabPositionChoice()) {
    menu.AppendSubMenu(CreateTabPositionMenu(), _("Tab Position"));
  }
  if (m_book->SupportsTabHeight()) {
    menu.AppendSubMenu(CreateTabHeightMenu(), _("Tab Height"));
  }
}

void MainNotebook::AppendTabGroupsItems(wxMenu &menu) {
  menu.Append(XRCID("collapse-all-groups"), _("Collapse All Groups"));
  menu.Enable(XRCID("collapse-all-groups"), m_book->CanCollapseAnyGroup());
  menu.Bind(
      wxEVT_MENU,
      [this](wxCommandEvent &) { m_book->SetAllGroupsCollapsed(true); },
      XRCID("collapse-all-groups"));
  menu.Append(XRCID("expand-all-groups"), _("Expand All Groups"));
  menu.Enable(XRCID("expand-all-groups"), m_book->CanExpandAnyGroup());
  menu.Bind(
      wxEVT_MENU,
      [this](wxCommandEvent &) { m_book->SetAllGroupsCollapsed(false); },
      XRCID("expand-all-groups"));
  menu.AppendCheckItem(XRCID("group-tabs"), _("Group Tabs by Session Group"))
      ->Check(AppManager::Get().GetPrefs().groupTabs);
  menu.Bind(
      wxEVT_MENU, [this](wxCommandEvent &) { ToggleGroupTabs(); },
      XRCID("group-tabs"));
}

bool MainNotebook::HasTabPositionChoice() const {
  int supported = 0;
  for (const TabPlace &place : kTabPlaces) {
    supported += m_book->SupportsTabPosition(place.direction) ? 1 : 0;
  }
  return supported > 1;
}

wxMenu *MainNotebook::CreateTabPositionMenu() {
  auto *placeMenu = new wxMenu;
  const wxDirection saved = AppManager::Get().GetPrefs().tabPosition;
  const wxDirection current =
      m_book->SupportsTabPosition(saved) ? saved : wxLEFT;
  for (const TabPlace &place : kTabPlaces) {
    if (!m_book->SupportsTabPosition(place.direction)) {
      continue;
    }
    placeMenu->AppendRadioItem(XRCID(place.id), wxGetTranslation(place.label))
        ->Check(place.direction == current);
    placeMenu->Bind(
        wxEVT_MENU,
        [this, direction = place.direction](wxCommandEvent &) {
          SetTabPosition(direction);
        },
        XRCID(place.id));
  }
  return placeMenu;
}

wxMenu *MainNotebook::CreateTabHeightMenu() {
  auto *heightMenu = new wxMenu;
  const TabHeight current = AppManager::Get().GetPrefs().tabHeight;
  for (const TabHeightEntry &entry : kTabHeights) {
    heightMenu->AppendRadioItem(XRCID(entry.id), wxGetTranslation(entry.label))
        ->Check(entry.height == current);
    heightMenu->Bind(
        wxEVT_MENU,
        [this, height = entry.height](wxCommandEvent &) {
          SetTabHeight(height);
        },
        XRCID(entry.id));
  }
  return heightMenu;
}
