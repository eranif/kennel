#include "app/EditMenu.hpp"

#include "app/Editor.h"
#include "app/FilePage.hpp"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/Globals.hpp"
#include "core/IManager.h"
#include "core/Logger.h"

#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/xrc/xmlres.h>

EditMenu::EditMenu(wxFrame *frame) : m_frame{frame} {}

EditMenu::~EditMenu() {
  // Not in the bar: nobody else owns it.
  if (!m_inBar) {
    wxDELETE(m_menu);
  }
}

void EditMenu::AddTo(wxMenuBar *menuBar) {
  m_menuBar = menuBar;
  m_position = menuBar->GetMenuCount();
  m_menu = new wxMenu();
  wxMenu *menu = m_menu;
  menu->Append(XRCID("edit-close-editor"), _("Close Editor\tCtrl+W"),
               _("Close the file that is showing"));
  menu->AppendSeparator();
  menu->Append(XRCID("edit-reload-file"), _("Reload File\tCtrl+R"),
               _("Load the file that is showing again"));
  menu->AppendSeparator();
  menu->Append(XRCID("edit-undo"), _("Undo\tCtrl+Z"));
  menu->Append(XRCID("edit-redo"), _("Redo\tCtrl+Y"));
  menu->AppendSeparator();
  menu->Append(XRCID("edit-copy"), _("Copy\tCtrl+C"));
  menu->Append(XRCID("edit-paste"), _("Paste\tCtrl+V"));
  menu->Append(XRCID("edit-select-all"), _("Select All\tCtrl+A"));
  menu->Append(XRCID("edit-delete-line"), _("Delete Line\tCtrl+L"));
  menu->Append(XRCID("edit-duplicate-line"), _("Duplicate Line\tCtrl+D"));

  // "RawCtrl" is the Ctrl key on every system (not Command on macOS).
  menu->AppendSeparator();
  auto *bookmarks = new wxMenu();
  bookmarks->Append(XRCID("edit-bookmark-toggle"),
                    _("Toggle Bookmark\tCtrl+F2"));
  bookmarks->Append(XRCID("edit-bookmark-next"), _("Next Bookmark\tF2"));
  bookmarks->Append(XRCID("edit-bookmark-previous"),
                    _("Previous Bookmark\tShift+F2"));
  bookmarks->Append(XRCID("edit-bookmark-clear"),
                    _("Clear All\tCtrl+Shift+F2"));
  menu->AppendSubMenu(bookmarks, _("Bookmarks"));

  for (const char *name :
       {"edit-close-editor", "edit-reload-file", "edit-undo", "edit-redo",
        "edit-copy", "edit-paste", "edit-select-all", "edit-delete-line",
        "edit-duplicate-line", "edit-bookmark-toggle", "edit-bookmark-next",
        "edit-bookmark-previous", "edit-bookmark-clear"}) {
    m_frame->Bind(wxEVT_MENU, &EditMenu::OnAction, this, XRCID(name));
    m_frame->Bind(wxEVT_UPDATE_UI, &EditMenu::OnActionUI, this, XRCID(name));
  }

  menu->AppendSeparator();
  menu->AppendCheckItem(XRCID("edit-wrap-lines"), _("Wrap Lines"));
  menu->AppendCheckItem(XRCID("edit-line-numbers"), _("Show Line Numbers"));
  menu->AppendCheckItem(XRCID("edit-highlight-word"), _("Highlight Word"));
  menu->AppendCheckItem(XRCID("edit-highlight-braces"), _("Highlight Braces"));
  menu->AppendCheckItem(XRCID("edit-highlight-indent"),
                        _("Highlight Indent Lines"));
  for (const char *name :
       {"edit-wrap-lines", "edit-line-numbers", "edit-highlight-word",
        "edit-highlight-braces", "edit-highlight-indent"}) {
    m_frame->Bind(wxEVT_MENU, &EditMenu::OnOption, this, XRCID(name));
    m_frame->Bind(wxEVT_UPDATE_UI, &EditMenu::OnOptionUI, this, XRCID(name));
  }

  // No file is showing yet: the menu stays out of the bar until one is.
  m_frame->Bind(wxEVT_IDLE, &EditMenu::OnIdle, this);
}

void EditMenu::OnIdle(wxIdleEvent &event) {
  event.Skip();
  const bool wanted = GetActiveEditor() != nullptr;
  if (wanted == m_inBar) {
    return;
  }
  if (wanted) {
    m_menuBar->Insert(m_position, m_menu, _("&Edit"));
  } else {
    m_menuBar->Remove(m_position);
  }
  m_inBar = wanted;
}

IEditor *EditMenu::GetActiveEditor() const {
  IManager *manager = GetKennelManager();
  return manager ? manager->GetActiveEditor() : nullptr;
}

std::optional<EditMenu::Action> EditMenu::FindActionFromId(int id) {
  if (id == XRCID("edit-close-editor")) {
    return Action::kClose;
  }
  if (id == XRCID("edit-reload-file")) {
    return Action::kReload;
  }
  if (id == XRCID("edit-undo")) {
    return Action::kUndo;
  }
  if (id == XRCID("edit-redo")) {
    return Action::kRedo;
  }
  if (id == XRCID("edit-copy")) {
    return Action::kCopy;
  }
  if (id == XRCID("edit-paste")) {
    return Action::kPaste;
  }
  if (id == XRCID("edit-select-all")) {
    return Action::kSelectAll;
  }
  if (id == XRCID("edit-delete-line")) {
    return Action::kDeleteLine;
  }
  if (id == XRCID("edit-duplicate-line")) {
    return Action::kDuplicateLine;
  }
  if (id == XRCID("edit-bookmark-toggle")) {
    return Action::kToggleBookmark;
  }
  if (id == XRCID("edit-bookmark-next")) {
    return Action::kNextBookmark;
  }
  if (id == XRCID("edit-bookmark-previous")) {
    return Action::kPreviousBookmark;
  }
  if (id == XRCID("edit-bookmark-clear")) {
    return Action::kClearBookmarks;
  }
  return std::nullopt;
}

bool EditMenu::CanDo(Action action) const {
  const IEditor *editor = GetActiveEditor();
  if (editor == nullptr) {
    return false;
  }
  if (action == Action::kReload || action == Action::kClose) {
    return true;
  }
  // The rest only while the editor has the focus: the text boxes of the page
  // (the search bar) keep Ctrl+C, Ctrl+V...
  if (!editor->EditorHasFocus()) {
    return false;
  }
  switch (action) {
  case Action::kUndo:
    return editor->CanUndo();
  case Action::kRedo:
    return editor->CanRedo();
  case Action::kNextBookmark:
  case Action::kPreviousBookmark:
  case Action::kClearBookmarks:
    return editor->HasBookmarks();
  default:
    return true;
  }
}

void EditMenu::Do(Action action) {
  IEditor *editor = GetActiveEditor();
  if (editor == nullptr) {
    return;
  }
  switch (action) {
  case Action::kClose:
    // After this event: the page is destroyed, and it may ask a question.
    GetKennelManager()->ScheduleEditorClose(editor->GetEditorUID());
    break;
  case Action::kReload:
    editor->Reload();
    break;
  case Action::kUndo:
    editor->Undo();
    break;
  case Action::kRedo:
    editor->Redo();
    break;
  case Action::kCopy:
    editor->Copy();
    break;
  case Action::kPaste:
    editor->Paste();
    break;
  case Action::kSelectAll:
    editor->SelectAll();
    break;
  case Action::kDeleteLine:
    editor->DeleteLine();
    break;
  case Action::kDuplicateLine:
    editor->DuplicateLine();
    break;
  case Action::kToggleBookmark:
    editor->ToggleBookmark();
    break;
  case Action::kNextBookmark:
    editor->GotoBookmark(/*forward=*/true);
    break;
  case Action::kPreviousBookmark:
    editor->GotoBookmark(/*forward=*/false);
    break;
  case Action::kClearBookmarks:
    editor->ClearBookmarks();
    break;
  }
}

void EditMenu::OnAction(wxCommandEvent &event) {
  if (auto action = FindActionFromId(event.GetId())) {
    Do(*action);
  }
}

void EditMenu::OnActionUI(wxUpdateUIEvent &event) {
  const auto action = FindActionFromId(event.GetId());
  event.Enable(action.has_value() && CanDo(*action));
}

void EditMenu::OnOption(wxCommandEvent &event) {
  auto &prefs = AppManager::Get().GetPrefs();
  const int id = event.GetId();
  if (id == XRCID("edit-wrap-lines")) {
    prefs.wrapLines = !prefs.wrapLines;
    // The file pages follow, and so does the Wrap Lines tool of their toolbar.
    EventNotifier::Get()->AddPendingEvent(
        wxCommandEvent(wxEVT_WRAP_LINES_CHANGED));
  } else {
    if (id == XRCID("edit-highlight-word")) {
      prefs.highlightWord = !prefs.highlightWord;
    } else if (id == XRCID("edit-line-numbers")) {
      prefs.showLineNumbers = !prefs.showLineNumbers;
    } else if (id == XRCID("edit-highlight-braces")) {
      prefs.highlightBraces = !prefs.highlightBraces;
    } else {
      prefs.highlightIndentLines = !prefs.highlightIndentLines;
    }
    EventNotifier::Get()->AddPendingEvent(
        wxCommandEvent(wxEVT_EDITOR_OPTIONS_CHANGED));
  }
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the editor option: " << st.message();
  }
}

void EditMenu::OnOptionUI(wxUpdateUIEvent &event) {
  const auto &prefs = AppManager::Get().GetPrefs();
  const int id = event.GetId();
  if (id == XRCID("edit-wrap-lines")) {
    event.Check(prefs.wrapLines);
  } else if (id == XRCID("edit-highlight-word")) {
    event.Check(prefs.highlightWord);
  } else if (id == XRCID("edit-line-numbers")) {
    event.Check(prefs.showLineNumbers);
  } else if (id == XRCID("edit-highlight-braces")) {
    event.Check(prefs.highlightBraces);
  } else {
    event.Check(prefs.highlightIndentLines);
  }
}
