#pragma once

#include "core/Status.h"
#include "core/lsp/LspEvent.h"

#include <cstddef>
#include <string>
#include <vector>
#include <wx/string.h>

// One signature of the function that is called at a place (a function with
// overloads has several). GUI-free.
struct LspSignature {
  // The whole signature, as the server writes it.
  wxString label;
  // Where the parameter of the caret is in `label`: from `parameterStart` up to
  // `parameterEnd`. The two are the same when there is none.
  size_t parameterStart{0};
  size_t parameterEnd{0};
};

// The answer of `textDocument/signatureHelp`.
struct LspSignatures {
  // None: the place is not inside a call.
  std::vector<LspSignature> items;
  // The one that the server says fits best (an index of `items`).
  int active{0};
};

// The characters that make the editor ask for the signature help.
struct LspSignatureTriggers {
  // They open it, and update it (`(`, `,`...).
  wxString open;
  // They only update a help that shows already.
  wxString update;
};

// Why the signature help is asked for (the SignatureHelpTriggerKind of the
// protocol).
enum class LspSignatureTriggerKind {
  kInvoked = 1,          // The user asked
  kTriggerCharacter = 2, // A trigger character was typed
  kContentChange = 3,    // The caret moved, or the text changed
};

// What the server is told about a request.
struct LspSignatureContext {
  LspSignatureTriggerKind kind{LspSignatureTriggerKind::kInvoked};
  // The character that was typed, for kTriggerCharacter; else empty.
  wxString character;
  // The help shows already.
  bool isRetrigger{false};
};

// The answer of LspClient::GetSignatureHelpFor(). GetRequestId() is the ID that
// the call gave. Sent at once (ProcessEvent). When the request failed there is
// no signature, and GetString() says why.
class LspSignatureHelpEvent : public LspEvent {
public:
  explicit LspSignatureHelpEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : LspEvent(type, id) {}
  LspSignatureHelpEvent(const LspSignatureHelpEvent &) = default;
  wxEvent *Clone() const override { return new LspSignatureHelpEvent(*this); }

  const LspSignatures &GetSignatures() const { return m_signatures; }
  void SetSignatures(const LspSignatures &signatures) {
    m_signatures = signatures;
  }

private:
  LspSignatures m_signatures;
};
wxDECLARE_EVENT(wxEVT_LSP_SIGNATURE_HELP, LspSignatureHelpEvent);

// Reads the answer of `textDocument/signatureHelp`, and what a server says of
// its signature help. GUI-free.
class LspSignatureHelp {
public:
  // What the client tells the server about signature help, as JSON text.
  std::string GetClientCapability() const;

  // `result` is the JSON of the `result` of the answer: nothing (null) or a
  // SignatureHelp. An error when it is neither.
  StatusOr<LspSignatures> GetSignatures(const std::string &result) const;

  // The `triggerCharacters` and the `retriggerCharacters` of the
  // `signatureHelpProvider` of `capabilities` (the JSON that the server
  // answered to `initialize`). Empty when the server has none.
  LspSignatureTriggers GetTriggers(const std::string &capabilities) const;
};
