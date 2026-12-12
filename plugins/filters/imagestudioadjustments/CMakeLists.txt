set(kritaimagestudioadjustments_SOURCES
    IsAdjustmentFilters.cpp
    IsAdjustmentConfigWidget.cpp
    IsHueSaturationWidget.cpp
    IsColorMath.cpp
    IsOffsetFilter.cpp
    IsPsFilters.cpp
    IsBlurFilters.cpp
    IsSmallFilters.cpp
    IsDistortFilters.cpp
    IsMediumFilters.cpp
    IsBlurGallery.cpp
    IsGalleryEffects.cpp
    IsFilterGallery.cpp
    IsBigFilters.cpp
    IsRenderFilters.cpp
    IsLiquifyEngine.cpp
    IsLiquify.cpp
    IsLiquifyDialog.cpp
    IsPerspectiveEngine.cpp
    IsPerspectivePlane.cpp
    IsWideAngleEngine.cpp
    IsAdaptiveWideAngle.cpp
    IsRawDevelopFilter.cpp
)
kis_add_library(kritaimagestudioadjustments MODULE ${kritaimagestudioadjustments_SOURCES})
target_link_libraries(kritaimagestudioadjustments kritaui Eigen3::Eigen)
install(TARGETS kritaimagestudioadjustments DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES imagestudioadjustments.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
