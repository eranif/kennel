cmake_minimum_required(VERSION 3.16)
set(PROJECT_VERSION 3.2.0)
project(
  kennel
  VERSION "${PROJECT_VERSION}"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE
      Debug
      CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# wxTerminalEmulator (provides the wxterminal_lib static library). Fetched via
# FetchContent; pinned to a release tag.
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
  wxTerminalEmulator
  GIT_REPOSITORY https://github.com/eranif/wxTerminalEmulator.git
  GIT_TAG c81f29820b5931c30f3ed0de33f8126c68ba8617)

set(BUILD_WXTERMINAL_DEMO
    OFF
    CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(wxTerminalEmulator)

# ---------------------------------------------------------------------------
# libssh (SFTP access to remote sessions' files). Built from source on every
# platform, as a static library, from a pinned release tag. It needs OpenSSL and
# zlib: OpenSSL is vendored on macOS (below) and comes from the system on
# Windows (MSYS2 package) and Linux (-dev package); zlib comes from the system
# (MSYS2 package / macOS SDK / distro -dev package).
# ---------------------------------------------------------------------------

# macOS: vendor OpenSSL (static) so the app bundle has no OpenSSL runtime
# dependency. eranif/openssl-cmake is fetched, then built and installed into
# <build>/local_builds in a separate configure-time build, so that libssh's
# find_package(OpenSSL) below can find it. Skipped once the libs exist. Windows
# keeps using the MSYS2 OpenSSL package (openssl-cmake's Windows support does
# not work with this toolchain). Linux must use the system OpenSSL: a second,
# vendored copy crashes when another library loaded into the process uses the
# system one.
set(_KENNEL_LOCAL_BUILDS "${CMAKE_BINARY_DIR}/local_builds")
if(APPLE)
  if(NOT EXISTS "${_KENNEL_LOCAL_BUILDS}/lib/libssl.a"
     OR NOT EXISTS "${_KENNEL_LOCAL_BUILDS}/lib/libcrypto.a")
    FetchContent_Declare(
      openssl_cmake
      GIT_REPOSITORY https://github.com/eranif/openssl-cmake.git
      GIT_TAG 7042229f977ca801983116593b2bbd73ae7f2657
      # Only fetch the sources; it is built below, not added as a subproject.
      SOURCE_SUBDIR kennel-no-add-subdirectory)
    FetchContent_MakeAvailable(openssl_cmake)

    set(_OPENSSL_ENV "")
    if(APPLE AND CMAKE_OSX_DEPLOYMENT_TARGET)
      set(_OPENSSL_ENV MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET})
    endif()

    set(_OPENSSL_BUILD_DIR "${CMAKE_BINARY_DIR}/openssl-cmake-build")
    file(MAKE_DIRECTORY "${_OPENSSL_BUILD_DIR}")
    message(STATUS "Building OpenSSL (static); this takes a few minutes...")
    execute_process(
      COMMAND
        ${CMAKE_COMMAND} -E env ${_OPENSSL_ENV} ${CMAKE_COMMAND}
        "${openssl_cmake_SOURCE_DIR}" -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_INSTALL_PREFIX=${_KENNEL_LOCAL_BUILDS} -DBUILD_OPENSSL=ON
        -DOPENSSL_BUILD_VERSION=3.3.4 -DOPENSSL_USE_STATIC_LIBS=ON
      WORKING_DIRECTORY "${_OPENSSL_BUILD_DIR}" COMMAND_ERROR_IS_FATAL ANY)
    execute_process(
      COMMAND ${CMAKE_COMMAND} -E env ${_OPENSSL_ENV} ${CMAKE_COMMAND} --build .
              --parallel --target install
      WORKING_DIRECTORY "${_OPENSSL_BUILD_DIR}" COMMAND_ERROR_IS_FATAL ANY)
  endif()

  set(OPENSSL_ROOT_DIR
      "${_KENNEL_LOCAL_BUILDS}"
      CACHE PATH "" FORCE)
  set(OPENSSL_USE_STATIC_LIBS
      ON
      CACHE BOOL "" FORCE)
endif()
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)

FetchContent_Declare(
  libssh
  GIT_REPOSITORY https://github.com/Jarod42/libssh-mirror.git
  GIT_TAG libssh-0.11.5
  GIT_SHALLOW ON)

# Scope libssh's options to its own build.
set(_KENNEL_SAVED_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS
    OFF
    CACHE BOOL "" FORCE)
foreach(
  _opt
  WITH_EXAMPLES
  WITH_SERVER
  WITH_GSSAPI
  WITH_PCAP
  WITH_SYMBOL_VERSIONING
  UNIT_TESTING
  CLIENT_TESTING
  SERVER_TESTING
  GSSAPI_TESTING
  WITH_BENCHMARKS
  WITH_BLOWFISH_CIPHER
  BUILD_STATIC_LIB)
  set(${_opt}
      OFF
      CACHE BOOL "" FORCE)
endforeach()
set(WITH_SFTP
    ON
    CACHE BOOL "" FORCE)
set(WITH_ZLIB
    ON
    CACHE BOOL "" FORCE)

# libssh 0.11.5 passes C code with backslashes to check_c_source_compiles(); CMake
# 4.2+ warns (CMP0219) because it will keep them as they are. libssh is written for the
# old behaviour: keep it for libssh only (a no-op in a CMake that does not know it).
set(CMAKE_POLICY_DEFAULT_CMP0219 OLD)
FetchContent_MakeAvailable(libssh)
unset(CMAKE_POLICY_DEFAULT_CMP0219)
set(BUILD_SHARED_LIBS ${_KENNEL_SAVED_BUILD_SHARED_LIBS})

# ---------------------------------------------------------------------------
# Locate wxWidgets: use WXWIN environment variable to find the installation. If
# WXWIN is not set, fall back to standard search paths. Automatically finds the
# latest wxWidgets version in lib/cmake/
# ---------------------------------------------------------------------------
if(WIN32)
  if(NOT WXWIN)
    message(FATAL_ERROR "Please pass WXWIN: -DWXWIN=/path/to/wxWidgets")
  endif()

  if(NOT DEFINED ENV{MSYS2_BASE})
    message(
      FATAL_ERROR
        "Set the environment variable MSYS2_BASE to point to the installation of your MSYS2. e.g. export MSYS2_BASE=C:/msys64"
    )
  endif()
  set(MSYS2_BASE $ENV{MSYS2_BASE})
  string(TOLOWER "$ENV{MSYSTEM}" MSYSTEM)

  # The CPU that Kennel is built for. The MSYS2 environment says it:
  # CMAKE_SYSTEM_PROCESSOR can be AMD64 on Windows on ARM, where the MSYS2 shell
  # is an emulated x64 program.
  if(MSYSTEM STREQUAL "clangarm64")
    set(KENNEL_WINDOWS_ARM64 ON)
  else()
    set(KENNEL_WINDOWS_ARM64 OFF)
  endif()

  set(_WXWIN_PATH "${WXWIN}")
  message(STATUS "WXWIN is set to : ${_WXWIN_PATH}")

  # Look for wxWidgets cmake config directories under lib/cmake/
  file(GLOB _WXWIDGETS_CMAKE_DIRS "${_WXWIN_PATH}/lib/cmake/wxWidgets-*")

  if(_WXWIDGETS_CMAKE_DIRS)
    # Sort to get the latest version (assuming semantic versioning)
    list(SORT _WXWIDGETS_CMAKE_DIRS COMPARE NATURAL)
    # Get the last element (highest version) after sorting
    list(LENGTH _WXWIDGETS_CMAKE_DIRS _LIST_LEN)
    math(EXPR _LAST_IDX "${_LIST_LEN} - 1")
    list(GET _WXWIDGETS_CMAKE_DIRS ${_LAST_IDX} _LATEST_WXWIDGETS_DIR)

    message(STATUS "Found wxWidgets cmake directories:")
    foreach(_DIR ${_WXWIDGETS_CMAKE_DIRS})
      message(STATUS "  - ${_DIR}")
    endforeach()
    message(STATUS "Using latest: ${_LATEST_WXWIDGETS_DIR}")

    set(wxWidgets_DIR
        "${_LATEST_WXWIDGETS_DIR}"
        CACHE PATH "wxWidgets CMake directory" FORCE)
  else()
    message(
      WARNING
        "WXWIN set to ${_WXWIN_PATH}, but no wxWidgets cmake config found in lib/cmake/"
    )
    message(STATUS "Will attempt standard wxWidgets search...")
  endif()

  if(DEFINED wxWidgets_DIR)
    message(STATUS "wxWidgets_DIR is set to: ${wxWidgets_DIR}")

    # Verify the config file exists
    if(EXISTS "${wxWidgets_DIR}/wxWidgetsConfig.cmake")
      message(STATUS "  ✓ wxWidgetsConfig.cmake found")
    else()
      message(
        WARNING
          "  ✗ wxWidgetsConfig.cmake NOT found at ${wxWidgets_DIR}/wxWidgetsConfig.cmake"
      )
    endif()
  else()
    message(STATUS "wxWidgets_DIR not set; will use system default paths")
  endif()
endif()

# Add wxWidgets_DIR to CMAKE_PREFIX_PATH to ensure find_package finds it
if(DEFINED wxWidgets_DIR)
  list(APPEND CMAKE_PREFIX_PATH "${wxWidgets_DIR}")
  message(STATUS "Added ${wxWidgets_DIR} to CMAKE_PREFIX_PATH")

  # Debug: Show what CMake is looking for
  message(STATUS "CMAKE_PREFIX_PATH: ${CMAKE_PREFIX_PATH}")
endif()

# Find OpenGL (required by wxWidgets)
if(WIN32)
  find_package(OpenGL REQUIRED)
endif()

# ---------------------------------------------------------------------------
# wxWidgets (3.2.x+). The emulator already locates it, but Kennel's own UI code
# needs the include dirs/libs too.
# ---------------------------------------------------------------------------
if(WIN32)
  find_package(wxWidgets CONFIG REQUIRED)
else()
  find_package(
    wxWidgets 3.2
    COMPONENTS core
               base
               aui
               stc
               xrc
               html
               adv)
endif()

# The installed wxWidgets is built with wxDEBUG_LEVEL=0; match it so our code
# does not reference assert symbols (wxOnAssert, wxTrap, ...) absent from the
# library. The emulator submodule applies the same workaround.
add_compile_definitions(wxDEBUG_LEVEL=0)

# ---------------------------------------------------------------------------
# kennel_core: UI-agnostic, testable logic (domain, adapters, persistence).
# Starts as a thin library holding shared constants; grows in later steps.
# ---------------------------------------------------------------------------
add_library(
  kennel_core STATIC
  src/core/Version.cpp
  src/core/AppManager.cpp
  src/core/AppPaths.cpp
  src/core/Bitmaps.cpp
  src/core/Config.cpp
  src/core/ConfigStore.cpp
  src/core/ClientAdapter.cpp
  src/core/AdapterRegistry.cpp
  src/core/Job.cpp
  src/core/JobLog.cpp
  src/core/JobScheduler.cpp
  src/core/JsonUtil.cpp
  src/core/FileLocation.cpp
  src/core/Workspace.cpp
  src/core/WorkspaceStore.cpp
  src/core/UiPrefsStore.cpp
  src/core/UpdateChecker.cpp
  src/core/Logger.cpp
  src/core/SshConfigParser.cpp
  src/core/DialogAnswers.cpp
  src/core/FileEvent.cpp
  src/core/FileOrigin.cpp
  src/core/NavigationHistory.cpp
  src/core/FileTreeChangedEvent.cpp
  src/core/FileTypesEvent.cpp
  src/core/Globals.cpp
  src/core/IEditor.cpp
  src/core/PageViewEvent.cpp
  src/core/HostsStore.cpp
  src/core/Process.cpp
  src/core/Helpers.cpp
  src/core/KennelRemote.cpp
  src/core/AgentScanner.cpp
  src/core/SftpClient.cpp
  src/core/LaunchScriptWriter.cpp
  src/core/SessionFolderCleaner.cpp
  src/core/PromptFileRemover.cpp
  src/core/SshClient.cpp
  src/core/SshSession.cpp
  src/core/CrashHandler.cpp
  src/core/EventNotifier.cpp
  src/core/ReviewLoop.cpp
  src/core/Spinner.cpp
  src/core/WslPath.cpp
  src/core/GitEvent.cpp
  src/core/GitParser.cpp
  src/core/GitDriver.cpp
  src/core/GitDriverLocal.cpp
  src/core/GitDriverWSL.cpp
  src/core/GitDriverSSH.cpp
  src/core/Sha256.cpp
  src/core/Shebang.cpp
  src/core/TarGz.cpp
  src/core/ZipArchive.cpp
  src/core/Ripgrep.cpp
  src/core/FileLineReader.cpp
  src/core/FileLister.cpp
  src/core/FileWatcher.cpp
  src/core/IndentConverter.cpp
  src/core/IndentDetector.cpp
  src/core/FindInFiles.cpp
  src/core/RemoteInstaller.cpp
  src/core/TmuxCommands.cpp
  src/core/TmuxClient.cpp
  src/core/TmuxShim.cpp
  src/core/RunShell.cpp
  src/core/lsp/Clangd.cpp
  src/core/lsp/JsonRpcFramer.cpp
  src/core/lsp/LspClient.cpp
  src/core/lsp/LspCompletion.cpp
  src/core/lsp/LspDefinition.cpp
  src/core/lsp/LspDocumentSymbol.cpp
  src/core/lsp/LspManager.cpp
  src/core/lsp/LspReferences.cpp
  src/core/lsp/LspSemanticTokens.cpp
  src/core/lsp/LspServer.cpp
  src/core/lsp/LspSignatureHelp.cpp
  src/core/lsp/LspServerKey.cpp
  src/core/lsp/LspUri.cpp
  src/core/lsp/LspWorkspaceSymbol.cpp
  src/core/lsp/Phpantom.cpp
  src/core/lsp/RustAnalyzer.cpp)

target_include_directories(kennel_core PUBLIC src ${wxWidgets_INCLUDE_DIRS})
# libssh is an implementation detail of SftpClient.cpp, SshClient.cpp and their
# shared SshSession.cpp; its headers never appear in kennel_core's public
# headers.
target_link_libraries(kennel_core PRIVATE ssh)
target_compile_definitions(kennel_core PUBLIC ${wxWidgets_DEFINITIONS})
target_compile_features(kennel_core PUBLIC cxx_std_20)
# kennel_core uses only wxBase types (wxFileName, wxString); link the wx libs so
# it stays GUI-free yet self-contained.
target_link_libraries(kennel_core PUBLIC ${wxWidgets_LIBRARIES})

# ---------------------------------------------------------------------------
# kennel: the wxWidgets desktop application.
# ---------------------------------------------------------------------------
set(KENNEL_APP_SOURCES
    src/app/KennelApp.cpp
    src/app/KennelManager.cpp
    src/app/AcceleratorInterceptor.cpp
    src/app/AuiBookLayout.cpp
    src/app/ToolBarUtils.cpp
    src/app/ToolBarArt.cpp
    src/app/MainFrame.cpp
    src/app/MainView.cpp
    src/app/SessionPage.cpp
    src/app/SessionPageHelpers.cpp
    src/app/TerminalManager.cpp
    src/app/SearchBar.cpp
    src/app/StartAgentDialog.cpp
    src/app/AssetBootstrap.cpp
    src/app/AboutDialog.cpp
    src/app/EditFileDlg.cpp
    src/app/CppCounterpartFinder.cpp
    src/app/FilePage.cpp
    src/app/PageSwitcherDlg.cpp
    src/app/ReviewBuddy.cpp
    src/app/ReviewBuddyEvent.cpp
    src/app/ReviewBuddyHeader.cpp
    src/app/MainNotebookMenus.cpp
    src/app/EditAgentsDlg.cpp
    src/app/EditAgentDlg.cpp
    src/app/EditJobsDlg.cpp
    src/app/JobDlg.cpp
    src/app/JobLogViewer.cpp
    src/app/Editor.cpp
    src/app/EditorCompletion.cpp
    src/app/EditorState.cpp
    src/app/EditMenu.cpp
    src/app/ReviewBuddyMenu.cpp
    src/app/SettingsDlg.cpp
    src/app/EditHosts.cpp
    src/app/ThemeLoader.cpp
    src/app/ThemeManager.cpp
    src/app/UI.cpp
    src/app/NewEnvVarDlg.cpp
    src/app/AppUIGlobals.cpp
    src/app/NewAgentWizard.cpp
    src/app/FileProvider.cpp
    src/app/FileBrowserDlg.cpp
    src/app/FileTreeCtrl.cpp
    src/app/DataViewTypeHelper.cpp
    src/app/ArchiveDlg.cpp
    src/app/AgentScan.cpp
    src/app/GotoAnythingDlg.cpp
    src/app/OutlineDlg.cpp
    src/app/CompletionPopup.cpp
    src/app/SignatureHelpPopup.cpp
    src/app/SignatureText.cpp
    src/app/EditorSignatureHelp.cpp
    src/app/WorkspaceSymbolDlg.cpp
    src/app/EditorConverterDlg.cpp
    src/app/SessionHost.cpp
    src/app/FindInFilesDlg.cpp
    src/app/FindResultsView.cpp
    src/app/TmuxPreparer.cpp
    src/app/TmuxMachines.cpp
    src/app/GitCommitMessageDlg.cpp
    src/app/GitPanel.cpp
    src/app/LanguageServerLogPage.cpp
    src/app/GitTerminals.cpp
    src/app/OutputView.cpp
    src/app/SessionHandoff.cpp
    src/app/BroadcastDlg.cpp
    src/app/FileActions.cpp
    src/app/TabIcon.cpp
    src/app/ActivityView.cpp
    src/app/MainNotebook.cpp
    src/app/GlyphBookAdapter.cpp
    src/app/TreeBook.cpp
    src/app/SideView.cpp
    src/app/SessionStatusEvent.cpp)

list(APPEND KENNEL_APP_SOURCES src/app/PopupStyle.cpp)

if(APPLE)
  # PopupStyleMac.mm is Objective-C++.
  enable_language(OBJCXX)
  list(APPEND KENNEL_APP_SOURCES src/app/AuiTabArtMac.cpp
       src/app/PopupStyleMac.mm)
  # wx/defs.h forward-declares NSOpenGLContext, which Apple deprecated.
  set_source_files_properties(
    src/app/PopupStyleMac.mm PROPERTIES COMPILE_OPTIONS
                                        "-Wno-deprecated-declarations")
else()
  list(APPEND KENNEL_APP_SOURCES src/app/AuiTabArtDefault.cpp)
endif()

# Built-in assets shipped with the app: client icons (SVG) and terminal colour
# themes (TOML). SVGs are copied into ~/.kennel/assets on first run so users can
# edit/replace them; TOML themes are read in place (not copied). Both are
# shipped into the same on-disk assets location.
file(GLOB KENNEL_ASSET_FILES "${CMAKE_SOURCE_DIR}/assets/*.svg")

file(GLOB KENNEL_THEME_FILES "${CMAKE_SOURCE_DIR}/assets/themes/*.toml")

# File type icons (one set per UI appearance), see Bitmaps::LoadMimeIcons().
file(GLOB KENNEL_MIME_DARK_FILES "${CMAKE_SOURCE_DIR}/assets/mime/dark/*.svg")
file(GLOB KENNEL_MIME_LIGHT_FILES "${CMAKE_SOURCE_DIR}/assets/mime/light/*.svg")

# Icons with a version for each UI appearance (assets/dark/x.svg and
# assets/light/x.svg replace assets/x.svg), see Bitmaps::Load().
file(GLOB KENNEL_ICON_DARK_FILES "${CMAKE_SOURCE_DIR}/assets/dark/*.svg")
file(GLOB KENNEL_ICON_LIGHT_FILES "${CMAKE_SOURCE_DIR}/assets/light/*.svg")

# Fonts (Iosevka Term for the terminal) and their license
file(GLOB KENNEL_FONT_FILES "${CMAKE_SOURCE_DIR}/assets/fonts/*")

# Include LICENSE file in the bundle
list(APPEND KENNEL_ASSET_FILES "${CMAKE_SOURCE_DIR}/LICENSE")

if(APPLE)
  # Bundle the SVGs under Kennel.app/Contents/Resources/assets. Bundle LICENSE
  # at the root of Resources. Bundle the TOMLs under
  # Kennel.app/Contents/Resources/assets/themes
  set_source_files_properties(
    ${KENNEL_ASSET_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/assets")
  set_source_files_properties(
    ${KENNEL_THEME_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION
                                     "Resources/assets/themes")
  set_source_files_properties(
    ${KENNEL_MIME_DARK_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION
                                         "Resources/assets/mime/dark")
  set_source_files_properties(
    ${KENNEL_MIME_LIGHT_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION
                                          "Resources/assets/mime/light")
  set_source_files_properties(
    ${KENNEL_ICON_DARK_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION
                                         "Resources/assets/dark")
  set_source_files_properties(
    ${KENNEL_ICON_LIGHT_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION
                                          "Resources/assets/light")
  set_source_files_properties("${CMAKE_SOURCE_DIR}/LICENSE"
                              PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
  # Bundled fonts: wxFont::AddPrivateFont() accepts only fonts in
  # Kennel.app/Contents/Resources/Fonts (see ATSApplicationFontsPath below).
  set_source_files_properties(
    ${KENNEL_FONT_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/Fonts")

  # App icon: a pre-generated .icns committed in assets/ (regenerate from the
  # SVG with assets/regen-icns.sh when the icon changes). Bundle it into
  # Resources/ and point CFBundleIconFile at it via the generated Info.plist.
  set(KENNEL_ICNS "${CMAKE_SOURCE_DIR}/assets/kennel.icns")
  if(EXISTS "${KENNEL_ICNS}")
    set_source_files_properties("${KENNEL_ICNS}"
                                PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    set(MACOSX_BUNDLE_ICON_FILE "kennel.icns")
    list(APPEND KENNEL_ASSET_FILES "${KENNEL_ICNS}")
  endif()

  add_executable(
    kennel MACOSX_BUNDLE
    ${KENNEL_APP_SOURCES}
    ${KENNEL_ASSET_FILES}
    ${KENNEL_THEME_FILES}
    ${KENNEL_FONT_FILES}
    ${KENNEL_MIME_DARK_FILES}
    ${KENNEL_MIME_LIGHT_FILES}
    ${KENNEL_ICON_DARK_FILES}
    ${KENNEL_ICON_LIGHT_FILES})
  set_target_properties(
    kennel
    PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER "com.eranif.kennel"
               MACOSX_BUNDLE_BUNDLE_NAME "Kennel"
               MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
               MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
               MACOSX_BUNDLE_COPYRIGHT "Copyright © Eran Ifrah")
  # Tell macOS where the private fonts are (relative to Resources).
  add_custom_command(
    TARGET kennel
    POST_BUILD
    COMMAND /usr/libexec/PlistBuddy -c "Delete :ATSApplicationFontsPath"
            "$<TARGET_BUNDLE_CONTENT_DIR:kennel>/Info.plist" || true
    COMMAND
      /usr/libexec/PlistBuddy -c "Add :ATSApplicationFontsPath string Fonts"
      "$<TARGET_BUNDLE_CONTENT_DIR:kennel>/Info.plist"
    COMMENT "Adding ATSApplicationFontsPath to Info.plist"
    VERBATIM)
elseif(WIN32)
  # Include Windows resource file for version info and icon
  set(KENNEL_RC_FILE "${CMAKE_SOURCE_DIR}/src/app/kennel.rc")
  if(EXISTS "${KENNEL_RC_FILE}")
    list(APPEND KENNEL_APP_SOURCES "${KENNEL_RC_FILE}")
    message(STATUS "Including Windows resource file: ${KENNEL_RC_FILE}")
  endif()

  add_executable(kennel WIN32 ${KENNEL_APP_SOURCES})
else()
  add_executable(kennel ${KENNEL_APP_SOURCES})
endif()

option(KENNEL_USE_TREE_BOOK "Use a tree for the main notebook tabs" ON)
if(KENNEL_USE_TREE_BOOK)
  set_property(SOURCE src/app/MainNotebook.cpp
               APPEND PROPERTY COMPILE_DEFINITIONS KENNEL_USE_TREE_BOOK)
endif()

# Non-bundle platforms: stage the license next to the executable. The assets are
# staged by the kennel_assets target below.
if(NOT APPLE)
  add_custom_command(
    TARGET kennel
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/LICENSE"
            "$<TARGET_FILE_DIR:kennel>/LICENSE"
    COMMENT "Staging the license next to the kennel executable"
    VERBATIM)

  # Windows: copy wxWidgets DLLs next to the executable
  if(WIN32)
    add_custom_command(
      TARGET kennel
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:wx::wxmono>"
              "$<TARGET_FILE_DIR:kennel>/"
      COMMENT "Copying wxWidgets DLL next to kennel executable"
      VERBATIM)

    # The newer ConPTY (conpty.dll and OpenConsole.exe) from wxTerminalEmulator.
    # The terminal loads conpty.dll from the folder of the executable, and falls
    # back to the ConPTY of Windows when it is missing.
    if(KENNEL_WINDOWS_ARM64)
      set(KENNEL_CONPTY_ARCH "arm64")
    else()
      set(KENNEL_CONPTY_ARCH "x64")
    endif()
    set(KENNEL_CONPTY_DIR
        "${wxterminalemulator_SOURCE_DIR}/assets/conpty/${KENNEL_CONPTY_ARCH}")
    add_custom_command(
      TARGET kennel
      POST_BUILD
      COMMAND
        ${CMAKE_COMMAND} -E copy_if_different "${KENNEL_CONPTY_DIR}/conpty.dll"
        "${KENNEL_CONPTY_DIR}/OpenConsole.exe" "$<TARGET_FILE_DIR:kennel>/"
      COMMENT "Copying conpty.dll and OpenConsole.exe next to kennel executable"
      VERBATIM)
  endif()
endif()

# Install rules. On Linux the icons land in <prefix>/share/kennel/assets (e.g.
# /usr/share/kennel/assets for a system package), which ShippedAssetsDir()
# resolves from the executable location.
include(GNUInstallDirs)
if(APPLE)
  install(TARGETS kennel BUNDLE DESTINATION .)
else()
  install(TARGETS kennel RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  # Assets (SVGs and themes)
  file(GLOB KENNEL_ASSET_FILES_ONLY "${CMAKE_SOURCE_DIR}/assets/*.svg")
  file(GLOB KENNEL_ASSET_THEME_FILES_ONLY
       "${CMAKE_SOURCE_DIR}/assets/themes/*.toml")
  install(FILES ${KENNEL_ASSET_FILES_ONLY}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel/assets)
  install(FILES ${KENNEL_ASSET_FILES_ONLY}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel/assets/themes)
  install(FILES ${KENNEL_FONT_FILES}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel/assets/fonts)
  install(FILES ${KENNEL_MIME_DARK_FILES}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel/assets/mime/dark)
  install(FILES ${KENNEL_MIME_LIGHT_FILES}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel/assets/mime/light)
  install(FILES ${KENNEL_ICON_DARK_FILES}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel/assets/dark)
  install(FILES ${KENNEL_ICON_LIGHT_FILES}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel/assets/light)
  # License
  install(FILES "${CMAKE_SOURCE_DIR}/LICENSE"
          DESTINATION ${CMAKE_INSTALL_DATADIR}/kennel)
endif()

target_link_libraries(kennel PRIVATE kennel_core wxterminal_lib
                                     ${wxWidgets_LIBRARIES})
if(APPLE)
  # PopupStyleMac.mm uses AppKit (NSColor, NSWindow).
  target_link_libraries(kennel PRIVATE "-framework Cocoa")
endif()
target_include_directories(kennel PRIVATE src src/app
                                          ${wxterminalemulator_SOURCE_DIR})

# ---------------------------------------------------------------------------
# macOS: bundle the wxWidgets dylib inside the .app so the app is
# self-contained. Copies the resolved dylib into Contents/Frameworks/, then
# rewrites the install name in both the dylib and the app binary to use
# @executable_path.
# ---------------------------------------------------------------------------
if(APPLE)
  # Resolve the wx dylib path and its embedded install name at configure time.
  # wx-config --libs gives us -L<dir> and -l<soname>; the symlink target reveals
  # the versioned file name that is baked into the dylib's LC_ID_DYLIB.
  execute_process(
    COMMAND wx-config --libs
    OUTPUT_VARIABLE _WX_LINK_FLAGS
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  string(REGEX MATCH "-L([^ ;]+)" _ "${_WX_LINK_FLAGS}")
  set(_WX_LIB_DIR "${CMAKE_MATCH_1}")
  string(REGEX MATCH "-l(wx_[^ ;]+)" _ "${_WX_LINK_FLAGS}")
  set(_WX_SONAME "lib${CMAKE_MATCH_1}.dylib") # e.g. libwx_osx_cocoau-3.3.dylib
  set(_WX_DYLIB_LINK "${_WX_LIB_DIR}/${_WX_SONAME}") # may be a symlink

  # Read the install name embedded in the dylib's LC_ID_DYLIB — this is the
  # exact token the linker records in the app binary (e.g.
  # @rpath/libwx_osx_cocoau-3.3.3.dylib)
  execute_process(
    COMMAND otool -D "${_WX_DYLIB_LINK}"
    OUTPUT_VARIABLE _OTOOL_OUT
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  # otool -D prints "<path>:\n<install-name>"; grab the second line
  string(REGEX MATCH "\n([^\n]+)$" _ "${_OTOOL_OUT}")
  set(_WX_EMBEDDED_ID "${CMAKE_MATCH_1}") # @rpath/libwx_osx_cocoau-3.3.3.dylib
  # Strip "@rpath/" prefix to get the bare filename used inside the bundle
  string(REPLACE "@rpath/" "" _WX_BUNDLE_NAME "${_WX_EMBEDDED_ID}"
  )# libwx_osx_cocoau-3.3.3.dylib

  # Resolve the symlink so cmake -E copy gets the real file (not the symlink)
  execute_process(
    COMMAND readlink -f "${_WX_DYLIB_LINK}"
    OUTPUT_VARIABLE _WX_DYLIB_REAL
    OUTPUT_STRIP_TRAILING_WHITESPACE)

  set(_FRAMEWORKS_DIR "$<TARGET_BUNDLE_CONTENT_DIR:kennel>/Frameworks")
  set(_WX_DYLIB_DST "${_FRAMEWORKS_DIR}/${_WX_BUNDLE_NAME}")
  # @executable_path -> .app/Contents/MacOS; Frameworks is ../Frameworks from
  # there
  set(_WX_NEW_NAME "@executable_path/../Frameworks/${_WX_BUNDLE_NAME}")

  add_custom_command(
    TARGET kennel
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_FRAMEWORKS_DIR}"
    # Copy the real (resolved) dylib under the canonical bundle name
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_WX_DYLIB_REAL}"
            "${_WX_DYLIB_DST}"
    # Rewrite the dylib's own install name
    COMMAND install_name_tool -id "${_WX_NEW_NAME}" "${_WX_DYLIB_DST}"
    # Rewrite the reference inside the app binary (matches LC_ID_DYLIB token)
    COMMAND install_name_tool -change "${_WX_EMBEDDED_ID}" "${_WX_NEW_NAME}"
            "$<TARGET_FILE:kennel>"
    COMMENT "Bundling ${_WX_BUNDLE_NAME} into .app/Contents/Frameworks/"
    VERBATIM)
endif()

# ---------------------------------------------------------------------------
# Linux: Set rpath and stage wxWidgets libraries for a self-contained app
# Creates install structure: install/bin, install/lib,
# install/share/kennel/assets
# ---------------------------------------------------------------------------
if(UNIX AND NOT APPLE)
  # Create install directory structure
  set(_INSTALL_LIB_DIR "${CMAKE_BINARY_DIR}/install/lib")
  set(_INSTALL_BIN_DIR "${CMAKE_BINARY_DIR}/install/bin")
  set(_INSTALL_SHARE_DIR "${CMAKE_BINARY_DIR}/install/share/kennel/assets")

  add_custom_command(
    TARGET kennel
    POST_BUILD
    # Create directories
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_INSTALL_LIB_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_INSTALL_BIN_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_INSTALL_SHARE_DIR}"
    # Copy kennel binary
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:kennel>"
            "${_INSTALL_BIN_DIR}/"
    # The assets are copied by the kennel_assets target
    # Copy LICENSE
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/LICENSE"
            "${CMAKE_BINARY_DIR}/install/share/kennel/"
    # Set rpath on the executable in install/bin to find libraries relative to
    # installation
    COMMAND patchelf --set-rpath "\$ORIGIN/../lib" "${_INSTALL_BIN_DIR}/kennel"
    COMMENT "Setting up self-contained Linux install directory with rpath"
    VERBATIM)
endif()

# ---------------------------------------------------------------------------
# Assets: copied on every build, not only when kennel.exe is linked. A changed
# icon or theme does not touch the executable, so a step after its link would
# leave the old file in place; and the folder is copied as it is, so a new file
# needs no new configure. (macOS bundles them as resources of the executable.)
# ---------------------------------------------------------------------------
if(NOT APPLE)
  set(_ASSET_DESTINATIONS "$<TARGET_FILE_DIR:kennel>/assets")
  if(WIN32)
    list(APPEND _ASSET_DESTINATIONS "${CMAKE_BINARY_DIR}/installer/assets")
  elseif(UNIX)
    list(APPEND _ASSET_DESTINATIONS
         "${CMAKE_BINARY_DIR}/install/share/kennel/assets")
  endif()
  add_custom_target(kennel_assets ALL COMMENT "Copying the assets")
  add_dependencies(kennel_assets kennel)
  foreach(_destination ${_ASSET_DESTINATIONS})
    add_custom_command(
      TARGET kennel_assets
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets"
              "${_destination}"
      VERBATIM)
  endforeach()
endif()

# ---------------------------------------------------------------------------
# Copy the generated compile_commands.json to the workspace root after build so
# editors/tooling at the repo root pick it up.
# ---------------------------------------------------------------------------
add_custom_command(
  TARGET kennel
  POST_BUILD
  COMMAND
    ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_BINARY_DIR}/compile_commands.json"
    "${CMAKE_SOURCE_DIR}/compile_commands.json"
  COMMENT "Copying compile_commands.json to workspace root"
  VERBATIM)

# ---------------------------------------------------------------------------
# Windows: Setup installer directory structure (in build tree for InnoSetup)
# This creates .build-*/installer/ with bin/, assets/, and all necessary files
# Copies the DLLs of MSYS2 that kennel.exe needs (listed by ntldd)
# ---------------------------------------------------------------------------
if(WIN32)
  set(_INSTALLER_DIR "${CMAKE_BINARY_DIR}/installer")
  add_custom_command(
    TARGET kennel
    POST_BUILD
    # Create directory structure
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_INSTALLER_DIR}/bin"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_INSTALLER_DIR}/assets"
    # Copy kennel executable
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:kennel>"
            "${_INSTALLER_DIR}/bin/"
    # Copy wxWidgets DLL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:wx::wxmono>"
            "${_INSTALLER_DIR}/bin/"
    # Copy the newer ConPTY: it must be in the folder of the executable
    COMMAND
      ${CMAKE_COMMAND} -E copy_if_different "${KENNEL_CONPTY_DIR}/conpty.dll"
      "${KENNEL_CONPTY_DIR}/OpenConsole.exe" "${_INSTALLER_DIR}/bin/"
    # Copy LICENSE
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/LICENSE"
            "${_INSTALLER_DIR}/"
    # The assets (themes and icons) are copied by the kennel_assets target
    COMMENT
      "Setting up installer directory with dependencies in build tree for InnoSetup"
    VERBATIM)

  # The DLLs of MSYS2 that kennel.exe needs (libc++, libcrypto, libz, ...): the
  # list is made by ntldd, so a renamed DLL or a new dependency needs no change.
  add_custom_command(
    TARGET kennel
    POST_BUILD
    COMMAND
      ${CMAKE_COMMAND} -DEXE=${_INSTALLER_DIR}/bin/kennel.exe
      -DMSYS2_BIN=${MSYS2_BASE}/${MSYSTEM}/bin -DDEST=${_INSTALLER_DIR}/bin -P
      "${CMAKE_SOURCE_DIR}/scripts/CopyRuntimeDlls.cmake"
    COMMENT "Copying the runtime DLLs of MSYS2 next to kennel.exe"
    VERBATIM)

  set(INSTALLER_SOURCE_DIR "${CMAKE_BINARY_DIR}/installer")

  # The architecture: in the file name of the installer, and (as Inno Setup
  # names it) the machines that it installs on
  if(KENNEL_WINDOWS_ARM64)
    set(PROCESSOR_ARCHITECTURE "arm64")
    set(INNO_SETUP_ARCHITECTURE "arm64")
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    set(PROCESSOR_ARCHITECTURE "amd64")
    set(INNO_SETUP_ARCHITECTURE "x64")
  else()
    set(INNO_SETUP_ARCHITECTURE "x64")
    set(PROCESSOR_ARCHITECTURE "unknown")
  endif()

  configure_file(${CMAKE_SOURCE_DIR}/installer.iss.in
                 ${CMAKE_BINARY_DIR}/installer.iss)

  find_program(
    INNO_SETUP_CMP
    NAMES "ISCC" "ISCC.exe"
    PATHS "c:/Program Files (x86)/Inno Setup 6")
  if(NOT INNO_SETUP_CMP)
    message(
      WARNING
        "\n** Could not locate ISCC compiler! \"setup\" target is not created **"
    )
    message(
      WARNING
        "\n** You can install InnoSetup compiler from here: https://jrsoftware.org/ **\n"
    )
  else()
    message(STATUS "InnoSetup compiler is set to: ${INNO_SETUP_CMP}")

    # fake target that executes "install". we then use this target as the
    # dependency for the `setup` target
    add_custom_target(
      kennel-install COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}"
                             --target install)

    add_custom_target(
      setup
      COMMAND "${INNO_SETUP_CMP}" ${CMAKE_BINARY_DIR}/installer.iss
      WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
      DEPENDS kennel-install)
  endif()
endif()
