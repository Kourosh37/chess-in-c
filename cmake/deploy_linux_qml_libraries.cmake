# Distribution QML plugins may rely on the system loader cache without an
# original RUNPATH. Resolve their Qt libraries against the SDK before the
# generic deploy tool scans the staged, relocatable plugins.
file(GLOB_RECURSE _qml_modules "${QT_DEPLOY_PREFIX}/${QT_DEPLOY_QML_DIR}/*.so")
if(_qml_modules)
    file(GET_RUNTIME_DEPENDENCIES
        MODULES ${_qml_modules}
        DIRECTORIES "${CHESS_QT_LIBRARY_DIR}"
        POST_INCLUDE_REGEXES "libQt6[^/]*[.]so"
        POST_EXCLUDE_REGEXES ".*"
        CONFLICTING_DEPENDENCIES_PREFIX _qml_conflicts
        RESOLVED_DEPENDENCIES_VAR _qml_libraries
        UNRESOLVED_DEPENDENCIES_VAR _qml_unresolved)
    list(FILTER _qml_unresolved INCLUDE REGEX "^libQt6")
    if(_qml_unresolved)
        message(FATAL_ERROR "Could not resolve required Qt QML libraries: ${_qml_unresolved}")
    endif()
    set(_qt_library_names ${_qml_conflicts_FILENAMES})
    foreach(_library IN LISTS _qml_libraries)
        get_filename_component(_name "${_library}" NAME)
        list(APPEND _qt_library_names "${_name}")
    endforeach()
    list(REMOVE_DUPLICATES _qt_library_names)
    foreach(_name IN LISTS _qt_library_names)
        set(_library "${CHESS_QT_LIBRARY_DIR}/${_name}")
        if(NOT EXISTS "${_library}")
            message(FATAL_ERROR "Qt QML dependency ${_name} is missing from the selected Qt SDK")
        endif()
        file(INSTALL "${_library}" DESTINATION "${CMAKE_INSTALL_PREFIX}/${QT_DEPLOY_LIB_DIR}"
            FOLLOW_SYMLINK_CHAIN)
    endforeach()
endif()


# The upstream Linux SDK can provide ICU next to lib/ rather than inside it.
# Keep the ICU ABI that the selected Qt build uses in the portable bundle.
get_filename_component(_qt_sdk_dir "${CHESS_QT_LIBRARY_DIR}" DIRECTORY)
foreach(_dir IN ITEMS "${CHESS_QT_LIBRARY_DIR}" "${_qt_sdk_dir}")
    file(GLOB _sdk_icu
        "${_dir}/libicudata.so.[0-9]*"
        "${_dir}/libicui18n.so.[0-9]*"
        "${_dir}/libicuuc.so.[0-9]*")
    foreach(_library IN LISTS _sdk_icu)
        if(EXISTS "${_library}")
            file(INSTALL "${_library}" DESTINATION "${CMAKE_INSTALL_PREFIX}/${QT_DEPLOY_LIB_DIR}"
                FOLLOW_SYMLINK_CHAIN)
        endif()
    endforeach()
endforeach()
