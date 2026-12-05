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
        RESOLVED_DEPENDENCIES_VAR _qml_libraries
        UNRESOLVED_DEPENDENCIES_VAR _qml_unresolved)
    list(FILTER _qml_unresolved INCLUDE REGEX "^libQt6")
    if(_qml_unresolved)
        message(FATAL_ERROR "Could not resolve required Qt QML libraries: ${_qml_unresolved}")
    endif()
    foreach(_library IN LISTS _qml_libraries)
        file(INSTALL "${_library}" DESTINATION "${CMAKE_INSTALL_PREFIX}/${QT_DEPLOY_LIB_DIR}"
            FOLLOW_SYMLINK_CHAIN)
    endforeach()
endif()
