#pragma once

#include "core/Config.h"

#include <optional>
#include <vector>
#include <wx/string.h>

namespace session_page {

bool LooksLikeTextFile(const wxString &path);
wxString ResolveLocalFile(const std::optional<AgentDef> &agent, wxString text,
                          std::vector<wxString> baseDirs, bool *foreignShell);
wxString JoinHeader(wxString head, wxString title, const wxString &dir);

} // namespace session_page
