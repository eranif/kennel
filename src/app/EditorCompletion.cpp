#include "app/EditorCompletion.hpp"

#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/Logger.h"
#include "core/lsp/LspManager.h"

#include <set>
#include <wx/wupdlock.h>

namespace {
// How long the user stops typing before the words are asked for, in ms.
constexpr int kTypingPauseMs = 100;
// A word this long (or longer) is completed when the user pauses in it.
constexpr int kMinWordLength = 3;
// The separators of the list of AutoCompShow(): between the items, and between
// an item and the number of its image. Neither is in a word.
constexpr char kItemSeparator = '\n';
constexpr char kTypeSeparator = '\t';
// The kinds of a CompletionItem of the protocol: 1 to 25.
constexpr int kKindCount = 25;
// The most rows the list shows at once.
constexpr int kVisibleRows = 8;
} // namespace

EditorCompletion::EditorCompletion(IEditor *editor, wxStyledTextCtrl *ctrl)
    : m_editor{editor}, m_ctrl{ctrl}, m_typingTimer{this} {
  m_ctrl->Bind(wxEVT_STC_CHARADDED, &EditorCompletion::OnCharAdded, this);
  m_ctrl->Bind(wxEVT_KEY_DOWN, &EditorCompletion::OnKeyDown, this);
  // The icons are made once: rasterizing them for each list is slow. A new
  // DPI needs them at another size.
  RegisterIcons();
  m_ctrl->Bind(wxEVT_DPI_CHANGED, &EditorCompletion::OnDpiChanged, this);
  Bind(wxEVT_TIMER, &EditorCompletion::OnTypingPause, this);
  EventNotifier::Get()->Bind(wxEVT_LSP_COMPLETION,
                             &EditorCompletion::OnCompletion, this);
}

EditorCompletion::~EditorCompletion() {
  m_typingTimer.Stop();
  EventNotifier::Get()->Unbind(wxEVT_LSP_COMPLETION,
                               &EditorCompletion::OnCompletion, this);
}

void EditorCompletion::Complete() {
  m_typingTimer.Stop();
  Request(wxEmptyString);
}

void EditorCompletion::OnDpiChanged(wxDPIChangedEvent &event) {
  event.Skip();
  RegisterIcons();
}

void EditorCompletion::OnKeyDown(wxKeyEvent &event) {
  // The Control key on every system: Cmd+Space opens Spotlight on macOS.
  if (event.GetKeyCode() == WXK_SPACE &&
      event.GetModifiers() == wxMOD_RAW_CONTROL) {
    Complete();
    return;
  }
  event.Skip();
}

void EditorCompletion::OnCharAdded(wxStyledTextEvent &event) {
  event.Skip();
  const wxChar ch = static_cast<wxChar>(event.GetKey());
  if (m_ctrl->AutoCompActive()) {
    return; // The list filters itself with what is typed
  }
  if (IsWordChar(ch)) {
    m_typingTimer.StartOnce(kTypingPauseMs);
  } else if (IsTrigger(ch)) {
    m_typingTimer.Stop();
    Request(wxString(ch));
  }
}

void EditorCompletion::OnTypingPause(wxTimerEvent &) {
  const int typed = m_ctrl->GetCurrentPos() - GetWordStart();
  if (typed >= kMinWordLength && !m_ctrl->AutoCompActive() &&
      m_ctrl->HasFocus()) {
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
  if (GetWordStart() != m_requestWordStart || !m_ctrl->HasFocus() ||
      event.GetItems().empty()) {
    return;
  }
  Show(event.GetItems());
}

void EditorCompletion::Show(const std::vector<LspCompletionItem> &items) {
  wxWindowUpdateLocker locker{m_ctrl};
  KLOG_DEBUG() << "Showing completion list for " << items.size() << " items";
  m_ctrl->AutoCompSetSeparator(kItemSeparator);
  m_ctrl->AutoCompSetTypeSeparator(kTypeSeparator);
  // In the order of the server, which knows best what fits.
  m_ctrl->AutoCompSetOrder(wxSTC_ORDER_CUSTOM);
  m_ctrl->AutoCompSetIgnoreCase(true);
  m_ctrl->AutoCompSetAutoHide(true);
  m_ctrl->AutoCompSetMaxHeight(kVisibleRows);
  m_ctrl->AutoCompShow(m_ctrl->GetCurrentPos() - GetWordStart(),
                       MakeList(items));
  KLOG_DEBUG() << "Done";
}

wxString
EditorCompletion::MakeList(const std::vector<LspCompletionItem> &items) const {
  // Overloads come once each: the text is what is put in the editor.
  std::set<wxString> seen;
  wxString list;
  for (const LspCompletionItem &item : items) {
    if (item.text.find_first_of("\n\t") != wxString::npos ||
        !seen.insert(item.text).second) {
      continue;
    }
    if (!list.empty()) {
      list << kItemSeparator;
    }
    list << item.text << kTypeSeparator << item.kind;
  }
  return list;
}

void EditorCompletion::RegisterIcons() {
  const auto &bitmaps = AppManager::Get().GetBitmaps();
  for (int kind = 1; kind <= kKindCount; ++kind) {
    LspCompletionItem item;
    item.kind = kind;
    const wxBitmapBundle &icon = bitmaps.Get(item.GetIconName(), false);
    if (icon.IsOk()) {
      m_ctrl->RegisterImage(kind, icon.GetBitmapFor(m_ctrl));
    }
  }
}
