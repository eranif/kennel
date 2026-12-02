#include "app/EditorCompletion.hpp"

#include "app/CompletionPopup.hpp"
#include "core/EventNotifier.hpp"
#include "core/Logger.h"
#include "core/lsp/LspManager.h"

#include <set>
#include <utility>

namespace {
// How long the user stops typing before the words are asked for, in ms.
constexpr int kTypingPauseMs = 100;
// A word this long (or longer) is completed when the user pauses in it.
constexpr int kMinWordLength = 3;
} // namespace

EditorCompletion::EditorCompletion(IEditor *editor, wxStyledTextCtrl *ctrl)
    : m_editor{editor}, m_ctrl{ctrl}, m_typingTimer{this} {
  m_popup = new CompletionPopup(m_ctrl);
  m_popup->Bind(wxEVT_COMPLETION_POPUP_CHOSEN, &EditorCompletion::OnChosen,
                this);
  m_ctrl->Bind(wxEVT_STC_CHARADDED, &EditorCompletion::OnCharAdded, this);
  m_ctrl->Bind(wxEVT_KEY_DOWN, &EditorCompletion::OnKeyDown, this);
  m_ctrl->Bind(wxEVT_STC_UPDATEUI, &EditorCompletion::OnUpdateUI, this);
  m_ctrl->Bind(wxEVT_KILL_FOCUS, &EditorCompletion::OnKillFocus, this);
  Bind(wxEVT_TIMER, &EditorCompletion::OnTypingPause, this);
  EventNotifier::Get()->Bind(wxEVT_LSP_COMPLETION,
                             &EditorCompletion::OnCompletion, this);
}

EditorCompletion::~EditorCompletion() {
  m_typingTimer.Stop();
  EventNotifier::Get()->Unbind(wxEVT_LSP_COMPLETION,
                               &EditorCompletion::OnCompletion, this);
  m_popup->Destroy();
}

void EditorCompletion::Complete() {
  m_typingTimer.Stop();
  Request(wxEmptyString);
}

bool EditorCompletion::IsShown() const { return m_popup->IsShown(); }

void EditorCompletion::OnKeyDown(wxKeyEvent &event) {
  // The Control key on every system: Cmd+Space opens Spotlight on macOS.
  if (event.GetKeyCode() == WXK_SPACE &&
      event.GetModifiers() == wxMOD_RAW_CONTROL) {
    Complete();
    return;
  }
  if (IsShown() && HandleListKey(event)) {
    return; // Not for the text
  }
  event.Skip();
}

bool EditorCompletion::HandleListKey(const wxKeyEvent &event) {
  if (event.HasModifiers()) {
    return false;
  }
  const int code = event.GetKeyCode();
  if (const int delta = GetListMove(code); delta != 0) {
    m_popup->MoveSelection(delta);
  } else if (code == WXK_RETURN || code == WXK_NUMPAD_ENTER ||
             code == WXK_TAB) {
    Accept();
  } else if (code == WXK_ESCAPE) {
    Close();
  } else {
    return false;
  }
  return true;
}

int EditorCompletion::GetListMove(int keyCode) const {
  switch (keyCode) {
  case WXK_UP:
    return -1;
  case WXK_DOWN:
    return 1;
  case WXK_PAGEUP:
    return -m_popup->GetPageSize();
  case WXK_PAGEDOWN:
    return m_popup->GetPageSize();
  default:
    return 0;
  }
}

void EditorCompletion::OnCharAdded(wxStyledTextEvent &event) {
  event.Skip();
  const wxChar ch = static_cast<wxChar>(event.GetKey());
  if (IsWordChar(ch)) {
    // An open list is filtered (OnUpdateUI()); else the user may pause.
    if (!IsShown()) {
      m_typingTimer.StartOnce(kTypingPauseMs);
    }
    return;
  }
  Close();
  if (IsTrigger(ch)) {
    m_typingTimer.Stop();
    Request(wxString(ch));
  }
}

void EditorCompletion::OnUpdateUI(wxStyledTextEvent &event) {
  event.Skip();
  if (!IsShown()) {
    return;
  }
  // A scroll moves the line away from the list; a caret that left the word
  // leaves the words that were asked for.
  if ((event.GetUpdated() & (wxSTC_UPDATE_V_SCROLL | wxSTC_UPDATE_H_SCROLL)) ||
      GetWordStart() != m_requestWordStart) {
    Close();
    return;
  }
  ShowMatches();
}

void EditorCompletion::OnKillFocus(wxFocusEvent &event) {
  event.Skip();
  if (!IsShown()) {
    return;
  }
  // A click in the list gives it the focus: the editor takes it back, so the
  // user goes on typing.
  for (wxWindow *win = event.GetWindow(); win != nullptr;
       win = win->GetParent()) {
    if (win == m_popup) {
      m_ctrl->CallAfter([ctrl = m_ctrl] { ctrl->SetFocus(); });
      return;
    }
  }
  Close();
}

void EditorCompletion::OnTypingPause(wxTimerEvent &) {
  const int typed = m_ctrl->GetCurrentPos() - GetWordStart();
  if (typed >= kMinWordLength && !IsShown() && m_ctrl->HasFocus()) {
    Request(wxEmptyString);
  }
}

bool EditorCompletion::IsWordChar(wxChar ch) const {
  return wxIsalnum(ch) || ch == '_';
}

bool EditorCompletion::IsTrigger(wxChar ch) const {
  return LspManager::Get().GetCompletionTriggers(*m_editor).Find(ch) !=
         wxNOT_FOUND;
}

int EditorCompletion::GetWordStart() const {
  return m_ctrl->WordStartPosition(m_ctrl->GetCurrentPos(), true);
}

void EditorCompletion::Request(const wxString &trigger) {
  if (!m_ctrl->IsEditable()) {
    return;
  }
  const int pos = m_ctrl->GetCurrentPos();
  const int line = m_ctrl->LineFromPosition(pos);
  // The position of the server: the line from 0, and the bytes of the line.
  const int character = pos - m_ctrl->PositionFromLine(line);
  const auto requestId =
      LspManager::Get().GetCompletionsFor(m_editor, line, character, trigger);
  // A newer request replaces the one in flight: its answer is dropped.
  m_requestId = requestId.value_or(0);
  m_requestWordStart = GetWordStart();
}

void EditorCompletion::OnCompletion(LspCompletionEvent &event) {
  event.Skip();
  if (m_requestId == 0 || event.GetRequestId() != m_requestId) {
    return;
  }
  m_requestId = 0;
  if (!event.GetString().empty()) {
    KLOG_DEBUG() << "Completion failed: " << event.GetString();
    return;
  }
  // The caret left the word that the words were asked for, or the user is
  // somewhere else now.
  if (GetWordStart() != m_requestWordStart || !m_ctrl->HasFocus()) {
    return;
  }
  m_items = event.GetItems();
  ShowMatches();
}

void EditorCompletion::ShowMatches() {
  const wxString typed =
      m_ctrl->GetTextRange(m_requestWordStart, m_ctrl->GetCurrentPos());
  const std::vector<LspCompletionItem> matches = GetMatches(typed);
  if (matches.empty()) {
    Close();
    return;
  }
  m_popup->SetItems(matches);
  if (!IsShown()) {
    m_popup->ShowAt(GetWordLineRect());
  }
}

std::vector<LspCompletionItem>
EditorCompletion::GetMatches(const wxString &typed) const {
  const wxString lower = typed.Lower();
  std::vector<LspCompletionItem> starting;
  std::vector<LspCompletionItem> holding;
  std::set<std::pair<wxString, wxString>> seen;
  for (const LspCompletionItem &item : m_items) {
    const wxString text = item.text.Lower();
    if (text.find(lower) == wxString::npos ||
        !seen.insert({item.text, item.detail}).second) {
      continue;
    }
    (text.StartsWith(lower) ? starting : holding).push_back(item);
  }
  starting.insert(starting.end(), holding.begin(), holding.end());
  return starting;
}

wxRect EditorCompletion::GetWordLineRect() const {
  const int line = m_ctrl->LineFromPosition(m_requestWordStart);
  const wxPoint where = m_ctrl->PointFromPosition(m_requestWordStart);
  return {m_ctrl->ClientToScreen(where), wxSize(1, m_ctrl->TextHeight(line))};
}

void EditorCompletion::OnChosen(wxCommandEvent &) {
  Accept();
  m_ctrl->SetFocus();
}

void EditorCompletion::Accept() {
  const LspCompletionItem *item = m_popup->GetSelectedItem();
  if (item == nullptr) {
    Close();
    return;
  }
  // The text replaces the word before the caret, as one undo step.
  const wxString text = item->text;
  m_ctrl->BeginUndoAction();
  m_ctrl->SetTargetRange(m_requestWordStart, m_ctrl->GetCurrentPos());
  const int length = m_ctrl->ReplaceTarget(text);
  m_ctrl->GotoPos(m_requestWordStart + length);
  m_ctrl->EndUndoAction();
  Close();
}

void EditorCompletion::Close() {
  m_items.clear();
  if (IsShown()) {
    m_popup->Hide();
  }
}
