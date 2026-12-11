"""Photoshop 2019-style menu bar for ImageStudio.

This file is the single source for the <MenuBar> block of krita/krita5.xmlgui
and for krita/imagestudio_planned.action (greyed-out placeholders for commands
that are not built yet). Regenerate both with:

    python3 tools/parity/build_menus.py

Item kinds:
    A("action_name")                 existing action
    P("id", "Text", "Shortcut")      planned command, shown disabled
    M("name", "Text", [items])       submenu
    SEP                              separator
    RAW("<xml/>")                    raw xmlgui element (Merge, MergeLocal)

Names are our own wherever Photoshop uses a branded feature name.
"""

SEP = ("sep",)


def A(name):
    return ("a", name)


def P(pid, text, shortcut="", note=""):
    return ("p", "is_planned_" + pid, text, shortcut, note)


def M(name, text, items):
    return ("m", name, text, items)


def RAW(xml):
    return ("raw", xml)


FILE = M("file", "&File", [
    A("file_new"), A("file_open"),
    P("browse_files", "&Browse Files...", "Ctrl+Alt+O"),
    P("open_as", "Open &As...", "Ctrl+Alt+Shift+O"),
    P("open_as_embedded", "Open as Embedded Object..."),
    A("file_open_recent"),
    SEP,
    A("file_close"), A("file_close_all"),
    P("close_others", "Close Others", "Ctrl+Alt+P"),
    A("file_save"), A("file_save_as"),
    A("is_save_copy"),
    A("is_revert"),
    SEP,
    M("file_export_menu", "&Export", [
        A("is_quick_export"),
        A("is_export_as"),
        SEP,
        A("is_export_preferences"),
        SEP,
        P("save_for_web", "Save for &Web (Legacy)...", "Ctrl+Alt+Shift+S"),
        SEP,
        P("artboards_to_files", "Artboards to Files..."),
        P("artboards_to_pdf", "Artboards to PDF..."),
        P("layer_comps_to_files", "Layer Comps to Files..."),
        P("layer_comps_to_pdf", "Layer Comps to PDF..."),
        A("export_layers"),
        P("color_lookup_tables", "Color Lookup Tables..."),
        SEP,
        P("data_sets_as_files", "Data Sets as Files..."),
        P("paths_to_illustrator", "Paths to Illustrator..."),
        A("render_animation"),
        P("zoomify", "Zoomify..."),
    ]),
    SEP,
    A("import_layer_from_file"),
    P("place_linked", "Place &Linked..."),
    SEP,
    M("file_automate", "A&utomate", [
        P("batch", "&Batch..."),
        P("crop_straighten", "Crop and Straighten Photos"),
        P("fit_image", "&Fit Image..."),
    ]),
    M("scripts", "S&cripts", [
        P("image_processor", "Image Processor..."),
        P("delete_empty_layers", "Delete All Empty Layers"),
        P("flatten_layer_effects", "Flatten All Layer Effects"),
        P("flatten_masks", "Flatten All Masks"),
        SEP,
        P("script_events_manager", "Script Events Manager..."),
        SEP,
        P("load_files_into_stack", "Load Files into Stack..."),
        P("statistics", "Statistics..."),
        SEP,
        A("is_scripts_browse"),
    ]),
    M("file_import_menu", "&Import", [
        A("file_import_file"),
        A("file_import_animation"), A("file_import_video_animation"),
    ]),
    SEP,
    A("file_documentinfo"),
    SEP,
    P("print", "&Print...", "Ctrl+P"),
    P("print_one_copy", "Print One Cop&y", "Ctrl+Alt+Shift+P"),
    SEP,
    M("file_more", "&More", [
        A("save_incremental_version"), A("save_incremental_backup"),
        SEP,
        A("file_sessions"), A("create_template"),
    ]),
    SEP,
    A("file_quit"),
])

EDIT = M("edit", "&Edit", [
    A("edit_undo"), A("edit_redo"),
    A("is_toggle_last_state"),
    SEP,
    P("fade", "&Fade...", "Ctrl+Shift+F"),
    SEP,
    A("edit_cut"), A("edit_copy"), A("copy_merged"), A("edit_paste"),
    M("paste_special", "Paste &Special", [
        P("paste_in_place", "Paste in &Place", "Ctrl+Shift+V"),
        P("paste_into_selection", "Paste &Into", "Ctrl+Alt+Shift+V"),
        P("paste_outside", "Paste &Outside"),
        SEP,
        A("paste_into"), A("paste_at"), A("paste_new"), A("paste_as_reference"),
        A("paste_shape_style"),
        SEP,
        A("cut_sharp"), A("copy_sharp"),
    ]),
    A("clear"),
    SEP,
    A("command_bar_open"),
    P("check_spelling", "Check Spelling..."),
    P("find_replace_text", "Find and Replace Text..."),
    SEP,
    P("fill", "F&ill...", "Shift+F5"),
    A("stroke_selection"),
    M("fill_special", "Quick Fill", [
        A("fill_selection_foreground_color"), A("fill_selection_background_color"),
        A("fill_selection_pattern"),
        SEP,
        A("fill_selection_foreground_color_opacity"),
        A("fill_selection_background_color_opacity"),
        A("fill_selection_pattern_opacity"),
        SEP,
        A("stroke_shapes"),
    ]),
    SEP,
    P("puppet_warp", "Puppet Warp"),
    P("perspective_warp", "Perspective Warp"),
    A("KisToolTransform"),
    M("edit_transform", "&Transform", [
        P("transform_again", "&Again", "Ctrl+Shift+T"),
        SEP,
        A("KisToolTransformScale"), A("KisToolTransformRotate"), A("KisToolTransformSkew"),
        A("KisToolTransformDistort"), A("KisToolTransformPerspective"), A("KisToolTransformWarp"),
        A("KisToolTransformCage"), A("KisToolTransformMesh"),
        SEP,
        A("rotateLayer180"), A("rotateLayerCW90"), A("rotateLayerCCW90"),
        SEP,
        A("mirrorNodeX"), A("mirrorNodeY"),
    ]),
    P("auto_align_layers", "Auto-Align Layers..."),
    P("auto_blend_layers", "Auto-Blend Layers..."),
    SEP,
    A("is_define_brush_preset"),
    P("define_pattern", "Define Pattern..."),
    P("define_custom_shape", "Define Custom Shape..."),
    SEP,
    M("edit_purge", "Pur&ge", [A("is_purge_histories"), A("purge_unused_image_data")]),
    SEP,
    M("edit_presets", "Presets", [A("manage_resources"), A("manage_bundles")]),
    SEP,
    P("color_settings", "Color Settings...", "Ctrl+Shift+K"),
    A("assign_profile_to_image"),
    A("imagecolorspaceconversion"),
    SEP,
    A("options_configure_keybinding"),
    P("menus_editor", "&Menus...", "Ctrl+Alt+Shift+M"),
    A("edit_toolbar"),
    M("preferences", "Pre&ferences", [
        A("options_configure"),
        SEP,
        A("theme_menu"), A("style_menu"), A("change_interface_scale"),
        A("switch_application_language"), A("settings_active_author"),
        SEP,
        A("options_configure_toolbars"),
        RAW('<Merge name="StandardToolBarMenuHandler" />'),
        A("lock_toolbars"),
        SEP,
        # Krita's supporter bundles, donations and subscriptions are left out:
        # they raise money for Krita, not ImageStudio.
        A("reset_configurations"),
    ]),
    SEP,
    M("edit_more", "&More", [
        A("copy_layer_style"), A("paste_layer_style"), A("delete"),
        SEP,
        A("sample_screen_color"), A("sample_screen_color_real_canvas"),
    ]),
])

ADJUSTMENTS = M("image_adjustments", "&Adjustments", [
    A("krita_filter_is_brightness_contrast"),
    A("krita_filter_levels"), A("krita_filter_perchannel"),
    A("krita_filter_is_exposure"),
    SEP,
    A("krita_filter_is_vibrance"),
    A("krita_filter_is_hue_saturation"), A("krita_filter_colorbalance"),
    A("krita_filter_is_black_white"),
    A("krita_filter_is_photo_filter"),
    A("krita_filter_is_channel_mixer"),
    A("krita_filter_is_color_lookup"),
    SEP,
    A("krita_filter_invert"), A("krita_filter_posterize"), A("krita_filter_threshold"),
    A("krita_filter_gradientmap"),
    A("krita_filter_is_selective_color"),
    SEP,
    P("shadows_highlights", "Shadows/Highlights..."),
    P("hdr_toning", "HDR Toning..."),
    SEP,
    A("krita_filter_desaturate"),
    P("match_color", "Match Color..."),
    P("replace_color", "Replace Color..."),
    P("equalize", "Equalize"),
    SEP,
    M("adjustments_more", "&More", [
        A("krita_filter_crosschannel"), A("krita_filter_asc-cdl"),
        A("krita_filter_dodge"), A("krita_filter_burn"),
        A("krita_filter_hsvadjustment"),
        SEP,
        A("color_filters"),
    ]),
])

IMAGE = M("Image", "&Image", [
    M("image_mode", "&Mode", [
        P("mode_bitmap", "&Bitmap..."),
        P("mode_grayscale", "&Grayscale"),
        P("mode_indexed", "&Indexed Color..."),
        P("mode_rgb", "&RGB Color"),
        P("mode_cmyk", "&CMYK Color"),
        P("mode_lab", "&Lab Color"),
        SEP,
        P("mode_8bit", "8 Bits/Channel"),
        P("mode_16bit", "16 Bits/Channel"),
        P("mode_32bit", "32 Bits/Channel"),
        SEP,
        A("imagecolorspaceconversion"),
    ]),
    SEP,
    ADJUSTMENTS,
    SEP,
    P("auto_tone", "Auto &Tone", "Ctrl+Shift+L"),
    A("krita_filter_autocontrast"),
    P("auto_color", "Auto C&olor", "Ctrl+Shift+B"),
    SEP,
    A("imagesize"), A("canvassize"),
    M("image_rotation", "Image R&otation", [
        A("rotateImage180"), A("rotateImageCW90"), A("rotateImageCCW90"), A("rotateimage"),
        SEP,
        A("mirrorImageHorizontal"), A("mirrorImageVertical"),
    ]),
    A("resizeimagetoselection"),
    A("is_trim"),
    A("is_reveal_all"),
    SEP,
    A("create_copy"),
    P("apply_image", "Appl&y Image..."),
    P("calculations", "Calculations..."),
    SEP,
    M("image_more", "&More", [
        A("image_properties"), A("image_color"),
        SEP,
        A("trim_to_image"), A("resizeimagetolayer"),
        A("shearimage"), A("offsetimage"),
        SEP,
        A("imagesplit"), A("waveletdecompose"), A("separate"),
    ]),
])

LAYER = M("Layer", "&Layer", [
    M("LayerNew", "&New", [
        A("is_new_layer"),
        P("background_from_layer", "&Background from Layer"),
        A("add_new_group_layer"),
        A("create_quick_group"),
        SEP,
        A("copy_selection_to_new_layer"), A("cut_selection_to_new_layer"),
        SEP,
        A("add_new_shape_layer"), A("add_new_clone_layer"), A("add_new_file_layer"),
        A("new_from_visible"),
    ]),
    A("is_copy_css"),
    A("is_copy_svg"),
    A("is_duplicate_layer"),
    M("layer_delete", "De&lete", [
        A("remove_layer"),
        P("delete_hidden_layers", "&Hidden Layers"),
    ]),
    SEP,
    A("is_layer_quick_export"),
    A("is_layer_export_as"),
    SEP,
    A("RenameCurrentLayer"), A("layer_properties"),
    M("layer_style_menu", "Layer St&yle", [
        A("layer_style"),
        SEP,
        A("copy_layer_style"), A("paste_layer_style"),
        P("clear_layer_style", "&Clear Layer Style"),
    ]),
    SEP,
    A("add_new_fill_layer"),
    A("add_new_adjustment_layer"),
    P("layer_content_options", "Layer Co&ntent Options..."),
    SEP,
    M("layer_mask", "Layer &Mask", [
        P("mask_reveal_all", "&Reveal All"),
        P("mask_hide_all", "&Hide All"),
        P("mask_reveal_selection", "Reveal &Selection"),
        P("mask_hide_selection", "Hi&de Selection"),
        SEP,
        A("is_mask_delete"),
        A("is_mask_apply"),
        SEP,
        A("is_mask_disable"),
        A("is_mask_unlink"),
        SEP,
        A("add_new_transparency_mask"), A("add_new_filter_mask"), A("add_new_colorize_mask"),
        A("add_new_transform_mask"), A("add_new_selection_mask"),
        A("add_new_fast_color_overlay_mask"),
    ]),
    P("vector_mask", "&Vector Mask"),
    A("toggle_layer_inherit_alpha"),
    SEP,
    M("layer_embedded_objects", "Embedded Ob&jects", [
        P("convert_to_embedded_object", "&Convert to Embedded Object"),
        P("edit_embedded_contents", "&Edit Contents"),
    ]),
    M("layer_rasterize", "Rasteri&ze", [A("convert_to_paint_layer")]),
    SEP,
    A("quick_ungroup"),
    A("toggle_layer_visibility"),
    SEP,
    M("layer_arrange", "&Arrange", [
        A("is_bring_to_front"),
        A("move_layer_up"), A("move_layer_down"),
        A("is_send_to_back"),
        SEP,
        P("reverse_layers", "&Reverse"),
    ]),
    M("layer_align", "A&lign", [
        P("align_top", "&Top Edges"), P("align_vcenter", "&Vertical Centers"),
        P("align_bottom", "&Bottom Edges"), SEP,
        P("align_left", "&Left Edges"), P("align_hcenter", "&Horizontal Centers"),
        P("align_right", "&Right Edges"),
    ]),
    M("layer_distribute", "Distri&bute", [
        P("distribute_top", "&Top Edges"), P("distribute_vcenter", "&Vertical Centers"),
        P("distribute_bottom", "&Bottom Edges"), SEP,
        P("distribute_left", "&Left Edges"), P("distribute_hcenter", "&Horizontal Centers"),
        P("distribute_right", "&Right Edges"),
    ]),
    SEP,
    A("toggle_layer_lock"), A("toggle_layer_alpha_lock"),
    SEP,
    P("link_layers", "Lin&k Layers"),
    P("select_linked_layers", "Select Linked Layers"),
    SEP,
    A("merge_layer"),
    A("is_merge_visible"),
    A("flatten_image"),
    SEP,
    M("layer_matting", "Matting", [
        P("defringe", "&Defringe..."),
        P("remove_black_matte", "Remove &Black Matte"),
        P("remove_white_matte", "Remove &White Matte"),
    ]),
    SEP,
    M("layer_more", "&More", [
        A("cut_layer_clipboard"), A("copy_layer_clipboard"), A("paste_layer_from_clipboard"),
        SEP,
        M("LayerImportExport", "&Import/Export", [
            A("save_node_as_image"), A("save_vector_node_to_svg"), A("save_groups_as_images"),
            SEP,
            M("LayerImportAs", "Import", [
                A("import_layer_as_paint_layer"), A("import_layer_as_transparency_mask"),
                A("import_layer_as_filter_mask"), A("import_layer_as_selection_mask"),
            ]),
        ]),
        M("LayerConvert", "&Convert", [
            A("convert_to_transparency_mask"), A("convert_to_filter_mask"),
            A("convert_to_selection_mask"), A("convert_to_file_layer"),
            A("convert_group_to_animated"), A("layercolorspaceconversion"),
        ]),
        M("LayerTransform", "&Transform", [
            A("layersize"), A("rotatelayer"), A("shearlayer"), A("offsetlayer"),
        ]),
        M("LayerTransformAll", "Transform &All Layers", [
            A("mirrorAllNodesX"), A("mirrorAllNodesY"), A("scaleAllLayers"),
            A("rotateAllLayers"), A("rotateAllLayersCW90"), A("rotateAllLayersCCW90"),
            A("rotateAllLayers180"), A("shearAllLayers"),
        ]),
        M("LayerSplit", "S&plit", [
            M("LayerSplitAlpha", "S&plit Alpha", [
                A("split_alpha_into_mask"), A("split_alpha_write"), A("split_alpha_save_merged"),
            ]),
            A("layersplit"), A("clones_array"),
        ]),
        SEP,
        A("flatten_layer"), A("merge_all_shape_layers"), A("merge_selected_layers"),
        SEP,
        A("EditLayerMetaData"), A("histogram"),
    ]),
])

SELECT = M("Select", "&Select", [
    A("select_all"), A("deselect"), A("reselect"), A("invert_selection"),
    SEP,
    A("select_all_layers"),
    P("deselect_layers", "D&eselect Layers"),
    P("find_layers", "Find Layers", "Ctrl+Alt+Shift+F"),
    A("is_isolate_layers"),
    SEP,
    A("colorrange"),
    P("focus_area", "Focus Area..."),
    P("subject", "Subject"),
    SEP,
    P("select_and_mask", "Select and Mask...", "Ctrl+Alt+R"),
    M("select_modify", "&Modify", [
        A("borderselection"), A("smoothselection"), A("growselection"),
        A("shrinkselection"), A("featherselection"),
    ]),
    SEP,
    P("grow", "&Grow"),
    A("similar"),
    SEP,
    A("selectionscale"),
    SEP,
    A("toggle_quick_mask"),
    SEP,
    A("is_load_selection"),
    A("is_save_selection"),
    SEP,
    M("select_more", "&More", [
        M("selectopaquemenu", "Select &Opaque", [
            A("selectopaque"), SEP,
            A("selectopaque_add"), A("selectopaque_subtract"), A("selectopaque_intersect"),
        ]),
        M("LayerSelect", "Select &Layers", [
            A("select_visible_layers"), A("select_invisible_layers"),
            A("select_locked_layers"), A("select_unlocked_layers"),
        ]),
        SEP,
        A("edit_selection"),
        A("convert_to_vector_selection"), A("convert_to_raster_selection"),
        A("convert_shapes_to_vector_selection"), A("convert_selection_to_shape"),
        SEP,
        A("toggle_display_selection"), A("show-global-selection-mask"),
        SEP,
        A("enable_sap"), A("configure_sap"),
    ]),
])

FILTER = M("Filter", "Filte&r", [
    A("filter_apply_again"),
    A("filter_apply_reprompt"),
    P("convert_smart_filters", "Con&vert for Smart Filters"),
    SEP,
    A("krita_filter_is_filter_gallery"),
    P("adaptive_wide_angle", "&Adaptive Wide Angle..."),
    P("camera_raw_filter", "Camera &Raw Filter..."),
    A("krita_filter_is_lens_correction"),
    A("KisToolTransformLiquify"),
    P("perspective_plane", "Perspective P&lane...", "Ctrl+Alt+V"),
    SEP,
    M("filter_3d", "&3D", [
        A("krita_filter_is_bump_map"), A("krita_filter_height to normal"),
    ]),
    M("filter_blur", "&Blur", [
        A("krita_filter_is_average"), A("krita_filter_blur"), A("krita_filter_is_blur_more"),
        A("krita_filter_is_box_blur"), A("krita_filter_gaussian blur"),
        A("krita_filter_is_lens_blur"), A("krita_filter_motion blur"), A("krita_filter_is_radial_blur"),
        A("krita_filter_is_shape_blur"), A("krita_filter_is_smart_blur"), A("krita_filter_is_surface_blur"),
    ]),
    M("filter_blur_gallery", "Blur Gall&ery", [
        A("krita_filter_is_field_blur"), A("krita_filter_is_iris_blur"),
        A("krita_filter_is_tilt_shift"), A("krita_filter_is_path_blur"),
        A("krita_filter_is_spin_blur"),
    ]),
    M("filter_distort", "&Distort", [
        A("krita_filter_is_displace"), A("krita_filter_is_pinch"),
        A("krita_filter_is_polar_coordinates"), A("krita_filter_is_ripple"),
        A("krita_filter_is_shear"), A("krita_filter_is_spherize"),
        A("krita_filter_is_twirl"), A("krita_filter_is_wave"), A("krita_filter_is_zigzag"),
    ]),
    M("filter_noise", "&Noise", [
        A("krita_filter_is_add_noise"), A("krita_filter_is_despeckle"), A("krita_filter_is_dust_scratches"),
        A("krita_filter_is_median"), A("krita_filter_is_reduce_noise"),
        SEP,
        A("krita_filter_gaussiannoisereducer"), A("krita_filter_waveletnoisereducer"),
    ]),
    M("filter_pixelate", "&Pixelate", [
        A("krita_filter_is_color_halftone"), A("krita_filter_is_crystallize"),
        A("krita_filter_is_facet"), A("krita_filter_is_fragment"), A("krita_filter_is_mezzotint"),
        A("krita_filter_pixelize"), A("krita_filter_is_pointillize"),
    ]),
    M("filter_render", "&Render", [
        A("krita_filter_is_flame"), A("krita_filter_is_picture_frame"), A("krita_filter_is_tree"),
        SEP,
        A("krita_filter_is_clouds"), A("krita_filter_is_difference_clouds"), A("krita_filter_is_fibers"),
        A("krita_filter_is_lens_flare"), A("krita_filter_is_lighting_effects"),
        SEP,
        A("krita_filter_phongbumpmap"), A("krita_filter_raindrops"),
    ]),
    M("filter_sharpen", "&Sharpen", [
        A("krita_filter_is_shake_reduction"),
        A("krita_filter_sharpen"), A("krita_filter_is_sharpen_edges"),
        A("krita_filter_is_sharpen_more"), A("krita_filter_is_smart_sharpen"), A("krita_filter_unsharp"),
    ]),
    M("filter_stylize", "St&ylize", [
        A("krita_filter_is_diffuse"), A("krita_filter_is_emboss"), A("krita_filter_is_extrude"),
        A("krita_filter_is_find_edges"), A("krita_filter_is_oil_paint"), A("krita_filter_is_solarize"),
        A("krita_filter_is_tiles"), A("krita_filter_is_trace_contour"), A("krita_filter_is_wind"),
    ]),
    M("filter_video", "&Video", [A("krita_filter_is_deinterlace"), A("krita_filter_is_ntsc_colors")]),
    M("filter_other", "&Other", [
        A("krita_filter_is_custom"), A("krita_filter_gaussianhighpass"), A("krita_filter_is_hsb_hsl"),
        A("krita_filter_is_maximum"), A("krita_filter_is_minimum"), A("krita_filter_is_offset"),
    ]),
    SEP,
    M("filter_more", "&More Filters", [
        A("artistic_filters"), A("blur_filters"), A("color_filters"), A("decor_filters"),
        A("edge_filters"), A("emboss_filters"), A("enhance_filters"), A("map_filters"),
        A("nonphotorealistic_filters"), A("other_filters"), A("adjust_filters"),
    ]),
    SEP,
    A("QMic"), A("QMicAgain"),
])

VIEW = M("view", "&View", [
    P("proof_setup", "Proof Setup"),
    A("softProof"), A("gamutCheck"),
    SEP,
    A("view_zoom_in"), A("view_zoom_out"), A("zoom_to_fit"), A("zoom_to_100pct"),
    P("zoom_200", "200%"),
    A("view_print_size"),
    A("mirror_canvas"),
    SEP,
    M("view_screen_mode", "Scr&een Mode", [
        A("cycle_screen_mode"), A("fullscreen"), A("view_show_canvas_only"),
    ]),
    SEP,
    P("extras", "E&xtras", "", "Ctrl+H stays on Show Selection Edges until Extras is built"),
    M("view_show", "S&how", [
        P("show_layer_edges", "&Layer Edges"),
        A("toggle_display_selection"),
        A("is_show_target_path"),
        A("view_grid"), A("view_show_guides"), A("view_pixel_grid"),
        SEP,
        A("view_toggle_painting_assistants"), A("view_toggle_assistant_previews"),
        A("view_toggle_reference_images"),
    ]),
    SEP,
    A("view_ruler"),
    SEP,
    P("snap", "Snap", "", "Ctrl+Shift+; stays on Snap to Grid until Snap is built"),
    M("SnapTo", "Snap To", [
        A("view_snap_to_guides"), A("view_snap_to_grid"), A("view_snap_to_pixel"),
        A("view_snap_orthogonal"), A("view_snap_node"), A("view_snap_extension"),
        A("view_snap_intersection"), A("view_snap_bounding_box"), A("view_snap_image_bounds"),
        A("view_snap_image_center"),
    ]),
    SEP,
    A("view_lock_guides"),
    P("clear_guides", "Clea&r Guides"),
    P("new_guide", "New Gui&de..."),
    P("new_guide_layout", "New Guide Layout..."),
    SEP,
    M("view_more", "&More", [
        A("rulers_track_mouse"), A("showStatusBar"),
        SEP,
        A("wrap_around_mode"),
        M("wrap_around_mode_direction", "Wrap Around Mode Direction", [
            A("wrap_around_hv_axis"), A("wrap_around_h_axis"), A("wrap_around_v_axis"),
        ]),
        A("level_of_detail_mode"), A("view_detached_canvas"),
        SEP,
        M("ZoomRotateMirror", "&Zoom, Rotate, and Mirror", [
            A("zoom_to_fit_width"), A("zoom_to_fit_height"),
            SEP,
            A("rotate_canvas_right"), A("rotate_canvas_left"), A("reset_canvas_rotation"),
            SEP,
            A("mirror_canvas_around_cursor"), A("mirror_canvas_around_canvas"),
            SEP,
            A("reset_display"),
        ]),
        SEP,
        A("view_palette_action_menu"), A("refresh_canvas"),
    ]),
])

HELP = M("help", "&Help", [
    # Photoshop 2019/2025 Help menu, own names. Account, sign-out, generative
    # AI and Updates items are left out on purpose (Dk, 2026-12-04).
    A("help_contents"),
    P("hands_on_tutorials", "Hands-on Tutorials..."),
    A("help_whats_new"),
    A("help_about_app"),
    A("help_about_plugins"),
    SEP,
    A("sysinfo"), A("help_gpu_compatibility"), A("help_save_performance_report"),
    SEP,
    RAW("<MergeLocal/>"),
    A("help_report_bug"), A("buginfo"), A("crashlog"), A("color_management_report"),
    A("logcatdump"),
])

# The Window menu is built in code (KisMainWindow::updateWindowMenu).
MENUBAR = [FILE, EDIT, IMAGE, LAYER, SELECT, FILTER, VIEW, ("a", "window"), HELP]

TOP_LEVEL_ORDER = ["File", "Edit", "Image", "Layer", "Select", "Filter", "View", "Window", "Help"]
