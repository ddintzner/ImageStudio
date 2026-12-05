set(KRITA_BRUSHSETTINGS_SOURCES
    BrushSettingsPlugin.cpp
    BrushSettingsDock.cpp
    BrushSettingsPanel.cpp
    BrushSettingsWidgets.cpp
    BrushesDock.cpp
    BrushesPanel.cpp
    BrushStrokeRenderer.cpp
)

kis_add_library(kritabrushsettings MODULE ${KRITA_BRUSHSETTINGS_SOURCES})
target_link_libraries(kritabrushsettings kritaui kritalibbrush kritaresources kritaresourcewidgets kritawidgetutils)
install(TARGETS kritabrushsettings DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES brushsettings.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
