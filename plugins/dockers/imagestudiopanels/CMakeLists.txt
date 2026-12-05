set(KRITA_IMAGESTUDIOPANELS_SOURCES
    IsPanelsPlugin.cpp
    IsPanelCommon.cpp
    IsInfoDock.cpp
    IsPropertiesDock.cpp
    IsTypeProperties.cpp
    IsShapeProperties.cpp
    IsAdjustmentsDock.cpp
    IsColorPanel.cpp
    IsColorDock.cpp
)

kis_add_library(kritaimagestudiopanels MODULE ${KRITA_IMAGESTUDIOPANELS_SOURCES})
target_link_libraries(kritaimagestudiopanels kritaui Qt${QT_MAJOR_VERSION}::Svg)
install(TARGETS kritaimagestudiopanels DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
