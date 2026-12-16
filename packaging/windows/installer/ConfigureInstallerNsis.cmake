configure_file(
    ${CMAKE_CURRENT_LIST_DIR}/MakeInstallerNsis.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/MakeinstallerNsis.cmake
    @ONLY
)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/MakeinstallerNsis.cmake
    DESTINATION ${CMAKE_INSTALL_PREFIX}
)

install(FILES ${CMAKE_CURRENT_LIST_DIR}/installer_imagestudio.nsi
              ${CMAKE_CURRENT_LIST_DIR}/imagestudio_versions_detect.nsh
              ${CMAKE_CURRENT_LIST_DIR}/imagestudio_file_associations.nsh
              ${CMAKE_CURRENT_LIST_DIR}/imagestudio_ui.nsh
              ${CMAKE_CURRENT_LIST_DIR}/license_gpl-3.0.rtf
    DESTINATION ${CMAKE_INSTALL_PREFIX}/installer
)

install(FILES ${CMAKE_CURRENT_LIST_DIR}/include/FileExists2.nsh
              ${CMAKE_CURRENT_LIST_DIR}/include/IsFileInUse.nsh
    DESTINATION ${CMAKE_INSTALL_PREFIX}/installer/include
)

install(
    FILES
        ${CMAKE_CURRENT_LIST_DIR}/translations/English.nsh
    DESTINATION ${CMAKE_INSTALL_PREFIX}/installer/translations
)
