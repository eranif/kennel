#include "Bitmaps.h"
#include "app/AssetBootstrap.h"
#include "core/Logger.h"
#include "core/Shebang.h"
#include <wx/artprov.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/settings.h>

#ifdef __WXMSW__
constexpr int kToolIconSize = 24;
#elif defined(__WXGTK__)
constexpr int kToolIconSize = 32;
#else
constexpr int kToolIconSize = 24;
#endif

static const wxSize iconSize(kToolIconSize, kToolIconSize);
static const wxSize menuSize(16, 16);

Bitmaps::Bitmaps() {
  m_defaultToolBar = wxArtProvider::GetBitmapBundle(wxART_EXECUTABLE_FILE,
                                                    wxART_TOOLBAR, iconSize);
  m_defaultMenu = wxArtProvider::GetBitmapBundle(wxART_EXECUTABLE_FILE,
                                                 wxART_MENU, menuSize);
}

const wxBitmapBundle &Bitmaps::Get(const wxString &name,
                                   bool forToolBar) const {
  wxString fixedName = FixName(name);
  const BitmapsTable &table = forToolBar ? m_toolbarBitmaps : m_menuBitmaps;
  if (!table.contains(fixedName)) {
    return forToolBar ? m_defaultToolBar : m_defaultMenu;
  }
  return table.find(fixedName)->second;
}

namespace {
// The mime icon of files that their whole name tells apart. Dotfiles have no
// extension: ".bashrc" is a shell script.
const std::unordered_map<wxString, wxString> kMimeByFileName = {
    {".bashrc", "sh"},
    {".bash_profile", "sh"},
    {".bash_aliases", "sh"},
    {".bash_logout", "sh"},
    {".zshrc", "sh"},
    {".zprofile", "sh"},
    {".zshenv", "sh"},
    {".profile", "sh"},
    // Its extension is "txt", but it is a CMake file.
    {"cmakelists.txt", "cmake"},
    // Configuration files that are only a name.
    {".clang-format", "yaml"},
    {".clang-tidy", "yaml"},
    {".clangd", "yaml"},
    {".editorconfig", "ini"},
    {"license", "license"},
    {"license.rtf", "license"},
    {"copying", "license"},
};

// The mime icon by the extension. "bmp" is the icon of every image, "dll" of a
// shared library and "lib" of a static one.
const std::unordered_map<wxString, wxString> kMimeByExt = {
    {"as", "as"},
    {"c", "c"},
    {"cpp", "cpp"},
    {"cc", "cpp"},
    {"cxx", "cpp"},
    {"c++", "cpp"},
    {"cp", "cpp"},
    {"h", "h"},
    {"hpp", "h"},
    {"hh", "h"},
    {"hxx", "h"},
    {"h++", "h"},
    {"cs", "csharp"},
    {"css", "css"},
    {"scss", "css"},
    {"less", "css"},
    {"go", "go"},
    {"html", "html"},
    {"htm", "html"},
    {"java", "java"},
    {"js", "js"},
    {"mjs", "js"},
    {"cjs", "js"},
    {"jsx", "js"},
    {"md", "md"},
    {"markdown", "md"},
    {"php", "php"},
    {"py", "python"},
    {"pyw", "python"},
    {"sh", "sh"},
    {"bash", "sh"},
    {"zsh", "sh"},
    {"rs", "rust"},
    {"ksh", "sh"},
    {"fish", "sh"},
    {"sql", "sql"},
    {"svg", "svg"},
    {"ts", "ts"},
    {"tsx", "ts"},
    {"txt", "txt"},
    {"log", "txt"},
    {"text", "txt"},
    {"xml", "xml"},
    {"xsl", "xml"},
    {"xslt", "xml"},
    {"xrc", "xml"},
    {"xsd", "xml"},
    {"plist", "xml"},
    {"cmake", "cmake"},
    {"json", "json"},
    {"wxcp", "json"},
    {"jsonl", "json"},
    {"workspace", "json"},
    {"jsonc", "json"},
    {"diff", "diff"},
    {"patch", "diff"},
    {"toml", "toml"},
    {"yml", "yaml"},
    {"yaml", "yaml"},
    {"ps1", "powershell"},
    {"psm1", "powershell"},
    {"psd1", "powershell"},
    // Apple
    {"swift", "swift"},
    {"mm", "mm"},
    // Fonts
    {"ttf", "font"},
    {"otf", "font"},
    {"ttc", "font"},
    {"woff", "font"},
    {"woff2", "font"},
    {"eot", "font"},
    {"fon", "font"},
    {"fnt", "font"},
    // Settings, lock files and databases
    {"ini", "ini"},
    {"lock", "lock"},
    {"db", "database"},
    {"sqlite", "database"},
    {"sqlite3", "database"},
    // Images
    {"bmp", "bmp"},
    {"png", "bmp"},
    {"gif", "bmp"},
    {"jpg", "bmp"},
    {"jpeg", "bmp"},
    {"ico", "bmp"},
    {"icns", "bmp"},
    {"webp", "bmp"},
    {"tif", "bmp"},
    {"tiff", "bmp"},
    // Movies
    {"mp4", "video"},
    {"m4v", "video"},
    {"mov", "video"},
    {"avi", "video"},
    {"mkv", "video"},
    {"webm", "video"},
    {"wmv", "video"},
    {"flv", "video"},
    {"mpg", "video"},
    {"mpeg", "video"},
    // Binaries
    {"exe", "exe"},
    {"dll", "dll"},
    {"so", "dll"},
    {"dylib", "dll"},
    {"lib", "lib"},
    {"a", "lib"},
};

// The mime icon of a script, by the interpreter of its first line.
const std::unordered_map<wxString, wxString> kMimeByInterpreter = {
    {"python", "python"}, {"pypy", "python"}, {"bash", "sh"}, {"sh", "sh"},
    {"zsh", "sh"},        {"ksh", "sh"},      {"dash", "sh"}, {"ash", "sh"},
    {"node", "js"},       {"nodejs", "js"},   {"php", "php"},
};

// A bitmap with one version for a dark UI and one for a light UI (see
// Bitmaps::Load()). It picks the version when the bitmap is asked for, so the
// toolbars and the lists follow the theme of the application when they are
// drawn again.
class ThemedBundleImpl : public wxBitmapBundleImpl {
public:
  ThemedBundleImpl(const wxBitmapBundle &dark, const wxBitmapBundle &light)
      : m_dark(dark), m_light(light) {}

  wxSize GetDefaultSize() const override { return Current().GetDefaultSize(); }

  wxSize GetPreferredBitmapSizeAtScale(double scale) const override {
    return Current().GetPreferredBitmapSizeAtScale(scale);
  }

  wxBitmap GetBitmap(const wxSize &size) override {
    return Current().GetBitmap(size);
  }

private:
  const wxBitmapBundle &Current() const {
    return wxSystemSettings::GetAppearance().IsDark() ? m_dark : m_light;
  }

  wxBitmapBundle m_dark;
  wxBitmapBundle m_light;
};

// The SVG `fn` at `size` DIP. When the folders dark/ and light/ next to it both
// have a file of the same name, a bundle that picks the one of the two for the
// theme.
wxBitmapBundle LoadIcon(const wxFileName &fn, const wxSize &size) {
  wxFileName dark{fn.GetPath() + wxFileName::GetPathSeparator() + "dark",
                  fn.GetFullName()};
  wxFileName light{fn.GetPath() + wxFileName::GetPathSeparator() + "light",
                   fn.GetFullName()};
  if (dark.FileExists() && light.FileExists()) {
    return wxBitmapBundle::FromImpl(new ThemedBundleImpl(
        wxBitmapBundle::FromSVGFile(dark.GetFullPath(), size),
        wxBitmapBundle::FromSVGFile(light.GetFullPath(), size)));
  }
  if (!fn.FileExists()) {
    return wxBitmapBundle();
  }
  return wxBitmapBundle::FromSVGFile(fn.GetFullPath(), size);
}
} // namespace

void Bitmaps::Load(const wxString &filename) {
  wxString fixedName = FixName(filename);
  const wxString icon_path = ResolveIconPath(filename);
  wxFileName fn{icon_path};

  if (icon_path.empty()) {
    KLOG_WARN() << "Failed to load SVG file: " << icon_path << ". Empty path";
    return;
  }

  // The file itself may be missing when the dark/ and light/ ones are there.
  const wxBitmapBundle menu = LoadIcon(fn, menuSize);
  if (!menu.IsOk()) {
    KLOG_WARN() << "Failed to load SVG file: " << fn.GetFullPath()
                << ". No such file";
    return;
  }

  m_menuBitmaps.erase(fixedName);
  m_toolbarBitmaps.erase(fixedName);
  m_menuBitmaps.insert(std::make_pair(fixedName, menu));
  m_toolbarBitmaps.insert(std::make_pair(fixedName, LoadIcon(fn, iconSize)));
}

wxSize Bitmaps::GetToolBarIconSize() {
  return wxSize(kToolIconSize, kToolIconSize);
}

void Bitmaps::AddAlias(const wxString &filename, const wxString &alias) {
  m_aliases.erase(alias);
  m_aliases.insert({alias, FixName(filename)});
}

wxString Bitmaps::FixName(const wxString &filename) const {
  wxFileName nameWithExt{filename};
  if (nameWithExt.GetExt().empty()) {
    nameWithExt.SetExt("svg");
  }
  return nameWithExt.GetFullName();
}

const wxBitmapBundle &Bitmaps::GetByAlias(const wxString &name,
                                          bool forToolBar) const {
  if (!m_aliases.contains(name)) {
    return Get("__NO_SUCH_BITMAP__", forToolBar);
  }
  return Get(m_aliases.find(name)->second, forToolBar);
}

wxString Bitmaps::GetMimeName(const wxString &path,
                              const wxString &firstLine) const {
  const wxString file = path.AfterLast('/').AfterLast('\\').Lower();
  if (auto it = kMimeByFileName.find(file); it != kMimeByFileName.end()) {
    return it->second;
  }
  const int dot = file.Find('.', /*fromEnd=*/true);
  if (dot > 0) {
    if (auto it = kMimeByExt.find(file.Mid(dot + 1)); it != kMimeByExt.end()) {
      return it->second;
    }
  }
  // The name says nothing: a script has its type in the first line.
  return GetMimeNameFromFirstLine(firstLine);
}

wxString Bitmaps::GetMimeNameFromFirstLine(const wxString &firstLine) const {
  if (!firstLine.empty()) {
    const Shebang shebang(firstLine);
    if (auto it = kMimeByInterpreter.find(shebang.GetInterpreter());
        it != kMimeByInterpreter.end()) {
      return it->second;
    }
  }
  return "txt";
}

void Bitmaps::LoadMimeIcons() {
  const wxString assets = ShippedAssetsDir().GetPath();
  if (assets.empty()) {
    KLOG_WARN() << "Cannot load the file type icons: no assets folder";
    return;
  }

  static const wxString kPrefix = "mime-";
  for (const bool dark : {true, false}) {
    BitmapsTable &table = dark ? m_mimeDark : m_mimeLight;
    table.clear();
    const wxString dir = assets + "/mime/" + (dark ? "dark" : "light");
    wxArrayString files;
    wxDir::GetAllFiles(dir, &files, "mime-*.svg", wxDIR_FILES);
    for (const wxString &file : files) {
      const wxFileName fn{file};
      table[fn.GetName().Mid(kPrefix.length())] =
          wxBitmapBundle::FromSVGFile(fn.GetFullPath(), menuSize);
    }
    KLOG_DEBUG() << "Loaded " << table.size() << " file type icons from "
                 << dir;
  }
}

void Bitmaps::LoadSymbolIcons() {
  const wxString assets = ShippedAssetsDir().GetPath();
  if (assets.empty()) {
    KLOG_WARN() << "Cannot load the symbol icons: no assets folder";
    return;
  }
  wxArrayString files;
  wxDir::GetAllFiles(assets, &files, "symbol-*.svg", wxDIR_FILES);
  for (const wxString &file : files) {
    Load(wxFileName{file}.GetFullName());
  }
  KLOG_DEBUG() << "Loaded " << files.size() << " symbol icons from " << assets;
}

const wxBitmapBundle &Bitmaps::GetFileIcon(const wxString &path, bool dark,
                                           const wxString &firstLine) const {
  const BitmapsTable &table = dark ? m_mimeDark : m_mimeLight;
  if (auto it = table.find(GetMimeName(path, firstLine)); it != table.end()) {
    return it->second;
  }
  // No icon for this type: plain text, and then the generic file icon.
  if (auto it = table.find("txt"); it != table.end()) {
    return it->second;
  }
  return GetByAlias("file", false);
}
