#pragma once

#include "core/Status.h"
#include "core/lsp/LspEvent.h"

#include <string>
#include <vector>
#include <wx/string.h>

// A place in a file that a server named. GUI-free.
struct LspLocation {
  // The path on the machine of the server (in the notation of the account of
  // the editor that asked: a Linux path for WSL and for a remote host).
  wxString path;
  // From 1.
  int line{1};
  // From 1, in bytes (the positions of the server are in UTF-8 bytes).
  int column{1};
};

// The answer of LspClient::GetDefinitionFor(): where the symbol is defined.
// GetRequestId() is the ID that the call gave. Sent at once (ProcessEvent). No
// location at all means that the server did not find the definition. When the
// request failed (the server answered with an error, or the answer could not be
// read) there is no location either, and GetString() says why.
class LspDefinitionEvent : public LspEvent {
public:
  explicit LspDefinitionEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : LspEvent(type, id) {}
  LspDefinitionEvent(const LspDefinitionEvent &) = default;
  wxEvent *Clone() const override { return new LspDefinitionEvent(*this); }

  const std::vector<LspLocation> &GetLocations() const { return m_locations; }
  void SetLocations(const std::vector<LspLocation> &locations) {
    m_locations = locations;
  }

private:
  std::vector<LspLocation> m_locations;
};
wxDECLARE_EVENT(wxEVT_LSP_DEFINITION, LspDefinitionEvent);

// Reads the answer of `textDocument/definition`. GUI-free.
class LspDefinition {
public:
  // `result` is the JSON of the `result` of the answer: nothing (null), a
  // location, or a list of locations or of links to locations. An error when it
  // is not one of them.
  StatusOr<std::vector<LspLocation>>
  GetLocations(const std::string &result) const;
};
