#pragma once

#include "core/lsp/LspDefinition.h"
#include "core/lsp/LspEvent.h"

#include <vector>

// The answer of LspClient::GetReferencesFor(): where the symbol is used.
// GetRequestId() is the ID that the call gave. Sent at once (ProcessEvent). No
// location at all means that the server found no use. When the request failed
// (the server answered with an error, or the answer could not be read) there is
// no location either, and GetString() says why. The locations are those of
// LspDefinition (a list of `Location`: the same answer as a definition with
// several places).
class LspReferencesEvent : public LspEvent {
public:
  explicit LspReferencesEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : LspEvent(type, id) {}
  LspReferencesEvent(const LspReferencesEvent &) = default;
  wxEvent *Clone() const override { return new LspReferencesEvent(*this); }

  const std::vector<LspLocation> &GetLocations() const { return m_locations; }
  void SetLocations(const std::vector<LspLocation> &locations) {
    m_locations = locations;
  }

private:
  std::vector<LspLocation> m_locations;
};
wxDECLARE_EVENT(wxEVT_LSP_REFERENCES, LspReferencesEvent);
