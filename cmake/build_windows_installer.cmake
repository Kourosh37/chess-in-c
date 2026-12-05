cmake_minimum_required(VERSION 3.21)

if(NOT WIN32)
    message(FATAL_ERROR "Windows installer packaging is only supported on Windows.")
endif()

if(NOT EXISTS "${CHESS_BUNDLE_DIR}/chess_app.exe")
    message(FATAL_ERROR "The deployed Qt bundle must contain chess_app.exe.")
endif()
if(NOT EXISTS "${CHESS_BUNDLE_DIR}/LICENSE")
    message(FATAL_ERROR "The deployed Qt bundle must contain the application license.")
endif()

if(NOT DEFINED CHESS_OUT_DIR OR CHESS_OUT_DIR STREQUAL "")
    message(FATAL_ERROR "CHESS_OUT_DIR is required.")
endif()

if(NOT DEFINED CHESS_ISCC_EXE OR CHESS_ISCC_EXE STREQUAL "" OR CHESS_ISCC_EXE MATCHES "-NOTFOUND$")
    find_program(CHESS_ISCC_EXE
        NAMES iscc iscc.exe
        HINTS
            "$ENV{ProgramW6432}/Inno Setup 7"
            "$ENV{ProgramFiles}/Inno Setup 7"
            "C:/Program Files (x86)/Inno Setup 7"
            "$ENV{ProgramW6432}/Inno Setup 6"
            "$ENV{ProgramFiles}/Inno Setup 6"
            "C:/Program Files (x86)/Inno Setup 6"
    )
endif()

if(NOT CHESS_ISCC_EXE OR CHESS_ISCC_EXE MATCHES "-NOTFOUND$" OR NOT EXISTS "${CHESS_ISCC_EXE}")
    message(FATAL_ERROR
        "iscc.exe (Inno Setup) was not found.\n"
        "Install Inno Setup 6.3 or newer and retry (example: choco install innosetup -y).")
endif()

set(_app_name "chess_app.exe")
set(_release_dir "${CHESS_OUT_DIR}")
set(_stage_dir "${_release_dir}/_installer_stage")
set(_stage_chess_dir "${_stage_dir}/chess")
set(_iss_file "${_stage_dir}/chess_installer.iss")
set(_version "${CHESS_RELEASE_VERSION}")

if(DEFINED _version)
    string(STRIP "${_version}" _version)
endif()
if(_version STREQUAL "")
    set(_version "dev")
endif()
string(REGEX REPLACE "[^0-9A-Za-z._-]" "_" _version_safe "${_version}")

if(NOT DEFINED CHESS_RELEASE_ARCH OR CHESS_RELEASE_ARCH STREQUAL "")
    message(FATAL_ERROR "CHESS_RELEASE_ARCH is required; build the chess_onefile target.")
endif()
if(CHESS_RELEASE_ARCH STREQUAL "x64")
    set(_architectures "ArchitecturesAllowed=x64compatible\nArchitecturesInstallIn64BitMode=x64compatible")
elseif(CHESS_RELEASE_ARCH STREQUAL "arm64")
    set(_architectures "ArchitecturesAllowed=arm64\nArchitecturesInstallIn64BitMode=arm64")
elseif(CHESS_RELEASE_ARCH STREQUAL "x86")
    set(_architectures "ArchitecturesAllowed=x86compatible")
else()
    message(FATAL_ERROR "Unsupported Windows release architecture: ${CHESS_RELEASE_ARCH}")
endif()
set(_output_base "chess-windows-${CHESS_RELEASE_ARCH}-v${_version_safe}")
set(_output_file "${_release_dir}/${_output_base}.exe")
set(_sha256_file "${_output_file}.sha256")
set(_latest_output_file "${_release_dir}/chess.exe")
set(_latest_sha256_file "${_latest_output_file}.sha256")

file(REMOVE_RECURSE "${_stage_dir}")
file(MAKE_DIRECTORY "${_release_dir}")
file(MAKE_DIRECTORY "${_stage_chess_dir}")

file(COPY "${CHESS_BUNDLE_DIR}/" DESTINATION "${_stage_chess_dir}")
file(GLOB_RECURSE _deployed LIST_DIRECTORIES FALSE RELATIVE "${_stage_chess_dir}" "${_stage_chess_dir}/*")
list(SORT _deployed)
list(JOIN _deployed "\n" _runtime_manifest)
file(WRITE "${_release_dir}/runtime_manifest.txt" "${_runtime_manifest}\n")
# Paths in Inno Setup are literal, not C string literals.
set(_stage_chess_dir_iss "${_stage_chess_dir}")
set(_release_dir_iss "${_release_dir}")
set(_app_name_iss "${_app_name}")
set(_setup_icon "${CMAKE_CURRENT_LIST_DIR}/../assets/icons/chess37.ico")

file(WRITE "${_iss_file}" [=[
[Setup]
AppId=ChessProject
AppName=Chess37
AppVersion=@VERSION@
AppPublisher=ChessProject
DefaultDirName={autopf}\Chess
UsePreviousAppDir=yes
DefaultGroupName=Chess37
DisableProgramGroupPage=yes
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=commandline
@ARCHITECTURES@
CloseApplications=yes
RestartApplications=no
OutputDir=@OUTDIR@
OutputBaseFilename=@OUTBASE@
UninstallDisplayIcon={app}\@APP_EXE@
SetupIconFile=@SETUP_ICON@

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"; Flags: checkedonce

[InstallDelete]
Type: files; Name: "{app}\*.dll"

[Files]
Source: "@STAGE@\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\Chess37"; Filename: "{app}\@APP_EXE@"; WorkingDir: "{app}"
Name: "{autodesktop}\Chess37"; Filename: "{app}\@APP_EXE@"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\@APP_EXE@"; Description: "Launch Chess37"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent runasoriginaluser
]=])

file(READ "${_iss_file}" _iss_text)
string(REPLACE "@ARCHITECTURES@" "${_architectures}" _iss_text "${_iss_text}")
string(REPLACE "@VERSION@" "${_version_safe}" _iss_text "${_iss_text}")
string(REPLACE "@OUTDIR@" "${_release_dir_iss}" _iss_text "${_iss_text}")
string(REPLACE "@OUTBASE@" "${_output_base}" _iss_text "${_iss_text}")
string(REPLACE "@STAGE@" "${_stage_chess_dir_iss}" _iss_text "${_iss_text}")
string(REPLACE "@APP_EXE@" "${_app_name_iss}" _iss_text "${_iss_text}")
string(REPLACE "@SETUP_ICON@" "${_setup_icon}" _iss_text "${_iss_text}")
file(WRITE "${_iss_file}" "${_iss_text}")
file(WRITE "${_release_dir}/chess_installer.iss" "${_iss_text}")

execute_process(
    COMMAND "${CHESS_ISCC_EXE}" "${_iss_file}"
    WORKING_DIRECTORY "${_stage_dir}"
    RESULT_VARIABLE _iscc_result
    OUTPUT_VARIABLE _iscc_stdout
    ERROR_VARIABLE _iscc_stderr
)

if(NOT _iscc_result EQUAL 0 OR NOT EXISTS "${_output_file}")
    message(FATAL_ERROR
        "Inno Setup failed while creating installer.\n"
        "stdout:\n${_iscc_stdout}\n"
        "stderr:\n${_iscc_stderr}")
endif()

file(COPY_FILE "${_output_file}" "${_latest_output_file}" ONLY_IF_DIFFERENT)

file(SHA256 "${_output_file}" _output_sha256)
get_filename_component(_output_name "${_output_file}" NAME)
file(CONFIGURE OUTPUT "${_sha256_file}" CONTENT "${_output_sha256} *${_output_name}\n"
    NEWLINE_STYLE UNIX)
get_filename_component(_latest_output_name "${_latest_output_file}" NAME)
file(CONFIGURE OUTPUT "${_latest_sha256_file}" CONTENT "${_output_sha256} *${_latest_output_name}\n"
    NEWLINE_STYLE UNIX)

file(REMOVE_RECURSE "${_stage_dir}")

message(STATUS
    "Windows installer created: ${_output_file} (latest alias: ${_latest_output_file})\n"
    "SHA256 file created: ${_sha256_file}")
