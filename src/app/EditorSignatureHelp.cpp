#include "app/EditorSignatureHelp.hpp"

#include "app/SignatureHelpPopup.hpp"
#include "core/EventNotifier.hpp"
#include "core/Logger.h"
#include "core/lsp/LspManager.h"

namespace {
// How long the caret rests before the server is asked again, in ms.
constexpr int kRefreshPauseMs = 100;
} // namespace

EditorSignatureHelp::EditorSignatureHelp(IEditor *editor,
                                         wxStyledTextCtrl *ctrl)
    : m_editor{editor}, m_ctrl{ctrl}, m_refreshTimer{this} {
  m_popup = new SignatureHelpPopup(m_ctrl);
  m_ctrl->Bind(wxEVT_STC_CHARADDED, &EditorSignatureHelp::OnCharAdded, this);
  m_ctrl->Bind(wxEVT_KEY_DOWN, &EditorSignatureHelp::OnKeyDown, this);
  m_ctrl->Bind(wxEVT_STC_UPDATEUI, &EditorSignatureHelp::OnUpdateUI, this);
  m_ctrl->Bind(wxEVT_KILL_FOCUS, &EditorSignatureHelp::OnKillFocus, this);
  Bind(wxEVT_TIMER, &EditorSignatureHelp::OnRefreshTimer, this);
  EventNotifier::Get()->Bind(wxEVT_LSP_SIGNATURE_HELP,
                             &EditorSignatureHelp::OnSignatureHelp, this);
}

EditorSignatureHelp::~EditorSignatureHelp() {
  m_refreshTimer.Stop();
  EventNotifier::Get()->Unbind(wxEVT_LSP_SIGNATURE_HELP,
                               &EditorSignatureHelp::OnSignatureHelp, this);
  m_popup->Destroy();
}

void EditorSignatureHelp::OnCharAdded(wxStyledTextEvent &event) {
  event.Skip();
  const wxChar ch = static_cast<wxChar>(event.GetKey());
  const LspSignatureTriggers triggers =
      LspManager::Get().GetSignatureTriggers(*m_editor);
  if (triggers.open.Find(ch) != wxNOT_FOUND ||
      (m_popup->IsShown() && triggers.update.Find(ch) != wxNOT_FOUND)) {
    m_refreshTimer.Stop();
    Request(LspSignatureTriggerKind::kTriggerCharacter, wxString(ch));
  }
}

void EditorSignatureHelp::OnKeyDown(wxKeyEvent &event) {
  if (event.GetKeyCode() == WXK_SPACE &&
      event.GetModifiers() == (wxMOD_RAW_CONTROL | wxMOD_SHIFT)) {
    Request(LspSignatureTriggerKind::kInvoked);
    return;
  }
  if (m_popup->IsShown() && HandlePopupKey(event)) {
    return; // Not for the text
  }
  if (event.GetKeyCode() == WXK_ESCAPE) {
    Close(); // A request or a refresh that waits; Esc goes on
  }
  event.Skip();
}

bool EditorSignatureHelp::HandlePopupKey(const wxKeyEvent &event) {
  if (event.GetModifiers() != wxMOD_NONE) {
    return false;
  }
  const int code = event.GetKeyCode();
  if (code == WXK_ESCAPE) {
    Close();
    return true;
  }
  // With one signature, Up and Down move the caret.
  if (!m_popup->HasOverloads() || (code != WXK_UP && code != WXK_DOWN)) {
    return false;
  }
  m_popup->MoveSelection(code == WXK_UP ? -1 : 1);
  ShowPopup();
  return true;
}

void EditorSignatureHelp::OnUpdateUI(wxStyledTextEvent &event) {
  event.Skip();
  const bool scrolled = (event.GetUpdated() &
                         (wxSTC_UPDATE_V_SCROLL | wxSTC_UPDATE_H_SCROLL)) != 0;
  if (scrolled && IsViewMoved()) {
    Close(); // Also a request or a refresh that waits
  } else if (m_popup->IsShown() && IsStale()) {
    m_refreshTimer.StartOnce(kRefreshPauseMs);
  }
}

bool EditorSignatureHelp::IsViewMoved() const {
  return m_ctrl->GetFirstVisibleLine() != m_requestFirstLine ||
         m_ctrl->GetXOffset() != m_requestXOffset;
}

bool EditorSignatureHelp::IsInView(const wxPoint &point) const {
  int left = 0; // The margins are not the text
  for (int margin = 0; margin < m_ctrl->GetMarginCount(); ++margin) {
    left += m_ctrl->GetMarginWidth(margin);
  }
  return point.x >= left && m_ctrl->GetClientRect().Contains(point);
}

void EditorSignatureHelp::OnKillFocus(wxFocusEvent &event) {
  event.Skip();
  // A click in the popup gives it the focus: the editor takes it back.
  for (wxWindow *win = event.GetWindow(); win != nullptr;
       win = win->GetParent()) {
    if (win == m_popup) {
      m_ctrl->CallAfter([ctrl = m_ctrl] { ctrl->SetFocus(); });
      return;
    }
  }
  Close();
}

void EditorSignatureHelp::OnRefreshTimer(wxTimerEvent &) {
  if (m_ctrl->HasFocus()) {
    Request(LspSignatureTriggerKind::kContentChange);
  }
}

void EditorSignatureHelp::Request(LspSignatureTriggerKind kind,
                                  const wxString &character) {
  const int pos = m_ctrl->GetCurrentPos();
  const int line = m_ctrl->LineFromPosition(pos);
  // The position of the server: the line from 0, and the bytes of the line.
  const auto requestId = LspManager::Get().GetSignatureHelpFor(
      m_editor, line, pos - m_ctrl->PositionFromLine(line),
      BuildContext(kind, character));
  if (!requestId) {
    Close(); // No server: what shows cannot be kept right
    return;
  }
  // A newer request replaces the one in flight: its answer is dropped.
  m_requestId = *requestId;
  RememberView(pos);
}

LspSignatureContext
EditorSignatureHelp::BuildContext(LspSignatureTriggerKind kind,
                                  const wxString &character) {
  // What the user asked for stays asked for until the popup shows, whatever
  // makes the next request: a server may answer only that (gopls, inside a
  // string).
  m_manualPending =
      !m_popup->IsShown() &&
      (m_manualPending || kind == LspSignatureTriggerKind::kInvoked);
  if (m_manualPending) {
    return {LspSignatureTriggerKind::kInvoked, wxEmptyString, false};
  }
  return {kind, character, m_popup->IsShown()};
}

void EditorSignatureHelp::RememberView(int pos) {
  m_requestPos = pos;
  m_requestChange = m_editor->GetChangeCounter();
  m_requestFirstLine = m_ctrl->GetFirstVisibleLine();
  m_requestXOffset = m_ctrl->GetXOffset();
}

bool EditorSignatureHelp::IsStale() const {
  return m_ctrl->GetCurrentPos() != m_requestPos ||
         m_editor->GetChangeCounter() != m_requestChange;
}

void EditorSignatureHelp::OnSignatureHelp(LspSignatureHelpEvent &event) {
  event.Skip();
  if (m_requestId == 0 || event.GetRequestId() != m_requestId) {
    return;
  }
  m_requestId = 0;
  if (!event.GetString().empty()) {
    KLOG_DEBUG() << "Signature help failed: " << event.GetString();
  }
  if (m_ctrl->HasFocus() && IsStale()) {
    // The user went on while the server worked: ask for where they are now.
    m_refreshTimer.StartOnce(kRefreshPauseMs);
  } else if (m_ctrl->HasFocus() && !event.GetSignatures().items.empty()) {
    m_popup->SetSignatures(event.GetSignatures());
    ShowPopup();
  } else {
    Close();
  }
}

void EditorSignatureHelp::ShowPopup() {
  const int pos = m_ctrl->GetCurrentPos();
  const int height = m_ctrl->TextHeight(m_ctrl->LineFromPosition(pos));
  const wxPoint caret = m_ctrl->PointFromPosition(pos);
  if (!IsInView(caret)) {
    Close();
    return;
  }
  m_popup->ShowAt({m_ctrl->ClientToScreen(caret), wxSize(1, height)});
}

void EditorSignatureHelp::Invoke() {
  Request(LspSignatureTriggerKind::kInvoked);
}

void EditorSignatureHelp::Close() {
  m_refreshTimer.Stop();
  m_requestId = 0;
  m_manualPending = false;
  if (m_popup->IsShown()) {
    m_popup->Hide();
  }
}
