// SPDX-License-Identifier: GPL-3.0-or-later
//
// ImageStudio speed test, Photoshop edition.
//
// Builds the same test document as tools/perf-test/imagestudio_perftest
// (7000 x 1700, 14 layers, same layer styles, group and Curves /
// Hue/Saturation / Levels adjustment layers, same shapes in the same places),
// saves it as PSD, and times the same steps the ImageStudio test times. Each
// step is timed until Photoshop has finished redrawing.
//
// Then it times the photo steps on a real photo (like Dk's hand tests): open
// the JPG, duplicate the layer, mask the copy to an ellipse (Add Layer Mask
// with a selection), give it Drop Shadow, Stroke and the other effects, change
// the Drop Shadow's opacity, distance and size, zoom in and out, run common
// filters on the copy. The photo is test-photo.jpg (or rudolphs-still-1.jpg)
// in the folder below; when neither is there the script asks for a JPG at
// the start (Cancel skips the photo steps).
//
// Run it in Photoshop with File > Scripts > Browse... It writes
//   Documents\ImageStudio speed test\photoshop-results.json
// (same layout as the ImageStudio results.json) and a log next to it.
// Takes a few minutes; don't touch Photoshop while it runs.

#target photoshop

var REPEAT = 4;
var WIDTH = 7000, HEIGHT = 1700;
var OUT_DIR = new Folder(Folder.myDocuments + "/ImageStudio speed test");

function cTID(s) { return charIDToTypeID(s); }
function sTID(s) { return stringIDToTypeID(s); }
function kid(s) { return s.length === 4 ? cTID(s) : sTID(s); }
function now() { return new Date().getTime(); }

var logLines = [];
function log(text) {
    var line = "[" + ((now() - START) / 1000).toFixed(1) + " s] " + text;
    logLines.push(line);
    $.writeln(line);
}
var START = now();

// --- JSON (ExtendScript has none) -------------------------------------------
function toJson(v, indent) {
    indent = indent || "";
    var next = indent + " ";
    if (v === null || v === undefined) return "null";
    if (typeof v === "number") return isFinite(v) ? String(v) : "null";
    if (typeof v === "boolean") return v ? "true" : "false";
    if (typeof v === "string") {
        return '"' + v.replace(/\\/g, "\\\\").replace(/"/g, '\\"').replace(/\n/g, "\\n").replace(/\r/g, "") + '"';
    }
    var parts = [], i;
    if (v instanceof Array) {
        for (i = 0; i < v.length; i++) parts.push(next + toJson(v[i], next));
        return parts.length ? "[\n" + parts.join(",\n") + "\n" + indent + "]" : "[]";
    }
    for (var k in v) {
        if (v.hasOwnProperty(k)) parts.push(next + toJson(k) + ": " + toJson(v[k], next));
    }
    return parts.length ? "{\n" + parts.join(",\n") + "\n" + indent + "}" : "{}";
}

function writeText(path, text) {
    var f = new File(path);
    f.encoding = "UTF-8";
    f.open("w");
    f.write(text);
    f.close();
}

// --- same random shapes as testdoc.py (Lcg) -------------------------------------
var lcgState = 1234;
function randint(lo, hi) {
    // (state * 1103515245 + 12345) mod 2^31, exact in doubles
    var a = 1103515245, m = 2147483648;
    var hiPart = (lcgState * Math.floor(a / 65536)) % m;
    lcgState = (lcgState * (a % 65536) + hiPart * 65536 + 12345) % m;
    return lo + lcgState % (hi - lo + 1);
}

// --- document building ------------------------------------------------------------
function rgb(r, g, b) {
    var c = new SolidColor();
    c.rgb.red = r; c.rgb.green = g; c.rgb.blue = b;
    return c;
}

function fillRect(doc, x, y, w, h, color) {
    doc.selection.select([[x, y], [x + w, y], [x + w, y + h], [x, y + h]]);
    doc.selection.fill(color);
    doc.activeLayer.applyAddNoise(16, NoiseDistribution.UNIFORM, true);
    doc.selection.deselect();
}

function paintShapes(doc, count, maxW, maxH) {
    for (var i = 0; i < count; i++) {
        var w = randint(Math.floor(maxW / 3), maxW);
        var h = randint(Math.floor(maxH / 3), maxH);
        var x = randint(0, Math.max(0, WIDTH - w));
        var y = randint(0, Math.max(0, HEIGHT - h));
        var c = rgb(randint(0, 255), randint(0, 255), randint(0, 255));
        fillRect(doc, x, y, w, h, c);
    }
}

// effects: same keys and values as testdoc.py
function colorDesc(r, g, b) {
    var c = new ActionDescriptor();
    c.putDouble(cTID("Rd  "), r); c.putDouble(cTID("Grn "), g); c.putDouble(cTID("Bl  "), b);
    return c;
}
function effect(fields) {
    var d = new ActionDescriptor();
    d.putBoolean(cTID("enab"), true);
    d.putBoolean(sTID("present"), true);
    d.putBoolean(sTID("showInDialog"), true);
    for (var i = 0; i < fields.length; i++) {
        var f = fields[i];
        if (f[0] === "bool") d.putBoolean(kid(f[1]), f[2]);
        else if (f[0] === "unit") d.putUnitDouble(kid(f[1]), cTID(f[2]), f[3]);
        else if (f[0] === "enum") d.putEnumerated(kid(f[1]), kid(f[2]), kid(f[3]));
        else if (f[0] === "color") d.putObject(kid(f[1]), cTID("RGBC"), colorDesc(f[2], f[3], f[4]));
    }
    return d;
}
function dropShadow(distance, size, opacity, spread) {
    return ["DrSh", effect([["enum", "Md  ", "BlnM", "Mltp"], ["color", "Clr ", 0, 0, 0],
        ["unit", "Opct", "#Prc", opacity || 75], ["bool", "uglg", false], ["unit", "lagl", "#Ang", 120],
        ["unit", "Dstn", "#Pxl", distance || 20], ["unit", "Ckmt", "#Pxl", spread || 0],
        ["unit", "blur", "#Pxl", size || 30], ["unit", "Nose", "#Prc", 0], ["bool", "AntA", false],
        ["bool", "layerConceals", true]])];
}
function innerShadow(distance, size) {
    return ["IrSh", effect([["enum", "Md  ", "BlnM", "Mltp"], ["color", "Clr ", 0, 0, 0],
        ["unit", "Opct", "#Prc", 60], ["bool", "uglg", false], ["unit", "lagl", "#Ang", 120],
        ["unit", "Dstn", "#Pxl", distance || 10], ["unit", "Ckmt", "#Pxl", 0],
        ["unit", "blur", "#Pxl", size || 20], ["unit", "Nose", "#Prc", 0]])];
}
function outerGlow(size, spread) {
    return ["OrGl", effect([["enum", "Md  ", "BlnM", "Scrn"], ["color", "Clr ", 255, 255, 190],
        ["unit", "Opct", "#Prc", 75], ["enum", "GlwT", "BETE", "SfBL"],
        ["unit", "Ckmt", "#Pxl", spread || 0], ["unit", "blur", "#Pxl", size || 40],
        ["unit", "Nose", "#Prc", 0], ["unit", "Inpr", "#Prc", 50]])];
}
function strokeFx(size) {
    return ["FrFX", effect([["enum", "Md  ", "BlnM", "Nrml"], ["unit", "Opct", "#Prc", 100],
        ["unit", "Sz  ", "#Pxl", size || 6], ["enum", "Styl", "FStl", "OutF"],
        ["enum", "PntT", "FrFl", "SClr"], ["color", "Clr ", 200, 30, 30]])];
}
function bevel(size, soften) {
    return ["ebbl", effect([["enum", "hglM", "BlnM", "Scrn"], ["color", "hglC", 255, 255, 255],
        ["unit", "hglO", "#Prc", 75], ["enum", "sdwM", "BlnM", "Mltp"], ["color", "sdwC", 0, 0, 0],
        ["unit", "sdwO", "#Prc", 75], ["enum", "bvlT", "bvlT", "SfBL"], ["enum", "bvlS", "BESl", "InrB"],
        ["bool", "uglg", false], ["unit", "lagl", "#Ang", 120], ["unit", "Lald", "#Ang", 30],
        ["unit", "srgR", "#Prc", 100], ["unit", "blur", "#Pxl", size || 15],
        ["enum", "bvlD", "BESs", "In  "], ["unit", "Sftn", "#Pxl", soften || 0]])];
}

function applyStyle(effects) {
    var d = new ActionDescriptor();
    var r = new ActionReference();
    r.putProperty(cTID("Prpr"), cTID("Lefx"));
    r.putEnumerated(cTID("Lyr "), cTID("Ordn"), cTID("Trgt"));
    d.putReference(cTID("null"), r);
    var fx = new ActionDescriptor();
    fx.putUnitDouble(cTID("Scl "), cTID("#Prc"), 100);
    for (var i = 0; i < effects.length; i++) fx.putObject(cTID(effects[i][0]), cTID(effects[i][0]), effects[i][1]);
    d.putObject(cTID("T   "), cTID("Lefx"), fx);
    executeAction(cTID("setd"), d, DialogModes.NO);
}

function makeAdjustment(type) {
    var d = new ActionDescriptor();
    var r = new ActionReference();
    r.putClass(cTID("AdjL"));
    d.putReference(cTID("null"), r);
    var t = new ActionDescriptor();
    if (type === "Crvs" || type === "Lvls") t.putEnumerated(sTID("presetKind"), sTID("presetKindType"), sTID("presetKindDefault"));
    if (type === "HStr") { t.putEnumerated(sTID("presetKind"), sTID("presetKindType"), sTID("presetKindDefault")); t.putBoolean(cTID("Clrz"), false); }
    var adj = new ActionDescriptor();
    adj.putObject(cTID("Type"), cTID(type), t);
    d.putObject(cTID("Usng"), cTID("AdjL"), adj);
    executeAction(cTID("Mk  "), d, DialogModes.NO);
}

function buildDocument(path) {
    var doc = app.documents.add(WIDTH, HEIGHT, 300, "speed-test", NewDocumentMode.RGB,
                                DocumentFill.WHITE, 1, BitsPerChannelType.EIGHT);
    doc.activeLayer = doc.backgroundLayer;
    fillRect(doc, 0, 0, WIDTH, HEIGHT, rgb(128, 128, 200));

    var styles = {
        "Layer 1": [dropShadow()],
        "Layer 2": [strokeFx(), outerGlow()],
        "Layer 3": [bevel(), innerShadow()],
        "Layer 4": [dropShadow(), strokeFx()],
        "Layer 5": [dropShadow(), innerShadow(), outerGlow(), strokeFx(), bevel()]
    };
    for (var i = 1; i <= 7; i++) {
        var layer = doc.artLayers.add();
        layer.name = "Layer " + i;
        if (i === 7) {
            fillRect(doc, 0, 0, WIDTH, HEIGHT, rgb(90, 160, 120));
            layer.opacity = 50;
        } else {
            paintShapes(doc, 3, 1600, 900);
        }
        if (styles[layer.name]) applyStyle(styles[layer.name]);
    }

    var group = doc.layerSets.add();
    group.name = "Group 1";
    var names = ["Group Layer A", "Group Layer B"];
    for (var j = 0; j < names.length; j++) {
        var inner = group.artLayers.add();
        inner.name = names[j];
        doc.activeLayer = inner;
        paintShapes(doc, 2, 1400, 800);
    }
    doc.activeLayer = group;
    applyStyle([dropShadow(15, 25)]);

    var adjustments = [["Curves 1", "Crvs"], ["Hue/Saturation 1", "HStr"], ["Levels 1", "Lvls"]];
    var below = group;
    for (var k = 0; k < adjustments.length; k++) {
        doc.activeLayer = below;
        makeAdjustment(adjustments[k][1]);
        doc.activeLayer.name = adjustments[k][0];
        below = doc.activeLayer;
    }
    // the adjustment layers must be at the top level, above the group
    for (var m = 0; m < adjustments.length; m++) {
        var adj = findLayer(doc, adjustments[m][0]);
        if (adj.parent.typename !== "Document") adj.move(group, ElementPlacement.PLACEBEFORE);
    }

    var opts = new PhotoshopSaveOptions();
    opts.layers = true;
    opts.maximizeCompatibility = true;
    doc.saveAs(new File(path), opts, true);
    doc.close(SaveOptions.DONOTSAVECHANGES);
}

function findLayer(container, name) {
    for (var i = 0; i < container.layers.length; i++) {
        var l = container.layers[i];
        if (l.name === name) return l;
        if (l.typename === "LayerSet") {
            var found = findLayer(l, name);
            if (found) return found;
        }
    }
    return null;
}

// --- timing ---------------------------------------------------------------------
// The "wait for redrawComplete" event added a flat ~2 s to every step in the
// first run (even a plain visibility toggle), so it can't time anything.
// app.refresh() redraws synchronously; its own cost is measured by the
// "noop" step and subtracted from every step.
function waitForRedraw() {
    app.refresh();
}
var OVERHEAD_MS = 0;

function median(values) {
    var v = values.slice().sort(function (a, b) { return a - b; });
    var n = v.length;
    return n % 2 ? v[(n - 1) / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

var results = {
    finished: false,
    app: "Photoshop " + app.version,
    os: $.os,
    started: new Date().toString(),
    repeat: REPEAT,
    document: { width: WIDTH, height: HEIGHT, layers: 14 },
    note: "Each step is timed until Photoshop finished redrawing (fit to screen).",
    steps: {}
};

function save() {
    writeText(OUT_DIR.fsName + "/photoshop-results.json", toJson(results) + "\n");
    writeText(OUT_DIR.fsName + "/photoshop-log.txt", logLines.join("\n") + "\n");
}

function measure(name, doStep, undoStep, repeat, prepare) {
    repeat = repeat || REPEAT;
    var step = { samples: [] };
    results.steps[name] = step;
    log("step " + name);
    try {
        if (prepare) prepare();
        waitForRedraw();
        for (var i = 0; i < repeat; i++) {
            var t0 = now();
            doStep(i);
            waitForRedraw();
            var total = now() - t0;
            step.samples.push({ total_ms: total });
            if (undoStep) { undoStep(i); waitForRedraw(); }
        }
        var totals = [];
        for (var s = 0; s < step.samples.length; s++) totals.push(step.samples[s].total_ms);
        step.raw_median_ms = median(totals);
        step.overhead_ms = OVERHEAD_MS;
        step.median_ms = Math.max(0, step.raw_median_ms - OVERHEAD_MS);
        log("  median " + step.median_ms + " ms (raw " + step.raw_median_ms + ", redraw overhead " + OVERHEAD_MS + ")");
    } catch (e) {
        step.error = String(e) + (e.line ? " (line " + e.line + ")" : "");
        log("  FAILED: " + step.error);
    }
    save();
}

function historyBack() {
    var doc = app.activeDocument;
    doc.activeHistoryState = doc.historyStates[doc.historyStates.length - 2];
}

function toggleEffects(show) {
    var d = new ActionDescriptor();
    var list = new ActionList();
    var r = new ActionReference();
    r.putClass(cTID("Lefx"));
    r.putEnumerated(cTID("Lyr "), cTID("Ordn"), cTID("Trgt"));
    list.putReference(r);
    d.putList(cTID("null"), list);
    executeAction(cTID(show ? "Shw " : "Hd  "), d, DialogModes.NO);
}

function moveLayerOrder(up) {
    var d = new ActionDescriptor();
    var r = new ActionReference();
    r.putEnumerated(cTID("Lyr "), cTID("Ordn"), cTID("Trgt"));
    d.putReference(cTID("null"), r);
    var r2 = new ActionReference();
    r2.putEnumerated(cTID("Lyr "), cTID("Ordn"), cTID(up ? "Nxt " : "Prvs"));
    d.putReference(cTID("T   "), r2);
    executeAction(cTID("move"), d, DialogModes.NO);
}

function hueSaturation(sat) {
    var d = new ActionDescriptor();
    d.putBoolean(cTID("Clrz"), false);
    var list = new ActionList();
    var a = new ActionDescriptor();
    a.putInteger(cTID("H   "), 0);
    a.putInteger(cTID("Strt"), sat);
    a.putInteger(cTID("Lght"), 0);
    list.putObject(cTID("Hst2"), a);
    d.putList(cTID("Adjs"), list);
    executeAction(cTID("HStr"), d, DialogModes.NO);
}

function findPhoto() {
    var names = ["test-photo.jpg", "rudolphs-still-1.jpg"];
    for (var i = 0; i < names.length; i++) {
        var f = new File(OUT_DIR.fsName + "/" + names[i]);
        if (f.exists) return f;
    }
    var picked = File.openDialog("Pick the photo for the speed test's photo steps (Cancel skips them)",
                                 "JPEG:*.jpg;*.jpeg");
    return picked || null;
}

// same steps and values as run_photo() in imagestudio_perftest/perftest.py
// sizes a designer uses on a 7000 px wide image
var PHOTO_STYLE = { distance: 60, size: 120, opacity: 75, spread: 15, stroke: 24,
                    inner_distance: 30, inner_size: 60, glow_size: 120, glow_spread: 10,
                    bevel_size: 60, bevel_soften: 4 };
// each edit step switches between the value above and this one
var PHOTO_EDITS = [["photo_edit_drop_shadow_opacity", "opacity", 35],
                   ["photo_edit_drop_shadow_distance", "distance", 200],
                   ["photo_edit_drop_shadow_size", "size", 300],
                   ["photo_edit_drop_shadow_spread", "spread", 40],
                   ["photo_edit_stroke_size", "stroke", 60]];
function photoStyle(changes) {
    var v = {};
    for (var k in PHOTO_STYLE) if (PHOTO_STYLE.hasOwnProperty(k)) v[k] = PHOTO_STYLE[k];
    for (var c in changes) if (changes.hasOwnProperty(c)) v[c] = changes[c];
    applyStyle([dropShadow(v.distance, v.size, v.opacity, v.spread), innerShadow(v.inner_distance, v.inner_size),
                outerGlow(v.glow_size, v.glow_spread), strokeFx(v.stroke), bevel(v.bevel_size, v.bevel_soften)]);
}

// same box as mask_ellipse() in perftest.py
function selectEllipse(w, h) {
    var d = new ActionDescriptor();
    var r = new ActionReference();
    r.putProperty(cTID("Chnl"), cTID("fsel"));
    d.putReference(cTID("null"), r);
    var e = new ActionDescriptor();
    e.putUnitDouble(cTID("Top "), cTID("#Pxl"), Math.round(h * 0.08));
    e.putUnitDouble(cTID("Left"), cTID("#Pxl"), Math.round(w * 0.2));
    e.putUnitDouble(cTID("Btom"), cTID("#Pxl"), Math.round(h * 0.92));
    e.putUnitDouble(cTID("Rght"), cTID("#Pxl"), Math.round(w * 0.8));
    d.putObject(cTID("T   "), cTID("Elps"), e);
    d.putBoolean(cTID("AntA"), false);
    executeAction(cTID("setd"), d, DialogModes.NO);
}

// Layers panel "Add layer mask" with a selection = Reveal Selection
function addLayerMask() {
    var d = new ActionDescriptor();
    d.putClass(cTID("Nw  "), cTID("Chnl"));
    var r = new ActionReference();
    r.putEnumerated(cTID("Chnl"), cTID("Chnl"), cTID("Msk "));
    d.putReference(cTID("At  "), r);
    d.putEnumerated(cTID("Usng"), cTID("UsrM"), cTID("RvlS"));
    executeAction(cTID("Mk  "), d, DialogModes.NO);
}

function runPhoto(photoFile) {
    if (!photoFile) {
        results.photo = { skipped: "no photo picked" };
        log("photo steps skipped: no photo");
        return;
    }
    results.photo = { file: photoFile.name, source: "real" };
    var doc = null;
    measure("photo_open", function () {
        if (doc) { doc.close(SaveOptions.DONOTSAVECHANGES); doc = null; }
        doc = app.open(photoFile);
        runMenuItem(cTID("FtOn"));
    }, null, 2);
    if (!doc) throw new Error("the photo did not open");
    results.photo.width = doc.width.as("px");
    results.photo.height = doc.height.as("px");
    var base = doc.layers[doc.layers.length - 1];
    function activateBase() { doc.activeLayer = base; }

    measure("photo_duplicate_layer", function () { doc.activeLayer.duplicate(); },
            historyBack, 3, activateBase);
    activateBase();
    var copy = base.duplicate();
    doc.activeLayer = copy;
    results.photo.copy_layer = copy.name;
    // target the layer's pixels, not its mask (after Add Layer Mask the mask
    // is the target, and Hue/Saturation or the filters would hit the mask)
    function activateCopy() {
        doc.activeLayer = copy;
        var d = new ActionDescriptor();
        var r = new ActionReference();
        r.putEnumerated(cTID("Chnl"), cTID("Chnl"), cTID("RGB "));
        d.putReference(cTID("null"), r);
        d.putBoolean(cTID("MkVs"), false);
        executeAction(cTID("slct"), d, DialogModes.NO);
    }
    function backToCopy() { historyBack(); activateCopy(); }

    var pw = results.photo.width, ph = results.photo.height;
    function selectOnCopy() { activateCopy(); selectEllipse(pw, ph); }
    measure("photo_add_layer_mask", function () { addLayerMask(); },
            function () { historyBack(); selectOnCopy(); }, 3, selectOnCopy);
    selectOnCopy();
    addLayerMask();
    doc.selection.deselect();

    measure("photo_add_layer_effects", function () { photoStyle({}); }, backToCopy, 3, activateCopy);
    activateCopy();
    photoStyle({});

    var edits = PHOTO_EDITS;
    for (var e = 0; e < edits.length; e++) {
        (function (step, key, other) {
            measure(step, function (i) {
                var c = {};
                c[key] = i % 2 === 0 ? other : PHOTO_STYLE[key];
                photoStyle(c);
            }, null, 0, activateCopy);
        })(edits[e][0], edits[e][1], edits[e][2]);
    }

    // four steps in from Fit on Screen, four back out, then 100% / Fit
    measure("photo_zoom_in", function () { runMenuItem(cTID("ZmIn")); });
    measure("photo_zoom_out", function () { runMenuItem(cTID("ZmOt")); });
    measure("photo_zoom_100_and_fit", function (i) { runMenuItem(cTID(i % 2 === 0 ? "ActP" : "FtOn")); });
    runMenuItem(cTID("FtOn"));

    measure("photo_filter_gaussian_blur", function () { doc.activeLayer.applyGaussianBlur(25); },
            backToCopy, 3, activateCopy);
    measure("photo_filter_unsharp_mask", function () { doc.activeLayer.applyUnSharpMask(150, 8, 0); },
            backToCopy, 3, activateCopy);
    measure("photo_filter_hue_saturation", function () { hueSaturation(20); },
            backToCopy, 3, activateCopy);
    measure("photo_filter_motion_blur", function () { doc.activeLayer.applyMotionBlur(0, 120); },
            backToCopy, 3, activateCopy);

    doc.close(SaveOptions.DONOTSAVECHANGES);
}

function run() {
    if (!OUT_DIR.exists) OUT_DIR.create();
    // ask for the photo now, not halfway through the run
    var photoFile = findPhoto();
    var oldUnits = app.preferences.rulerUnits;
    var oldDialogs = app.displayDialogs;
    app.preferences.rulerUnits = Units.PIXELS;
    app.displayDialogs = DialogModes.NO;
    try {
        var path = OUT_DIR.fsName + "/speed-test-document.psd";
        var t0 = now();
        buildDocument(path);
        results.document.build_ms = now() - t0;
        log("test document built and saved");
        save();

        var doc = null;
        measure("open_document", function (i) {
            if (doc) { doc.close(SaveOptions.DONOTSAVECHANGES); doc = null; }
            doc = app.open(new File(path));
            runMenuItem(cTID("FtOn"));
        }, null, 2);
        if (!doc) throw new Error("the test document did not open");

        // what a redraw costs when nothing changed: subtracted from every step
        measure("noop_redraw", function () {}, null, 6);
        OVERHEAD_MS = results.steps.noop_redraw.raw_median_ms || 0;
        results.redraw_overhead_ms = OVERHEAD_MS;

        function activate(name) {
            return function () {
                var l = findLayer(doc, name);
                if (!l) throw new Error(name + " not found");
                doc.activeLayer = l;
            };
        }
        function toggleVisible(name) {
            return function () { var l = findLayer(doc, name); l.visible = !l.visible; };
        }

        measure("visibility_layer_with_effects", toggleVisible("Layer 5"), null, 0, activate("Layer 5"));
        measure("visibility_plain_layer", toggleVisible("Layer 6"), null, 0, activate("Layer 6"));
        measure("visibility_adjustment_layer", toggleVisible("Curves 1"), null, 0, activate("Curves 1"));
        measure("visibility_group", toggleVisible("Group 1"), null, 0, activate("Group 1"));

        measure("effects_toggle_in_layers_panel", function (i) { toggleEffects(i % 2 === 1); },
                null, 0, activate("Layer 5"));

        measure("edit_layer_style", function (i) {
            applyStyle([dropShadow(20 + 20 * ((i + 1) % 2)), innerShadow(), outerGlow(), strokeFx(), bevel()]);
        }, null, 0, activate("Layer 5"));

        // same settings as the ImageStudio test
        measure("filter_gaussian_blur", function () { doc.activeLayer.applyGaussianBlur(5); },
                historyBack, 3, activate("Layer 7"));
        measure("filter_unsharp_mask", function () { doc.activeLayer.applyUnSharpMask(50, 2, 0); },
                historyBack, 3, activate("Layer 7"));
        measure("filter_hue_saturation", function () { hueSaturation(20); },
                historyBack, 3, activate("Layer 7"));

        // Shift+arrow with the Move tool = 10 px
        measure("move_nudge_layer_with_effects", function (i) {
            doc.activeLayer.translate(i % 2 === 0 ? 10 : -10, 0);
        }, null, 0, activate("Layer 5"));

        measure("raise_lower_layer", function (i) { moveLayerOrder(i % 2 === 0); },
                null, 0, activate("Layer 3"));

        measure("duplicate_layer_with_effects", function () { doc.activeLayer.duplicate(); },
                historyBack, 3, activate("Layer 5"));

        var undoTop = 0;
        measure("undo_redo", function (i) {
            var states = doc.historyStates;
            doc.activeHistoryState = states[i % 2 === 0 ? undoTop - 2 : undoTop - 1];
        }, null, 0, function () {
            activate("Layer 5")();
            toggleVisible("Layer 5")();
            undoTop = doc.historyStates.length;
        });

        if (doc) doc.close(SaveOptions.DONOTSAVECHANGES);
        doc = null;
        runPhoto(photoFile);
        results.finished = true;
    } catch (e) {
        results.fatal = String(e) + (e.line ? " (line " + e.line + ")" : "");
        log("FATAL: " + results.fatal);
    } finally {
        app.preferences.rulerUnits = oldUnits;
        app.displayDialogs = oldDialogs;
        results.finished_at = new Date().toString();
        log("done");
        save();
        // the PSD is large; keep only the results
        var psd = new File(OUT_DIR.fsName + "/speed-test-document.psd");
        if (psd.exists) psd.remove();
    }
}

run();
