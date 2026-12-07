cmake_minimum_required(VERSION 3.21)

project(ChessProject VERSION 1.10.0 LANGUAGES CXX)

# ------------------------------------------------------------
# Global toolchain settings
# ------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CHESS_ENABLE_WARNINGS "Enable common warning flags" ON)
option(CHESS_BUILD_APP "Build GUI application target" ON)
option(CHESS_ENGINE_RELEASE_IPO "Use interprocedural optimization for release engine targets" OFF)
option(CHESS_ENGINE_ENABLE_SYZYGY "Enable optional local Syzygy tablebases" OFF)
option(CHESS_ENGINE_USE_BMI2 "Try BMI2 slider indexing on compatible x86 CPUs" OFF)
option(CHESS_BUILD_UCI "Build the standalone chess engine for desktop hosts" ON)
option(CHESS_BUILD_ENGINE_BENCH "Build engine benchmark CLI target" ON)
option(CHESS_ENABLE_ENGINE_TESTS "Register engine bench tests in CTest" ON)
option(CHESS_BUILD_STORAGE_TESTS "Build settings persistence regression tests" ON)
option(CHESS_WINDOWS_PORTABLE_RUNTIME "Use the static MSVC runtime for a static Qt SDK" OFF)
option(CHESS_WINDOWS_FORCE_STATIC_GNU_RUNTIME "Force fully static GNU runtime linkage on Windows (advanced)" OFF)
set(CHESS_RELEASE_VERSION "${PROJECT_VERSION}" CACHE STRING "Version label used for release package naming")
set(_chess_default_release_arch "x64")
if(CMAKE_SYSTEM_PROCESSOR)
    string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _chess_proc_lower)
    if(_chess_proc_lower MATCHES "^(x86_64|amd64)$")
        set(_chess_default_release_arch "x64")
    elseif(_chess_proc_lower MATCHES "^(aarch64|arm64)$")
        set(_chess_default_release_arch "arm64")
    else()
        set(_chess_default_release_arch "${_chess_proc_lower}")
    endif()
endif()
if(WIN32 AND CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "^[Aa][Rr][Mm]64$")
    set(_chess_default_release_arch "arm64")
elseif(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(_chess_default_release_arch "x86")
endif()
set(CHESS_RELEASE_ARCH "${_chess_default_release_arch}" CACHE STRING "Architecture label used for release package naming")

if(WIN32 AND MSVC AND CHESS_WINDOWS_PORTABLE_RUNTIME)
    # Avoid redistributable DLL requirements on end-user systems.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)
endif()

find_package(Threads REQUIRED)
include(CTest)

set(CHESS_ENGINE_CORE_SOURCES
    src/engine/bitboard.cpp
    src/engine/movegen.cpp
    src/engine/kpk.cpp
    src/engine/search.cpp
    src/engine/syzygy.cpp
)
add_library(chess_engine_core STATIC ${CHESS_ENGINE_CORE_SOURCES})
target_include_directories(chess_engine_core PUBLIC include)
target_link_libraries(chess_engine_core PUBLIC Threads::Threads)
set_target_properties(chess_engine_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CHESS_ENGINE_USE_BMI2)
    target_compile_definitions(chess_engine_core PRIVATE CHESS_ENGINE_USE_BMI2)
endif()
if(CHESS_ENGINE_ENABLE_SYZYGY)
    enable_language(C)
    include(FetchContent)
    FetchContent_Declare(fathom
        URL https://codeload.github.com/jdart1/Fathom/tar.gz/c9c6fef0dddc05d2e242c183acf5833149ab676d
        URL_HASH SHA256=ba4553045d796f0521a8554ef21bad44b20fd4a7657eb08ff85d17c9f27ff8ac
        SOURCE_SUBDIR src)
    FetchContent_MakeAvailable(fathom)
    add_library(chess_fathom STATIC "${fathom_SOURCE_DIR}/src/tbprobe.c")
    target_include_directories(chess_fathom PUBLIC "${fathom_SOURCE_DIR}/src")
    target_link_libraries(chess_fathom PRIVATE Threads::Threads)
    set_target_properties(chess_fathom PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
    target_link_libraries(chess_engine_core PRIVATE chess_fathom)
    target_compile_definitions(chess_engine_core PUBLIC CHESS_ENGINE_ENABLE_SYZYGY)
endif()
if(CHESS_ENABLE_WARNINGS)
    if(MSVC)
        target_compile_options(chess_engine_core PRIVATE /W4)
    else()
        target_compile_options(chess_engine_core PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(CHESS_BUILD_UCI AND NOT CMAKE_CROSSCOMPILING)
    add_executable(chess37_uci tools/uci_main.cpp)
    target_link_libraries(chess37_uci PRIVATE chess_engine_core)
    if(BUILD_TESTING)
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_test(NAME engine_uci_smoke COMMAND ${Python3_EXECUTABLE}
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/uci_smoke_test.py" $<TARGET_FILE:chess37_uci>)
            set_tests_properties(engine_uci_smoke PROPERTIES TIMEOUT 30)
        endif()
    endif()
endif()

set(CHESS_STORAGE_SOURCES
    src/data/app_storage.cpp
    src/data/file_io.cpp
    src/data/secure_io.cpp
)

# ------------------------------------------------------------
# Qt Quick application (the engine and storage tests do not require Qt)
# ------------------------------------------------------------
if(CHESS_BUILD_APP)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Distribution Qt plugins may have no existing ELF RUNPATH to rewrite.
        set(QT_DEPLOY_USE_PATCHELF ON)
    endif()
    find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Concurrent Multimedia Network)
    if(ANDROID)
        set(CHESS_ANDROID_OPENSSL_ROOT "" CACHE PATH "Root of the Android OpenSSL 3 distribution (ssl_3/<abi>)")
        set(chess_android_ssl "${CHESS_ANDROID_OPENSSL_ROOT}/ssl_3/${CMAKE_ANDROID_ARCH_ABI}")
        set(OPENSSL_INCLUDE_DIR "${chess_android_ssl}/include")
        set(OPENSSL_CRYPTO_LIBRARY "${chess_android_ssl}/libcrypto_3.so")
        set(OPENSSL_SSL_LIBRARY "${chess_android_ssl}/libssl_3.so")
        if(NOT EXISTS "${OPENSSL_INCLUDE_DIR}/openssl/ssl.h" OR
           NOT EXISTS "${OPENSSL_CRYPTO_LIBRARY}" OR NOT EXISTS "${OPENSSL_SSL_LIBRARY}")
            message(FATAL_ERROR "Set CHESS_ANDROID_OPENSSL_ROOT to the Android OpenSSL 3 distribution.")
        endif()
        set(QT_ANDROID_MULTI_ABI_FORWARD_VARS CHESS_ANDROID_OPENSSL_ROOT)
    endif()
    find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto SSL)
    include(FetchContent)
    set(ZXING_READERS ON)
    set(ZXING_WRITERS ON)
    set(ZXING_EXAMPLES OFF)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(zxing
        URL https://codeload.github.com/zxing-cpp/zxing-cpp/tar.gz/refs/tags/v2.3.0
        URL_HASH SHA256=64e4139103fdbc57752698ee15b5f0b0f7af9a0331ecbdc492047e0772c417ba
        SOURCE_SUBDIR core)
    FetchContent_MakeAvailable(zxing)
    set_target_properties(ZXing PROPERTIES POSITION_INDEPENDENT_CODE ON)
    qt_standard_project_setup(REQUIRES 6.8)
    add_library(chess_session STATIC
        src/qt/audio.cpp
        src/qt/game_controller.cpp
        src/qt/game_controller.hpp
        src/qt/lan_match.cpp
        src/qt/lan_session.cpp
        src/qt/lan_session.hpp
        src/qt/lan_recovery.cpp
        src/qt/lan_qr.cpp
        src/qt/lan_qr.hpp
        src/qt/lan_discovery.cpp
        src/qt/lan_discovery.hpp
        src/qt/lan_transport.cpp
        src/qt/lan_transport.hpp
        src/qt/game_record.cpp
        src/qt/game_session.cpp
        src/qt/notation.cpp
        src/qt/study_controller.cpp
        src/qt/study_controller.hpp
        src/qt/study_analysis.cpp
        src/qt/puzzles.cpp
        src/core/game_state.cpp
        ${CHESS_STORAGE_SOURCES})
    target_include_directories(chess_session PUBLIC include src/qt)
    target_link_libraries(chess_session PUBLIC Qt6::Core Qt6::Gui Qt6::Network chess_engine_core PRIVATE OpenSSL::Crypto ZXing::ZXing Qt6::Concurrent Qt6::Multimedia Threads::Threads)
    qt_add_executable(chess_app src/qt/main.cpp)
    target_link_libraries(chess_app PRIVATE chess_session Qt6::Quick Qt6::QuickControls2)
    if(WIN32)
        target_link_libraries(chess_session PRIVATE crypt32 shell32 ole32 uuid)
    endif()
    set_target_properties(chess_app PROPERTIES
        WIN32_EXECUTABLE TRUE
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER com.kourosh37.chess
        MACOSX_BUNDLE_BUNDLE_NAME Chess37
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        QT_ANDROID_PACKAGE_NAME com.kourosh37.chess)
    if(ANDROID)
        math(EXPR chess_android_version_code
            "${PROJECT_VERSION_MAJOR} * 1000000 + ${PROJECT_VERSION_MINOR} * 1000 + ${PROJECT_VERSION_PATCH}")
        target_link_libraries(chess_app PRIVATE log)
        set(chess_android_package "${CMAKE_CURRENT_BINARY_DIR}/chess-android-package")
        # Keep Qt's activity and deployment placeholders while branding the launcher.
        set(chess_manifest "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_DATA}/src/android/templates/AndroidManifest.xml")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${chess_manifest}")
        file(READ "${chess_manifest}" chess_manifest_xml)
        string(REPLACE "-- %%INSERT_APP_NAME%% --" "@string/chess37_app_name" chess_manifest_xml "${chess_manifest_xml}")
        if(chess_manifest_xml MATCHES "%%INSERT_APP_ICON%%")
            string(REPLACE "-- %%INSERT_APP_ICON%% --" "@mipmap/chess37_icon" chess_manifest_xml "${chess_manifest_xml}")
        else()
            string(REPLACE "<application" "<application\n        android:icon=\"@mipmap/chess37_icon\""
                chess_manifest_xml "${chess_manifest_xml}")
        endif()
        string(REPLACE "<application" "<uses-permission android:name=\"android.permission.INTERNET\" />\n    <uses-permission android:name=\"android.permission.CHANGE_WIFI_MULTICAST_STATE\" />\n    <uses-permission android:name=\"android.permission.CAMERA\" />\n    <uses-feature android:name=\"android.hardware.camera.any\" android:required=\"false\" />\n    <application"
            chess_manifest_xml "${chess_manifest_xml}")
        file(CONFIGURE OUTPUT "${chess_android_package}/AndroidManifest.xml" CONTENT "@chess_manifest_xml@" @ONLY)
        foreach(resource IN ITEMS values/chess37.xml mipmap-anydpi-v26/chess37_icon.xml drawable-nodpi/chess37_foreground.png)
            configure_file("packaging/android/res/${resource}" "${chess_android_package}/res/${resource}" COPYONLY)
        endforeach()
        set_target_properties(chess_session PROPERTIES POSITION_INDEPENDENT_CODE ON)
        foreach(abi IN LISTS QT_ANDROID_ABIS)
            list(APPEND chess_android_ssl_libraries
                "${CHESS_ANDROID_OPENSSL_ROOT}/ssl_3/${abi}/libcrypto_3.so"
                "${CHESS_ANDROID_OPENSSL_ROOT}/ssl_3/${abi}/libssl_3.so")
        endforeach()
        if(NOT chess_android_ssl_libraries)
            set(chess_android_ssl_libraries "${OPENSSL_CRYPTO_LIBRARY}" "${OPENSSL_SSL_LIBRARY}")
        endif()
        set_target_properties(chess_app PROPERTIES
            QT_ANDROID_EXTRA_LIBS "${chess_android_ssl_libraries}"
            QT_ANDROID_PACKAGE_SOURCE_DIR "${chess_android_package}"
            QT_ANDROID_MIN_SDK_VERSION 28
            QT_ANDROID_TARGET_SDK_VERSION 34
            QT_ANDROID_VERSION_CODE "${chess_android_version_code}"
            QT_ANDROID_VERSION_NAME "${CHESS_RELEASE_VERSION}")
    elseif(APPLE)
        set_target_properties(chess_app PROPERTIES OUTPUT_NAME Chess37
            XCODE_ATTRIBUTE_INFOPLIST_KEY_NSCameraUsageDescription "Scan a Chess37 local game invitation"
            XCODE_ATTRIBUTE_INFOPLIST_KEY_NSLocalNetworkUsageDescription "Find and join Chess37 games on your local network")
        if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
            set(chess_icon "${CMAKE_CURRENT_SOURCE_DIR}/packaging/ios/Assets.xcassets")
            set_target_properties(chess_app PROPERTIES
                XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
        else()
            set(chess_icon "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/chess37.icns")
            set_target_properties(chess_app PROPERTIES MACOSX_BUNDLE_ICON_FILE chess37.icns)
        endif()
        target_sources(chess_app PRIVATE "${chess_icon}")
        set_source_files_properties("${chess_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    endif()

    set(chess_qml
        qml/Main.qml qml/ActionButton.qml qml/MenuIcon.qml qml/ClockPicker.qml qml/ChoiceBox.qml qml/ChessBoard.qml qml/PieceImage.qml qml/MoveBadge.qml
        qml/HomeScreen.qml qml/LanScreen.qml qml/MatchScreen.qml qml/SettingsScreen.qml qml/StudyScreen.qml)
    foreach(qml_file IN LISTS chess_qml)
        get_filename_component(qml_name "${qml_file}" NAME)
        set_source_files_properties("${qml_file}" PROPERTIES QT_RESOURCE_ALIAS "${qml_name}")
    endforeach()
    qt_add_qml_module(chess_app URI Chess QML_FILES ${chess_qml})

    set(chess_assets assets/icons/app_icon.png)
    foreach(piece_set IN ITEMS staunton studio medallion legacy)
        foreach(piece IN ITEMS bp bn bb br bq bk wp wn wb wr wq wk)
            list(APPEND chess_assets "assets/pieces/${piece_set}/${piece}.png")
        endforeach()
    endforeach()
    foreach(sound IN ITEMS ui_click piece_move piece_capture piece_promotion king_check
                           game_over game_victory piece_select)
        list(APPEND chess_assets "assets/sfx/${sound}.wav")
    endforeach()
    list(APPEND chess_assets assets/sfx/menu_bgm.mp3 assets/sfx/game_bgm.mp3 assets/puzzles/lichess.tsv)
    qt_add_resources(chess_session "chess_assets" PREFIX "/" FILES ${chess_assets})

    if(CHESS_ENABLE_WARNINGS)
        if(MSVC)
            target_compile_options(chess_app PRIVATE /W4)
            target_compile_options(chess_session PRIVATE /W4)
        else()
            target_compile_options(chess_app PRIVATE -Wall -Wextra -Wpedantic)
            target_compile_options(chess_session PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endif()
    if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        qt_add_executable(chess_lan_tests tools/lan_tests.cpp)
        target_link_libraries(chess_lan_tests PRIVATE chess_session Qt6::Multimedia Qt6::Test)
        add_test(NAME lan_encrypted_transport COMMAND chess_lan_tests)
        qt_add_executable(chess_ui_tests tools/ui_tests.cpp)
        set_target_properties(chess_ui_tests PROPERTIES WIN32_EXECUTABLE FALSE)
        target_link_libraries(chess_ui_tests PRIVATE chess_session Qt6::Quick Qt6::QuickControls2 Qt6::Test)
        target_compile_definitions(chess_ui_tests PRIVATE CHESS_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml")
        add_test(NAME qt_chess_ui COMMAND ${CMAKE_COMMAND}
            "-DCHESS_UI_TEST=$<TARGET_FILE:chess_ui_tests>"
            "-DCHESS_UI_REPORT=${CMAKE_CURRENT_BINARY_DIR}/qt-chess-ui-report.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/run_qt_ui_tests.cmake")
        add_test(NAME qt_app_startup COMMAND chess_app --smoke-test)
        set_tests_properties(qt_chess_ui qt_app_startup PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;CHESS_CONFIG_DIR=${CMAKE_CURRENT_BINARY_DIR}/startup-config")
    endif()
endif()

# ------------------------------------------------------------
# Explicit Windows system libraries for MinGW/clang toolchains.
if(WIN32 AND CHESS_BUILD_APP)
    enable_language(RC)
    set(chess_ico "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/chess37.ico")
    set(chess_rc "${CMAKE_CURRENT_BINARY_DIR}/generated/chess_app_icon.rc")
    file(CONFIGURE OUTPUT "${chess_rc}" CONTENT [=[IDI_APP_ICON ICON "@chess_ico@"
]=] @ONLY)
    set_source_files_properties("${chess_rc}" PROPERTIES OBJECT_DEPENDS "${chess_ico}")
    target_sources(chess_app PRIVATE "${chess_rc}")

    # Build as a GUI app (no console window) on Windows.
    set_target_properties(chess_app PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(chess_app PRIVATE gdi32 winmm opengl32 crypt32 shell32 ole32 uuid)
endif()

# ------------------------------------------------------------
# Relocatable Qt runtime for desktop bundles
# ------------------------------------------------------------
if(CHESS_BUILD_APP AND NOT CMAKE_CROSSCOMPILING)
    if(WIN32 OR (UNIX AND NOT APPLE AND NOT ANDROID))
        if(NOT WIN32)
            # A relocatable bundle must also resolve indirect Qt dependencies.
            target_link_options(chess_app PRIVATE "LINKER:--disable-new-dtags")
            set_target_properties(chess_app PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
        endif()
        install(TARGETS chess_app RUNTIME DESTINATION "." COMPONENT chess-bundle EXCLUDE_FROM_ALL)
        install(FILES LICENSE DESTINATION "." COMPONENT chess-bundle EXCLUDE_FROM_ALL)
        install(FILES "${zxing_SOURCE_DIR}/LICENSE" DESTINATION "." RENAME ZXing-LICENSE
            COMPONENT chess-bundle EXCLUDE_FROM_ALL)
        if(WIN32)
            find_file(chess_crypto_dll NAMES libcrypto-3-x64.dll libcrypto-3-arm64.dll libcrypto-3.dll
                HINTS "${OPENSSL_ROOT_DIR}/bin" "$ENV{OPENSSL_ROOT_DIR}/bin" "C:/Program Files/OpenSSL-Win64/bin"
                REQUIRED)
            find_file(chess_ssl_dll NAMES libssl-3-x64.dll libssl-3-arm64.dll libssl-3.dll
                HINTS "${OPENSSL_ROOT_DIR}/bin" "$ENV{OPENSSL_ROOT_DIR}/bin" "C:/Program Files/OpenSSL-Win64/bin"
                REQUIRED)
            install(FILES "${chess_crypto_dll}" "${chess_ssl_dll}" DESTINATION "." COMPONENT chess-bundle EXCLUDE_FROM_ALL)
            foreach(target IN ITEMS chess_app chess_ui_tests chess_lan_tests)
                if(TARGET ${target})
                    add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${chess_crypto_dll}" "${chess_ssl_dll}" "$<TARGET_FILE_DIR:${target}>" VERBATIM)
                endif()
            endforeach()
            qt_generate_deploy_qml_app_script(TARGET chess_app OUTPUT_SCRIPT chess_deploy_qt NO_TRANSLATIONS)
        else()
            file(REAL_PATH "${OPENSSL_SSL_LIBRARY}" chess_ssl_runtime)
            file(REAL_PATH "${OPENSSL_CRYPTO_LIBRARY}" chess_crypto_runtime)
            install(FILES "${chess_ssl_runtime}" DESTINATION lib RENAME libssl.so.3 COMPONENT chess-bundle EXCLUDE_FROM_ALL)
            install(FILES "${chess_crypto_runtime}" DESTINATION lib RENAME libcrypto.so.3 COMPONENT chess-bundle EXCLUDE_FROM_ALL)
            qt6_generate_deploy_script(TARGET chess_app OUTPUT_SCRIPT chess_deploy_qt CONTENT "
                qt_deploy_qml_imports(TARGET chess_app PLUGINS_FOUND qml_plugins)
                set(CHESS_QT_LIBRARY_DIR \"$<TARGET_FILE_DIR:Qt6::Core>\")
                include(\"${CMAKE_CURRENT_SOURCE_DIR}/cmake/deploy_linux_qml_libraries.cmake\")
                qt_deploy_runtime_dependencies(
                    EXECUTABLE \"$<TARGET_FILE:chess_app>\"
                    ADDITIONAL_MODULES \${qml_plugins}
                    GENERATE_QT_CONF NO_TRANSLATIONS
                    POST_INCLUDE_REGEXES \"libQt6[^/]*[.]so\")
            ")
        endif()
        install(CODE "
            set(QT_DEPLOY_BIN_DIR .)
            set(QT_DEPLOY_LIB_DIR lib)
            set(QT_DEPLOY_PLUGINS_DIR plugins)
            set(QT_DEPLOY_QML_DIR qml)
            include(\"${chess_deploy_qt}\")
        " COMPONENT chess-bundle EXCLUDE_FROM_ALL)
        set(CHESS_DESKTOP_BUNDLE_DIR "${CMAKE_BINARY_DIR}/release/qt-bundle")
    elseif(APPLE)
        install(TARGETS chess_app BUNDLE DESTINATION .)
        qt_generate_deploy_qml_app_script(TARGET chess_app OUTPUT_SCRIPT chess_deploy_qt NO_TRANSLATIONS)
        install(SCRIPT "${chess_deploy_qt}")
    endif()
endif()

# ------------------------------------------------------------
# Windows installer target (Inno Setup)
# ------------------------------------------------------------
if(WIN32 AND CHESS_BUILD_APP AND NOT CMAKE_CROSSCOMPILING)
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

    if(NOT CHESS_ISCC_EXE)
        message(STATUS "Inno Setup not found; chess_onefile requires Inno Setup 6.3 or newer.")
    endif()

    add_custom_target(chess_onefile
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${CHESS_DESKTOP_BUNDLE_DIR}"
        COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}" --config $<CONFIG>
            --prefix "${CHESS_DESKTOP_BUNDLE_DIR}" --component chess-bundle
        COMMAND ${CMAKE_COMMAND}
            -DCHESS_BUNDLE_DIR=${CHESS_DESKTOP_BUNDLE_DIR}
            -DCHESS_OUT_DIR=${CMAKE_BINARY_DIR}/release
            -DCHESS_ISCC_EXE=${CHESS_ISCC_EXE}
            -DCHESS_RELEASE_VERSION=${CHESS_RELEASE_VERSION}
            -DCHESS_RELEASE_ARCH=${CHESS_RELEASE_ARCH}
            -P ${CMAKE_SOURCE_DIR}/cmake/build_windows_installer.cmake
        DEPENDS chess_app
        COMMENT "Building Windows installer (one-file) for Chess37"
        VERBATIM
    )
endif()

# ------------------------------------------------------------
# Linux release package target (.run + .tar.gz)
# ------------------------------------------------------------
if(UNIX AND NOT APPLE AND NOT ANDROID AND CHESS_BUILD_APP AND NOT CMAKE_CROSSCOMPILING)
    add_custom_target(chess_linux_release
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${CHESS_DESKTOP_BUNDLE_DIR}"
        COMMAND ${CMAKE_COMMAND} --install "${CMAKE_BINARY_DIR}" --config $<CONFIG>
            --prefix "${CHESS_DESKTOP_BUNDLE_DIR}" --component chess-bundle
        COMMAND ${CMAKE_COMMAND}
            -DCHESS_BUNDLE_DIR=${CHESS_DESKTOP_BUNDLE_DIR}
            -DCHESS_OUT_DIR=${CMAKE_BINARY_DIR}/release
            -DCHESS_RELEASE_VERSION=${CHESS_RELEASE_VERSION}
            -DCHESS_RELEASE_ARCH=${CHESS_RELEASE_ARCH}
            -P ${CMAKE_SOURCE_DIR}/cmake/build_linux_release.cmake
        DEPENDS chess_app
        COMMENT "Building Linux release bundles (.run + .tar.gz)"
        VERBATIM
    )

    install(TARGETS chess_app RUNTIME DESTINATION lib/chess COMPONENT chess)
    install(FILES LICENSE DESTINATION share/doc/chess-in-c RENAME copyright COMPONENT chess)
    install(FILES "${zxing_SOURCE_DIR}/LICENSE" DESTINATION share/doc/chess-in-c RENAME ZXing-LICENSE COMPONENT chess)
    install(PROGRAMS tools/chess-linux-launcher.sh DESTINATION bin RENAME chess-in-c COMPONENT chess)
    install(FILES tools/chess-in-c.desktop DESTINATION share/applications COMPONENT chess)
    install(FILES assets/icons/app_icon.png
        DESTINATION share/pixmaps RENAME chess-in-c.png COMPONENT chess)

    set(CPACK_GENERATOR DEB)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${PROJECT_NAME};chess;/")
    set(CPACK_PACKAGE_NAME "chess-in-c")
    set(CPACK_PACKAGE_CONTACT "Kourosh37 <Kourosh37@users.noreply.github.com>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Desktop chess with local multiplayer and computer opponents")
    set(CPACK_PACKAGE_FILE_NAME "chess-linux-${CHESS_RELEASE_ARCH}-v${CHESS_RELEASE_VERSION}")
    string(REPLACE "-build." "~build." _native_package_version "${CHESS_RELEASE_VERSION}")
    set(CPACK_DEBIAN_PACKAGE_VERSION "${_native_package_version}")
    set(CPACK_DEBIAN_PACKAGE_SECTION "games")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "qt6-qpa-plugins, qml6-module-qtmultimedia, qml6-module-qtquick-controls, qml6-module-qtquick-dialogs, qml6-module-qtquick-layouts, qml6-module-qtquick-shapes, qml6-module-qtqml-workerscript")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_RPM_PACKAGE_VERSION "${_native_package_version}")
    set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
    set(CPACK_RPM_PACKAGE_LICENSE "MIT")
    set(CPACK_RPM_PACKAGE_REQUIRES
        "qt6-qtbase-gui, qt6-qtdeclarative, qt6-qtmultimedia")
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION "/usr/share/applications" "/usr/share/pixmaps")
    include(CPack)
endif()

# ------------------------------------------------------------
# Engine benchmark target (no GUI or Qt dependency)
# ------------------------------------------------------------
if(CHESS_BUILD_ENGINE_BENCH)
    add_executable(chess_engine_bench
        tools/engine_bench.cpp
        src/engine/nnue_reference.cpp
    )
    target_include_directories(chess_engine_bench PRIVATE include)
    target_link_libraries(chess_engine_bench PRIVATE chess_engine_core)

    if(CHESS_ENABLE_WARNINGS)
        if(MSVC)
            target_compile_options(chess_engine_bench PRIVATE /W4)
        else()
            target_compile_options(chess_engine_bench PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endif()

    if(WIN32 AND CHESS_WINDOWS_FORCE_STATIC_GNU_RUNTIME AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_link_options(chess_engine_bench PRIVATE -static -static-libgcc)
    endif()
endif()

if(BUILD_TESTING AND CHESS_BUILD_ENGINE_BENCH AND CHESS_ENABLE_ENGINE_TESTS)
    add_test(
        NAME engine_bench_quick
        COMMAND chess_engine_bench --quick
    )
    add_test(NAME engine_perft COMMAND chess_engine_bench --perft)
endif()

if(BUILD_TESTING AND CHESS_BUILD_STORAGE_TESTS)
    add_executable(chess_storage_tests
        tools/storage_tests.cpp
        src/core/game_state.cpp
        ${CHESS_STORAGE_SOURCES}
    )
    target_include_directories(chess_storage_tests PRIVATE include)
    target_link_libraries(chess_storage_tests PRIVATE chess_engine_core)
    if(WIN32)
        target_link_libraries(chess_storage_tests PRIVATE crypt32 shell32 ole32 uuid)
    endif()
    if(CHESS_ENABLE_WARNINGS)
        if(MSVC)
            target_compile_options(chess_storage_tests PRIVATE /W4)
        else()
            target_compile_options(chess_storage_tests PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endif()
    add_test(NAME settings_persistence
        COMMAND ${CMAKE_COMMAND}
            -DCHESS_STORAGE_TEST_EXE=$<TARGET_FILE:chess_storage_tests>
            -DCHESS_TEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/storage-tests
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/run_storage_tests.cmake)
endif()

if(BUILD_TESTING AND WIN32)
    foreach(_fixture IN ITEMS optional system app)
        add_library(chess_runtime_${_fixture} SHARED tools/runtime_fixture.cpp)
        string(TOUPPER "${_fixture}" _fixture_kind)
        target_compile_definitions(chess_runtime_${_fixture} PRIVATE CHESS_RUNTIME_${_fixture_kind})
        set_target_properties(chess_runtime_${_fixture} PROPERTIES
            PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/runtime-fixture")
    endforeach()
    target_link_libraries(chess_runtime_system PRIVATE chess_runtime_optional)
    add_executable(chess_runtime_probe tools/runtime_fixture.cpp)
    target_link_libraries(chess_runtime_probe PRIVATE chess_runtime_system chess_runtime_app)
    set_target_properties(chess_runtime_probe PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/runtime-fixture")
    add_test(NAME windows_runtime_packaging
        COMMAND ${CMAKE_COMMAND}
            -DCHESS_TEST_EXE=$<TARGET_FILE:chess_runtime_probe>
            -DCHESS_TEST_SYSTEM_DLL=$<TARGET_FILE:chess_runtime_system>
            -DCHESS_TEST_APP_DLL=$<TARGET_FILE:chess_runtime_app>
            -DCHESS_TEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/runtime-tests
            -DCHESS_COMPILER_ID=${CMAKE_CXX_COMPILER_ID}
            -DCHESS_OBJDUMP=${CMAKE_OBJDUMP}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/run_runtime_tests.cmake)
endif()

if(CHESS_ENGINE_RELEASE_IPO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT chess_ipo_supported OUTPUT chess_ipo_error LANGUAGES CXX)
    if(NOT chess_ipo_supported)
        message(FATAL_ERROR "The toolchain cannot enable engine IPO: ${chess_ipo_error}")
    endif()
    foreach(target chess_engine_core chess_engine_bench chess37_uci chess_app chess_session)
        if(TARGET ${target})
            set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
        endif()
    endforeach()
endif()
