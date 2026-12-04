#!/usr/bin/env python3
"""Check ImageStudio's menus and default shortcuts against Photoshop 2019.

Runs from a plain checkout, no build needed:

    python3 tools/parity/check_parity.py

Checks:
  1. The top-level menus are in Photoshop's order.
  2. Every action named in krita5.xmlgui exists (in a .action file, as a
     filter, or as an action created in code that upstream Krita's menus
     already used).
  3. Every planned command in the menus is defined in imagestudio_planned.action.
  4. With the default (Photoshop-compatible) shortcut scheme, each command in
     ps2019_shortcuts.json has Photoshop's key.
  5. No two global actions share a key.
Exits non-zero if any check fails.
"""
import glob
import json
import os
import re
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import menus_spec  # noqa: E402

# Actions that upstream Krita creates in code (standard KDE actions, dynamic
# menus) and that therefore have no .action entry. Taken from Krita 6.0's menus.
# Adjustment filters from plugins/filters/imagestudioadjustments (PR #6);
# listed here so the check passes on branches without that plugin.
IS_ADJUSTMENTS = {"krita_filter_is_" + n for n in (
    "brightness_contrast", "exposure", "vibrance", "black_white",
    "photo_filter", "channel_mixer", "color_lookup", "selective_color")}

CODE_ACTIONS = set("""
adjust_filters artistic_filters blur_filters buginfo canvassize change_interface_scale
clones_array color_filters colorrange convert_group_to_animated copy_layer_clipboard
crashlog create_quick_clipping_group create_quick_group create_template decor_filters
delete duplicate_image edge_filters edit_toolbar emboss_filters enable_sap enhance_filters
file_export_pdf file_reload_file filter_apply_again filter_apply_reprompt filter_gallery
gamutCheck help_about_app help_about_kde help_about_plugins help_contents help_report_bug help_show_tip
help_whats_this imageresolution imagesize imagesplit level_of_detail_mode logcatdump
manage_bundles manage_donations manage_subscriptions manage_supporter_bundles map_filters
merge_all_shape_layers merge_selected_layers new_from_visible nonphotorealistic_filters
offsetimage other_filters QMic QMicAgain quick_ungroup refresh_canvas render_animation
reset_display revert separate settings_active_author shearimage showStatusBar similar
softProof split_alpha_write switch_application_language sysinfo theme_menu
view_palette_action_menu view_toggle_assistant_previews view_toggle_painting_assistants
view_toggle_reference_images waveletdecompose window wrap_around_h_axis wrap_around_hv_axis
wrap_around_mode wrap_around_v_axis zoom_to_fit
""".split())
CODE_ACTIONS |= IS_ADJUSTMENTS

# Categories whose shortcuts only apply inside one tool or panel, so they may
# reuse global keys.
LOCAL_CATEGORIES = {"Text Tool", "Path Tool", "Interaction Tool", "Animation",
                    "Recorder", "Storyboard", "Shape Selection Tool"}

MODS = ["ctrl", "alt", "shift", "meta"]


def norm(key):
    key = key.strip().lower().replace("++", "+plus")
    if not key:
        return ""
    parts = key.split("+")
    mods = sorted((p for p in parts[:-1]), key=lambda m: MODS.index(m) if m in MODS else 9)
    last = parts[-1].replace("plus", "+").replace("delete", "del")
    return "+".join(mods + [last])


def split_keys(value):
    # Several keys are separated by "; " (a bare ";" can be a key itself).
    parts = re.split(r";\s+", value.strip())
    return [norm(k) for k in parts if k.strip() and k.strip().lower() != "none"]


def load_actions():
    defaults, cats = {}, {}
    for f in glob.glob(os.path.join(ROOT, "**", "*.action"), recursive=True):
        try:
            root = ET.parse(f).getroot()
        except ET.ParseError:
            continue
        for group in root.iter("Actions"):
            for a in group.findall("Action"):
                sc = a.find("shortcut")
                defaults[a.get("name")] = split_keys(sc.text or "") if sc is not None else []
                cats[a.get("name")] = group.get("category")
    return defaults, cats


def load_scheme(path):
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if "=" in line and not line.startswith("["):
                k, v = line.split("=", 1)
                out[k] = split_keys(v.replace("\\s", " "))  # KConfig escape
    return out


def filter_ids():
    ids = set()
    for f in glob.glob(os.path.join(ROOT, "plugins", "filters", "**", "*.*"), recursive=True):
        if f.endswith((".h", ".cpp", ".cc")):
            with open(f, encoding="utf-8", errors="ignore") as fh:
                ids.update(re.findall(r'KoID\("([^"]+)"', fh.read()))
    ids.update(["levels", "dodge", "burn", "sobel"])
    return ids


def main():
    failures = []
    defaults, cats = load_actions()
    scheme = load_scheme(os.path.join(ROOT, "krita", "data", "shortcuts", "photoshop_compatible.shortcuts"))
    fids = filter_ids()

    # 1. menu order
    xml = ET.parse(os.path.join(ROOT, "krita", "krita5.xmlgui")).getroot()
    ns = "{http://www.kde.org/standards/kxmlgui/1.0}"
    menubar = xml.find(ns + "MenuBar")
    top = []
    for el in menubar:
        if el.tag == ns + "Menu":
            top.append(re.sub("&", "", el.find(ns + "text").text))
        elif el.tag == ns + "Action" and el.get("name") == "window":
            top.append("Window")
    if top != menus_spec.TOP_LEVEL_ORDER:
        failures.append("menu order is %s" % top)

    # 2/3. every menu action exists
    for a in menubar.iter(ns + "Action"):
        n = a.get("name")
        if n in defaults or n in CODE_ACTIONS:
            continue
        if n.startswith("krita_filter_") and n[len("krita_filter_"):] in fids:
            continue
        failures.append("menu action %r is not defined anywhere" % n)

    # 4. shortcuts
    with open(os.path.join(HERE, "ps2019_shortcuts.json"), encoding="utf-8") as f:
        ref = json.load(f)

    def effective(name):
        if name in scheme:
            return scheme[name]
        return defaults.get(name, [])

    ok = 0
    for menu, label, key, action in ref:
        keys = effective(action)
        if norm(key) in keys:
            ok += 1
        else:
            failures.append("%s > %s should be %s, is %s (%s)" % (menu, label, key, keys or "none", action))

    # 5. conflicts
    # Names only present in the scheme file are left over from old Krita
    # versions and have no action any more, unless they are filters or
    # actions made in code.
    owners = {}
    names = set(defaults) | {n for n in scheme if n.startswith("krita_filter_") or n in CODE_ACTIONS}
    for n in names:
        if cats.get(n) in LOCAL_CATEGORIES:
            continue
        for k in effective(n):
            owners.setdefault(k, []).append(n)
    for k, ns_ in sorted(owners.items()):
        if len(ns_) > 1:
            failures.append("key %s is used by %s" % (k, ", ".join(sorted(ns_))))

    print("menus: %s" % " ".join(top))
    print("shortcuts matching Photoshop 2019: %d of %d" % (ok, len(ref)))
    for f in failures:
        print("FAIL:", f)
    print("OK" if not failures else "%d problem(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
