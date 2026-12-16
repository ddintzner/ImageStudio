set(KRITA_PATHSDOCKER_SOURCES
    pathsdocker.cpp
    PathsDockerDock.cpp
)
kis_add_library(kritapathsdocker MODULE ${KRITA_PATHSDOCKER_SOURCES})
target_link_libraries(kritapathsdocker kritaui)
install(TARGETS kritapathsdocker  DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
