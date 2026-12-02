#include "FileBrowserDlg.hpp"
#include "app/ToolBarUtils.h"
#include "core/AppManager.h"
#include <wx/msgdlg.h>

#include "app/DataViewUtils.hpp"
#include <algorithm>
#include <wx/artprov.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/tokenzr.h>

#include <thread>

//===--------------------------------
// FileBrowserDlg
//===--------------------------------
FileBrowserDlg::FileBrowserDlg(wxWindow *parent,
                               std::unique_ptr<FileProvider> provider)
    : FileBrowserDlgBase(parent), m_provider{std::move(provider)} {
  SetTitleLabel();
  StyleFileList();
  if (m_provider->IsDirsOnly()) {
    // Hide the preview
    m_panelPreview->Hide();
  }
  BuildToolBar();
  CallAfter(&FileBrowserDlg::PopulateView, m_provider->GetCurrentWorkingDir());
  CenterOnParent();
  GetSizer()->Layout();
}

void FileBrowserDlg::SetTitleLabel() {
  wxString label;
  if (m_provider->IsDirsOnly()) {
    label << _("Choose a directory");
  } else {
    label << _("Choose a file");
  }
  label << wxString::Format(" (%s)", m_provider->GetName());
  SetLabel(label);
}

void FileBrowserDlg::StyleFileList() {
  if ((m_dvListCtrl->GetWindowStyleFlag() & wxDV_ROW_LINES) == 0) {
    return;
  }
  ApplyAlternateRowColour();
  // The system colours change with the theme of the application.
  m_dvListCtrl->Bind(wxEVT_SYS_COLOUR_CHANGED,
                     &FileBrowserDlg::OnSysColourChanged, this);
}

void FileBrowserDlg::ApplyAlternateRowColour() {
  const wxColour bg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
  const bool isDark = wxSystemSettings::GetAppearance().IsDark();
  m_dvListCtrl->SetAlternateRowColour(bg.ChangeLightness(isDark ? 105 : 95));
  m_dvListCtrl->Refresh();
}

void FileBrowserDlg::OnSysColourChanged(wxSysColourChangedEvent &event) {
  event.Skip();
  ApplyAlternateRowColour();
}

void FileBrowserDlg::BuildToolBar() {
  auto &bmps = AppManager::Get().GetBitmaps();
  toolbar::AddTool(m_auibar, wxID_UP, _("Up"), bmps.GetByAlias("up", false));
  toolbar::AddTool(m_auibar, wxID_HOME, _("Home"),
                   bmps.GetByAlias("home", false));
  m_auibar->Realize();
  Bind(wxEVT_TOOL, &FileBrowserDlg::OnUp, this, wxID_UP);
  Bind(wxEVT_TOOL, &FileBrowserDlg::OnHome, this, wxID_HOME);
}

FileBrowserDlg::~FileBrowserDlg() { m_alive->store(false); }

void FileBrowserDlg::PopulateView(const wxString &dir) {
  if (m_loading) {
    return; // The one that is going on is shown first
  }
  m_textCtrlCurrnentDir->SetValue(dir);
  m_loading = true;
  SetCursor(wxCursor(wxCURSOR_ARROWWAIT)); // Busy, but the dialog answers

  // A remote host is connected and asked on a thread of its own (ssh blocks for
  // seconds). The thread uses the provider (it has a copy) and nothing else of
  // the dialog; the result comes back to the UI thread.
  std::thread([this, alive = m_alive, provider = m_provider, dir] {
    const Status connected = provider->Connect();
    std::vector<FileProvider::File> files;
    if (connected.ok()) {
      files = provider->ListFiles(dir);
    }
    CallAfterIfAlive(alive,
                     [this, connected, files = std::move(files)]() mutable {
                       m_loading = false;
                       SetCursor(wxNullCursor);
                       if (!connected.ok()) {
                         // The listing that was shown stays.
                         ::wxMessageBox(connected.message(), "Kennel",
                                        wxICON_WARNING | wxOK, this);
                         return;
                       }
                       ShowListing(std::move(files));
                     });
  }).detach();
}

void FileBrowserDlg::ShowListing(std::vector<FileProvider::File> files) {
  std::sort(files.begin(), files.end(),
            [](const FileProvider::File &a, const FileProvider::File &b) {
              const bool aDir = a.type == FileProvider::FileType::kDir;
              const bool bDir = b.type == FileProvider::FileType::kDir;
              if (aDir != bDir) {
                return aDir; // dirs first
              }
              return a.path.CmpNoCase(b.path) < 0;
            });

  auto &bmps = AppManager::Get().GetBitmaps();
  const wxBitmapBundle &dirIcon = bmps.GetByAlias("folder", false);
  const wxBitmapBundle &fileIcon = bmps.GetByAlias("file", false);
  const wxBitmapBundle &svgIcon = bmps.GetByAlias("file-svg", false);

  m_dvListCtrl->DeleteAllItems();
  m_files.clear();
  m_displayNames.clear();
  m_typeAhead.clear(); // reset any in-progress search when the folder changes

  for (const auto &f : files) {
    // Apply the filter before updating the UI
    if (m_filterCallback && !m_filterCallback(f)) {
      continue;
    }

    wxString name = f.path.AfterLast(m_provider->GetPathSeparator());
    const wxBitmapBundle *img{&dirIcon};
    if (f.IsFile() && wxFileName(f.path).GetExt().Lower() == "svg") {
      img = &svgIcon;
    } else if (f.IsFile()) {
      img = &fileIcon;
    }

    wxDataViewIconText iconText(name, *img);
    wxVariant col0;
    col0 << iconText;

    wxString sizeStr;
    if (f.IsFile()) {
      if (f.size < 1024) {
        sizeStr = wxString::Format("%zu B", f.size);
      } else if (f.size < 1024 * 1024) {
        sizeStr =
            wxString::Format("%.1f KB", static_cast<double>(f.size) / 1024.0);
      } else {
        sizeStr = wxString::Format("%.1f MB", static_cast<double>(f.size) /
                                                  (1024.0 * 1024.0));
      }
    } else {
      sizeStr = "0";
    }

    wxVector<wxVariant> cols;
    cols.push_back(col0);
    cols.push_back(wxVariant(sizeStr));
    m_dvListCtrl->AppendItem(cols);
    m_files.insert({name, f});
    m_displayNames.push_back(name);
  }

  if (m_dvListCtrl->GetItemCount()) {
    m_dvListCtrl->SelectRow(0);
    CallAfter(&FileBrowserDlg::UpdateSelection, m_dvListCtrl->RowToItem(0));
  }
  dv::AutoSizeColumns(m_dvListCtrl);
  m_dvListCtrl->CallAfter(&wxDataViewListCtrl::SetFocus);
}

void FileBrowserDlg::OnActivated(wxDataViewEvent &event) {
  if (m_loading) {
    return; // The folder is being listed: the provider is not ours to change
  }
  UpdateSelection(event.GetItem());
  if (!m_selection) {
    return;
  }
  if (m_selection->type == FileProvider::FileType::kDir) {
    if (::wxGetKeyState(WXK_SHIFT)) {
      // Shift + ENTER
      CallAfter(&wxDialog::EndModal, wxID_OK);
      return;
    }
    m_provider->ChangeDir(m_selection->path);
    PopulateView(m_selection->path);
  } else {
    CallAfter(&wxDialog::EndModal, wxID_OK);
  }
}

void FileBrowserDlg::OnUp(wxCommandEvent &event) {
  if (m_loading) {
    return;
  }
  wxUnusedVar(event);
  m_provider->Up();
  PopulateView(m_provider->GetCurrentWorkingDir());
}

void FileBrowserDlg::OnHome(wxCommandEvent &event) {
  if (m_loading) {
    return;
  }
  wxUnusedVar(event);
  m_provider->ChangeDir(m_provider->GetHome());
  PopulateView(m_provider->GetCurrentWorkingDir());
}

void FileBrowserDlg::OnKeyDown(wxKeyEvent &event) {
  if (event.GetKeyCode() == WXK_BACK) {
    // While a type-ahead search is active, backspace edits the search term
    // instead of navigating up.
    if (!m_typeAhead.empty()) {
      m_typeAhead.RemoveLast();
      if (!m_typeAhead.empty()) {
        JumpToTypeAhead(m_typeAhead);
      }
      return;
    }
    wxCommandEvent dummy;
    OnUp(dummy);
    return;
  } else if (event.GetKeyCode() == WXK_ESCAPE) {
    // First ESC cancels an in-progress search; a second one closes the dialog.
    if (!m_typeAhead.empty()) {
      m_typeAhead.clear();
      return;
    }
    CallAfter(&wxDialog::EndModal, wxID_CANCEL);
    return;
  }

  // Type-ahead: printable characters jump to the matching row.
  const wxChar uc = event.GetUnicodeKey();
  if (uc != WXK_NONE && uc >= 32 && !event.HasModifiers()) {
    const wxLongLong now = ::wxGetLocalTimeMillis();
    if ((now - m_lastKeyTime).GetValue() > 800) {
      m_typeAhead.clear(); // idle gap -> start a fresh search
    }
    m_lastKeyTime = now;
    m_typeAhead << uc;
    JumpToTypeAhead(m_typeAhead);
    return;
  }

  event.Skip(); // let arrows / Enter reach the data-view
}

void FileBrowserDlg::JumpToTypeAhead(const wxString &prefix) {
  const wxString needle = prefix.Lower();
  for (size_t row = 0; row < m_displayNames.size(); ++row) {
    if (m_displayNames[row].Lower().StartsWith(needle)) {
      const int r = static_cast<int>(row);
      const wxDataViewItem item = m_dvListCtrl->RowToItem(r);
      m_dvListCtrl->SelectRow(r);
      m_dvListCtrl->EnsureVisible(item);
      UpdateSelection(item); // keep m_selection / Select button in sync
      break;
    }
  }
}

void FileBrowserDlg::UpdateSelection(const wxDataViewItem &item) {
  if (!item.IsOk()) {
    m_selection = {};
    return;
  }

  auto row = m_dvListCtrl->ItemToRow(item);
  wxVariant v;
  m_dvListCtrl->GetValue(v, row, 0);
  wxDataViewIconText iconText;
  iconText << v;
  const wxString fullname = iconText.GetText();
  if (!m_files.contains(fullname)) {
    return;
  }
  m_selection = m_files[fullname];
  m_textCtrlCurrnentDir->SetValue(m_selection->path);

  if (!m_provider->IsDirsOnly() && m_selection->path.Lower().EndsWith(".svg")) {
    auto bmp = wxBitmapBundle::FromSVGFile(m_selection->path, wxSize(64, 64));
    if (bmp.IsOk()) {
      m_staticBitmapPreview->SetBitmap(bmp);
    }
  }
}

void FileBrowserDlg::OnSelect(wxCommandEvent &event) {
  wxUnusedVar(event);
  CallAfter(&wxDialog::EndModal,
            m_selection.has_value() ? wxID_OK : wxID_CANCEL);
}

void FileBrowserDlg::OnSelectUI(wxUpdateUIEvent &event) {
  if (!m_selection.has_value()) {
    event.Enable(false);
    return;
  }

  if (!m_provider->IsDirsOnly()) {
    event.Enable(m_selection->IsFile());
    return;
  }
  event.Enable(true);
}

void FileBrowserDlg::OnSelectionChanged(wxDataViewEvent &event) {
  UpdateSelection(event.GetItem());
}
