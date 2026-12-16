set(kritahistorydocker_SOURCES
    History.h
    History.cpp
    HistoryDock.h
    HistoryDock.cpp
    HistoryModel.h
    HistoryModel.cpp
)

kis_add_library(kritahistorydocker MODULE ${kritahistorydocker_SOURCES})
target_link_libraries(kritahistorydocker kritaimage kritaui Qt${QT_MAJOR_VERSION}::Svg)
install(TARGETS kritahistorydocker  DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
