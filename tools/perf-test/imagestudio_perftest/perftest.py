# SPDX-License-Identifier: GPL-3.0-or-later
#
# ImageStudio CI speed test. Runs inside the real app (as a Python plugin)
# after each Windows build:
#
#   1. builds a large test document (testdoc.py), saves it and closes it;
#   2. opens it again and does what people do all day: toggles layers and
#      effects, edits effects, runs filters, nudges and reorders layers,
#      duplicates a layer;
#   3. times every step until the image is idle again, watches the GUI
#      thread for freezes, and reads the app's log of blocking waits (the
#      ones that show "Waiting for image operation to complete...");
#   4. writes results.json and quits. compare.py judges the results.
#
# Environment:
#   IMAGESTUDIO_PERFTEST_OUT     results file (the test only runs when set)
#   IMAGESTUDIO_PERF_LOG         blocking-wait log written by the app
#   IMAGESTUDIO_PERFTEST_WORKDIR where the test document goes
#   IMAGESTUDIO_PERFTEST_REPEAT  samples per step (default 4)
#   IMAGESTUDIO_PERFTEST_PHOTO   a photo (JPG) for the photo steps; they are
#                                skipped when it is not set
#   IMAGESTUDIO_PERFTEST_PHOTO_SOURCE  "real" or "generated", for the report

import json
import os
import statistics
import traceback

try:
    from PyQt6.QtCore import QByteArray, QDateTime, QElapsedTimer, QEvent, QEventLoop, QModelIndex, QPoint, QPointF, Qt, QTimer
    from PyQt6.QtGui import QAction, QMouseEvent
    from PyQt6.QtWidgets import QAbstractItemView, QApplication, QWidget
    PYQT = "PyQt6"
except ImportError:
    from PyQt5.QtCore import QByteArray, QDateTime, QElapsedTimer, QEvent, QEventLoop, QModelIndex, QPoint, QPointF, Qt, QTimer
    from PyQt5.QtGui import QMouseEvent
    from PyQt5.QtWidgets import QAbstractItemView, QAction, QApplication, QWidget
    PYQT = "PyQt5"

from krita import Extension, Krita, Selection

from . import testdoc

OUT = os.environ.get("IMAGESTUDIO_PERFTEST_OUT", "")
WAIT_LOG = os.environ.get("IMAGESTUDIO_PERF_LOG", "")
WORKDIR = os.environ.get("IMAGESTUDIO_PERFTEST_WORKDIR", os.path.dirname(OUT) if OUT else "")
REPEAT = int(os.environ.get("IMAGESTUDIO_PERFTEST_REPEAT", "4"))
PHOTO = os.environ.get("IMAGESTUDIO_PERFTEST_PHOTO", "")
PHOTO_SOURCE = os.environ.get("IMAGESTUDIO_PERFTEST_PHOTO_SOURCE", "real")
IDLE_TIMEOUT_MS = 180000
SETTLE_MS = 300


def now_epoch_ms():
    return QDateTime.currentMSecsSinceEpoch()


class Abort(Exception):
    pass


class PerfTest:
    def __init__(self):
        self.app = Krita.instance()
        self.clock = QElapsedTimer()
        self.clock.start()
        self.results = {
            "finished": False,
            "pyqt": PYQT,
            "app_version": self.app.version(),
            "started_epoch_ms": now_epoch_ms(),
            "repeat": REPEAT,
            "log": [],
            "steps": {},
        }
        self.doc = None
        self.nodes = {}

        # GUI heartbeat: the longest gap between two ticks is the longest
        # time the GUI thread was frozen
        self.heartbeat = QTimer()
        self.heartbeat.setInterval(5)
        self.heartbeat.timeout.connect(self._tick)
        self.last_tick = self.clock.elapsed()
        self.max_gap = 0
        self.heartbeat.start()

    # --- infrastructure ------------------------------------------------

    def log(self, text):
        line = "[%7.1f s] %s" % (self.clock.elapsed() / 1000.0, text)
        print("perftest: " + line, flush=True)
        self.results["log"].append(line)

    def save(self):
        if not OUT:
            return
        tmp = OUT + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(self.results, f, indent=1)
        os.replace(tmp, OUT)

    def _tick(self):
        t = self.clock.elapsed()
        self.max_gap = max(self.max_gap, t - self.last_tick)
        self.last_tick = t

    def reset_freeze(self):
        self.last_tick = self.clock.elapsed()
        self.max_gap = 0

    def pump(self, ms):
        loop = QEventLoop()
        QTimer.singleShot(ms, loop.quit)
        loop.exec()

    def wait_idle(self, timeout_ms=IDLE_TIMEOUT_MS):
        """Wait, without blocking the GUI thread, until the image is idle."""
        start = self.clock.elapsed()
        while True:
            # let queued signals and timers (compressors, the layer juggler)
            # run before the check, or an action that schedules its work a
            # moment later would look idle at once
            self.pump(5)
            if self.doc is None or self.doc.isIdle():
                self.pump(5)
                if self.doc is None or self.doc.isIdle():
                    return self.clock.elapsed() - start
            if self.clock.elapsed() - start > timeout_ms:
                raise Abort("the image did not become idle within %d s" % (timeout_ms // 1000))

    def wait_log_offset(self):
        try:
            return os.path.getsize(WAIT_LOG) if WAIT_LOG else 0
        except OSError:
            return 0

    # --- where the time went (performance recorder) ----------------------

    def perf_start(self):
        """Clock mark for perf_breakdown(); None when the app has no recorder."""
        try:
            if not getattr(self, "_perf_on", False):
                self.app.setPerformanceRecording(True)
                self._perf_on = True
            return self.app.performanceClockUs()
        except AttributeError:
            return None

    def perf_breakdown(self, since_us, wall_ms):
        """Sum the recorder's events since since_us: effect renders per effect
        (time, megapixels, low-res or full), recomposite jobs, stroke jobs,
        how many cores were busy, and when the canvas first showed a result."""
        if since_us is None:
            return None
        try:
            events = json.loads(self.app.performanceEvents(since_us))
        except Exception as e:
            return {"error": str(e)}
        cores = os.cpu_count() or 1
        fx = {}
        groups = {}
        busy_us = 0
        first_merge_end = None
        paints = []
        for start, dur, cat, thread, name, detail in events:
            start = max(start, since_us)
            if cat == "layer-style":
                parts = detail.split()
                size = parts[-1] if parts else ""
                lod = parts[-2] if len(parts) >= 2 and parts[-2].startswith("lod") else "lod0"
                try:
                    w, h = (int(v) for v in size.split("x"))
                except ValueError:
                    w = h = 0
                key = "%s %s" % (name.replace(" (kept)", ""), lod)
                if name.endswith("(kept)"):
                    key += " kept"
                f = fx.setdefault(key, {"jobs": 0, "ms": 0.0, "mpix": 0.0})
                f["jobs"] += 1
                f["ms"] += dur / 1000.0
                f["mpix"] += w * h / 1e6
            elif cat in ("recomposite", "stroke-job"):
                busy_us += dur
                g = groups.setdefault(cat, {"jobs": 0, "ms": 0.0, "mpix": 0.0})
                g["jobs"] += 1
                g["ms"] += dur / 1000.0
                if cat == "recomposite":
                    try:
                        w, h = (int(v) for v in detail.split("x"))
                        g["mpix"] += w * h / 1e6
                    except ValueError:
                        pass
                    end = start + dur
                    if first_merge_end is None or end < first_merge_end:
                        first_merge_end = end
            elif cat in ("gui-wait", "busy-dialog", "ui-stall", "undo-redo"):
                g = groups.setdefault(cat, {"jobs": 0, "ms": 0.0})
                g["jobs"] += 1
                g["ms"] += dur / 1000.0
            elif cat == "canvas-paint":
                paints.append(start + dur)
        first_paint_ms = None
        if first_merge_end is not None:
            later = [p for p in paints if p >= first_merge_end]
            if later:
                first_paint_ms = (min(later) - since_us) / 1000.0
        wall_us = max(1.0, wall_ms * 1000.0)
        return {
            "fx": fx,
            "groups": groups,
            "cores": cores,
            "busy_cores": busy_us / wall_us,
            "first_paint_ms": first_paint_ms,
            "events": len(events),
        }

    def perf_log(self, perf):
        if not perf or "error" in perf:
            if perf:
                self.log("  perf: " + perf["error"])
            return
        parts = []
        for key, f in sorted(perf["fx"].items(), key=lambda kv: -kv[1]["ms"]):
            parts.append("%s %dx %.0f ms %.1f MP" % (key, f["jobs"], f["ms"], f["mpix"]))
        if parts:
            self.log("  perf fx: " + "; ".join(parts))
        g = perf["groups"]
        line = []
        for cat in ("recomposite", "stroke-job", "gui-wait", "busy-dialog", "ui-stall", "undo-redo"):
            if cat in g:
                extra = " %.1f MP" % g[cat]["mpix"] if g[cat].get("mpix") else ""
                line.append("%s %dx %.0f ms%s" % (cat, g[cat]["jobs"], g[cat]["ms"], extra))
        fp = perf["first_paint_ms"]
        line.append("cores busy %.1f of %d" % (perf["busy_cores"], perf["cores"]))
        line.append("first repaint %s" % ("%.0f ms" % fp if fp is not None else "n/a"))
        self.log("  perf: " + "; ".join(line))

    def read_waits(self, offset):
        if not WAIT_LOG:
            return []
        try:
            with open(WAIT_LOG, "r", encoding="utf-8") as f:
                f.seek(offset)
                text = f.read()
        except OSError:
            return []
        waits = []
        for line in text.splitlines():
            try:
                waits.append(json.loads(line))
            except ValueError:
                pass
        return waits

    def action(self, name):
        a = self.app.action(name)
        if a is None:
            # tool actions may live outside the main window's collection
            for w in QApplication.topLevelWidgets():
                for candidate in w.findChildren(QAction):
                    if candidate.objectName() == name:
                        return candidate
            raise Abort("action %s not found" % name)
        return a

    def trigger(self, name):
        a = self.action(name)
        if not a.isEnabled():
            raise Abort("action %s is disabled" % name)
        a.trigger()

    def deselect(self):
        """Deselect if there is a selection (Cut can already drop it, and
        Deselect is disabled without one)."""
        a = self.action("deselect")
        if a.isEnabled():
            a.trigger()

    def activate(self, name):
        node = self.nodes[name]
        self.doc.setActiveNode(node)
        self.pump(50)
        active = self.doc.activeNode()
        if active is None or active.name() != name:
            raise Abort("could not make %s the active layer" % name)
        return node

    # --- the Layers panel model ----------------------------------------

    def layers_model(self):
        win = self.app.activeWindow()
        for dock in win.dockers():
            if dock.objectName() != "KisLayerBox":
                continue
            for view in dock.findChildren(QAbstractItemView):
                model = view.model()
                if model is None:
                    continue
                roles = {bytes(v).decode(): k for k, v in model.roleNames().items()}
                if "layerEffectsEnabled" in roles:
                    return model, roles
        raise Abort("the Layers panel or its effects role was not found")

    def layers_index(self, model, name, parent=None):
        from_parent = parent if parent is not None else QModelIndex()
        for row in range(model.rowCount(from_parent)):
            idx = model.index(row, 0, from_parent)
            if model.data(idx, 0) == name:
                return idx
            found = self.layers_index(model, name, idx)
            if found is not None:
                return found
        return None

    # --- measuring -------------------------------------------------------

    def measure(self, name, do, undo=None, repeat=None, harness_waits=False, prepare=None):
        """Time do() until the image is idle, `repeat` times.

        undo() (not timed) restores the document between samples.
        harness_waits: do() itself calls a scripting function that waits for
        the image (the waits are the script's, not the app's), so waits and
        freezes are recorded but not judged."""
        repeat = repeat or REPEAT
        step = {"samples": [], "harness_waits": harness_waits}
        self.results["steps"][name] = step
        self.log("step %s" % name)
        try:
            if prepare:
                self.log("  prepare")
                prepare()
            for i in range(repeat):
                # one line per action, so a crash log shows what it died in
                self.log("  sample %d" % i)
                self.wait_idle()
                self.pump(SETTLE_MS)
                offset = self.wait_log_offset()
                self.reset_freeze()
                perf0 = self.perf_start()
                t0 = self.clock.elapsed()
                epoch0 = now_epoch_ms()
                do(i)
                call_ms = self.clock.elapsed() - t0
                self.wait_idle()
                total_ms = self.clock.elapsed() - t0
                # GUI work that follows the image (canvas, thumbnails, panels)
                self.pump(SETTLE_MS)
                # a synchronous call that does not process events shows up
                # as a heartbeat gap; one that does (like opening, which
                # shows its own progress dialog) is not a freeze
                self._tick()
                freeze_ms = self.max_gap
                waits = self.read_waits(offset)
                perf = self.perf_breakdown(perf0, total_ms)
                if i == 0 or (perf and total_ms >= max(sm["total_ms"] for sm in step["samples"])):
                    step["perf"] = perf  # the slowest sample's breakdown
                step["samples"].append({
                    "total_ms": total_ms,
                    "call_ms": call_ms,
                    "freeze_ms": freeze_ms,
                    "waits": [w for w in waits if w.get("epoch_ms", 0) >= epoch0],
                })
                if undo:
                    self.log("  undo %d" % i)
                    undo(i)
                    self.wait_idle()
            totals = [s["total_ms"] for s in step["samples"]]
            step["median_ms"] = statistics.median(totals)
            step["max_freeze_ms"] = max(s["freeze_ms"] for s in step["samples"])
            step["max_wait_ms"] = max([w["wait_ms"] for s in step["samples"] for w in s["waits"]] or [0])
            self.log("  median %d ms, worst freeze %d ms, worst blocking wait %d ms"
                     % (step["median_ms"], step["max_freeze_ms"], step["max_wait_ms"]))
            step["first_paint_ms"] = (step.get("perf") or {}).get("first_paint_ms")
            self.perf_log(step.get("perf"))
        except Exception as e:  # a broken step must not stop the others
            step["error"] = "%s: %s" % (type(e).__name__, e)
            step["traceback"] = traceback.format_exc()
            self.log("  FAILED: " + step["error"])
            try:
                self.wait_idle(60000)
            except Exception:
                pass
        self.save()

    # --- the test ----------------------------------------------------------

    def run(self):
        try:
            self._run()
        except Exception as e:
            self.results["fatal"] = "%s: %s" % (type(e).__name__, e)
            self.results["traceback"] = traceback.format_exc()
            self.log("FATAL: " + self.results["fatal"])
        self.results["finished_epoch_ms"] = now_epoch_ms()
        self.results["finished"] = "fatal" not in self.results
        self.save()
        self.log("done")
        # quit hard: no "save changes?" questions, no session saving
        QTimer.singleShot(200, lambda: os._exit(0))

    def _run(self):
        win = self.app.activeWindow()
        if win is None:
            raise Abort("no main window")
        win.qwindow().showMaximized()
        self.pump(2000)

        path = os.path.join(WORKDIR, "speed-test-document.kra")
        t0 = self.clock.elapsed()
        offset = self.wait_log_offset()
        self.results["document"] = {
            "width": testdoc.WIDTH, "height": testdoc.HEIGHT, "path": path,
            "layers": testdoc.build(path, self.log),
            "build_ms": self.clock.elapsed() - t0,
        }
        self.read_waits(offset)  # the script's own waits while building
        self.save()

        def open_doc(i):
            if self.doc is not None:
                self.doc.setModified(False)
                self.doc.close()
                self.doc = None
                self.pump(500)
            doc = self.app.openDocument(path)
            if doc is None:
                raise Abort("could not open " + path)
            self.app.activeWindow().addView(doc)
            self.doc = doc

        self.measure("open_document", open_doc, repeat=2)
        if self.doc is None:
            raise Abort("the test document did not open")

        def collect(node):
            for child in node.childNodes():
                self.nodes[child.name()] = child
                collect(child)
        collect(self.doc.rootNode())
        if self.app.action("zoom_to_fit"):
            self.trigger("zoom_to_fit")
        self.wait_idle()

        undo = lambda i: self.trigger("edit_undo")

        # --- visibility (eye) of different kinds of layers
        for step, layer in (("visibility_layer_with_effects", "Layer 5"),
                            ("visibility_plain_layer", "Layer 6"),
                            ("visibility_adjustment_layer", "Curves 1"),
                            ("visibility_group", "Group 1")):
            self.measure(step, lambda i: self.trigger("toggle_layer_visibility"),
                         prepare=lambda layer=layer: self.activate(layer))

        # --- effects on/off through the Layers panel (the "Effects" eye)
        def effects_toggle(i, layer="Layer 5"):
            model, roles = self.layers_model()
            idx = self.layers_index(model, layer)
            if idx is None:
                raise Abort("%s is not in the Layers panel" % layer)
            if not model.setData(idx, i % 2 == 1, roles["layerEffectsEnabled"]):
                raise Abort("the Layers panel refused to toggle the effects")
        self.measure("effects_toggle_in_layers_panel", effects_toggle)

        # --- edit effect settings (like changing a value in Layer Style)
        def edit_effects(i):
            effects = [testdoc.drop_shadow(distance=20 + 20 * ((i + 1) % 2)), testdoc.inner_shadow(),
                       testdoc.outer_glow(), testdoc.stroke(), testdoc.bevel()]
            if not self.nodes["Layer 5"].setLayerStyleFromAsl(testdoc.style_xml("Layer 5", effects)):
                raise Abort("could not change the layer style")
        self.measure("edit_layer_style", edit_effects, harness_waits=True)

        # --- filters on a big layer
        # same settings as the Photoshop script (photoshop/speed-test.jsx)
        def run_filter(filter_id, layer, settings):
            def do(i):
                f = self.app.filter(filter_id)
                if f is None:
                    raise Abort("filter %s is missing" % filter_id)
                cfg = f.configuration()
                for key, value in settings.items():
                    cfg.setProperty(key, value)
                f.setConfiguration(cfg)
                node = self.nodes[layer]
                if not f.startFilter(node, 0, 0, testdoc.WIDTH, testdoc.HEIGHT):
                    raise Abort("filter %s did not start" % filter_id)
            return do
        for filter_id, step, settings in (
                ("gaussian blur", "filter_gaussian_blur", {"horizRadius": 5, "vertRadius": 5}),
                ("unsharp", "filter_unsharp_mask", {"halfSize": 2, "amount": 0.5, "threshold": 0}),
                ("hsvadjustment", "filter_hue_saturation", {"h": 0, "s": 20, "v": 0})):
            # Filter.startFilter() waits for the image itself (before and
            # after the filter), so those waits are the script's, not the
            # app's: the Filter menu runs filters without blocking the UI
            self.measure(step, run_filter(filter_id, "Layer 7", settings), undo=undo, repeat=3,
                         harness_waits=True, prepare=lambda: self.activate("Layer 7"))

        # --- Move tool: nudge a layer with effects (Shift+arrow)
        def nudge(i):
            self.trigger("movetool-move-right-more" if i % 2 == 0 else "movetool-move-left-more")

        def prepare_move():
            self.activate("Layer 5")
            for name in ("KritaTransform/KisToolMove", "KisToolMove"):
                try:
                    self.action(name).trigger()
                    break
                except Abort:
                    pass
            else:
                raise Abort("the Move tool action was not found")
            self.pump(300)
        self.measure("move_nudge_layer_with_effects", nudge, prepare=prepare_move)

        # --- reorder layers (Ctrl+] / Ctrl+[)
        self.measure("raise_lower_layer",
                     lambda i: self.trigger("move_layer_up" if i % 2 == 0 else "move_layer_down"),
                     prepare=lambda: self.activate("Layer 3"))

        # --- duplicate a layer with effects (Ctrl+J), undone between samples
        self.measure("duplicate_layer_with_effects", lambda i: self.trigger("duplicatelayer"),
                     undo=undo, repeat=3, prepare=lambda: self.activate("Layer 5"))

        # --- undo / redo of a style-heavy change
        self.measure("undo_redo",
                     lambda i: self.trigger("edit_undo" if i % 2 == 0 else "edit_redo"),
                     prepare=lambda: (self.activate("Layer 5"),
                                      self.trigger("toggle_layer_visibility"),
                                      self.wait_idle()))

        self.close_doc()
        self.run_photo()

    def close_doc(self):
        if self.doc is not None:
            self.doc.setModified(False)
            self.doc.close()
            self.doc = None
            self.nodes = {}
            self.pump(500)

    # --- the photo steps -----------------------------------------------------
    # What Dk does by hand on a film still: open the JPG, duplicate the layer,
    # mask the copy to an ellipse (Add Layer Mask with a selection), give it
    # Drop Shadow, Stroke and the other effects, change the Drop Shadow's
    # opacity, distance and size, zoom in and out, run common filters.
    # photoshop/speed-test.jsx runs the same steps with the same values.

    # Sizes a designer uses on a 7000 px wide image (the generated document's
    # steps keep their smaller sizes so their targets stay valid)
    PHOTO_STYLE = {"distance": 60, "size": 120, "opacity": 75, "spread": 15, "stroke": 24,
                   "inner_distance": 30, "inner_size": 60, "glow_size": 120, "glow_spread": 10,
                   "bevel_size": 60, "bevel_soften": 4}
    # each edit step switches between the value above and this one
    PHOTO_EDITS = (("photo_edit_drop_shadow_opacity", "opacity", 35),
                   ("photo_edit_drop_shadow_distance", "distance", 200),
                   ("photo_edit_drop_shadow_size", "size", 300),
                   ("photo_edit_drop_shadow_spread", "spread", 40),
                   ("photo_edit_stroke_size", "stroke", 60))
    PHOTO_FILTERS = (("gaussian blur", "photo_filter_gaussian_blur", {"horizRadius": 25, "vertRadius": 25}),
                     ("unsharp", "photo_filter_unsharp_mask", {"halfSize": 8, "amount": 1.5, "threshold": 0}),
                     ("hsvadjustment", "photo_filter_hue_saturation", {"h": 0, "s": 20, "v": 0}),
                     ("motion blur", "photo_filter_motion_blur", {"blurAngle": 0, "blurLength": 120}))

    def photo_style(self, name, **changes):
        v = dict(self.PHOTO_STYLE)
        v.update(changes)
        return testdoc.style_xml(name, [
            testdoc.drop_shadow(v["distance"], v["size"], v["opacity"], v["spread"]),
            testdoc.inner_shadow(v["inner_distance"], v["inner_size"]),
            testdoc.outer_glow(v["glow_size"], v["glow_spread"]),
            testdoc.stroke(v["stroke"]),
            testdoc.bevel(v["bevel_size"], v["bevel_soften"])])

    def canvas_widget(self):
        """The canvas widget of the active view (OpenGL or QPainter)."""
        win = self.app.activeWindow().qwindow()
        best = None
        for w in win.findChildren(QWidget):
            cls = w.metaObject().className()
            if cls in ("KisOpenGLCanvas2", "KisQPainterCanvas") and w.isVisible():
                if best is None or w.width() * w.height() > best.width() * best.height():
                    best = w
        if best is None:
            raise Abort("the canvas widget was not found")
        return best

    def mouse(self, widget, kind, pos, buttons):
        button = Qt.MouseButton.LeftButton if kind != QEvent.Type.MouseMove else Qt.MouseButton.NoButton
        local = QPointF(pos)
        glob = QPointF(widget.mapToGlobal(pos))
        ev = QMouseEvent(kind, local, glob, button, buttons, Qt.KeyboardModifier.NoModifier)
        QApplication.sendEvent(widget, ev)

    def drag(self, widget, start, delta, steps=30, frame_ms=16):
        """A real mouse drag on the canvas: press, `steps` moves, release."""
        left = Qt.MouseButton.LeftButton
        self.mouse(widget, QEvent.Type.MouseMove, start, Qt.MouseButton.NoButton)
        self.pump(frame_ms)
        self.mouse(widget, QEvent.Type.MouseButtonPress, start, left)
        self.pump(frame_ms)
        for k in range(1, steps + 1):
            p = QPoint(start.x() + round(delta.x() * k / steps), start.y() + round(delta.y() * k / steps))
            self.mouse(widget, QEvent.Type.MouseMove, p, left)
            self.pump(frame_ms)
        end = QPoint(start.x() + delta.x(), start.y() + delta.y())
        self.mouse(widget, QEvent.Type.MouseButtonRelease, end, Qt.MouseButton.NoButton)

    def select_tool(self, *names):
        for name in names:
            try:
                self.action(name).trigger()
                self.pump(300)
                return
            except Abort:
                pass
        raise Abort("none of the tool actions %s was found" % (names,))

    @staticmethod
    def mask_ellipse(width, height):
        """The layer mask's shape, same box as photoshop/speed-test.jsx:
        an ellipse over the middle 60% of the width and 84% of the height."""
        left, right = round(width * 0.2), round(width * 0.8)
        top, bottom = round(height * 0.08), round(height * 0.92)
        cx, cy = (left + right) / 2.0, (top + bottom) / 2.0
        rx, ry = (right - left) / 2.0, (bottom - top) / 2.0
        rows = []
        for y in range(height):
            dy = (y + 0.5 - cy) / ry
            if abs(dy) >= 1:
                rows.append(bytes(width))
                continue
            half = rx * (1 - dy * dy) ** 0.5
            x0, x1 = max(0, round(cx - half)), min(width, round(cx + half))
            rows.append(bytes(x0) + b"\xff" * (x1 - x0) + bytes(width - x1))
        return b"".join(rows)

    def run_photo(self):
        if not PHOTO:
            self.results["photo"] = {"skipped": "IMAGESTUDIO_PERFTEST_PHOTO is not set"}
            self.log("photo steps skipped: no photo given")
            self.save()
            return
        if not os.path.isfile(PHOTO):
            self.results["photo"] = {"skipped": "photo not found"}
            raise Abort("the photo %s does not exist" % PHOTO)
        self.results["photo"] = {"file": os.path.basename(PHOTO), "source": PHOTO_SOURCE,
                                 "bytes": os.path.getsize(PHOTO)}

        def open_photo(i):
            self.close_doc()
            doc = self.app.openDocument(PHOTO)
            if doc is None:
                raise Abort("could not open the photo")
            self.app.activeWindow().addView(doc)
            self.doc = doc

        self.measure("photo_open", open_photo, repeat=2)
        if self.doc is None:
            raise Abort("the photo did not open")
        doc = self.doc
        width, height = doc.width(), doc.height()
        self.results["photo"].update({"width": width, "height": height})
        self.save()
        if self.app.action("zoom_to_fit"):
            self.trigger("zoom_to_fit")
        self.wait_idle()

        layers = doc.rootNode().childNodes()
        if not layers:
            raise Abort("the photo has no layers")
        base = layers[0]
        undo = lambda i: self.trigger("edit_undo")

        def activate_base():
            doc.setActiveNode(base)
            self.pump(50)

        # Ctrl+J, undone between samples; then once more for real
        self.measure("photo_duplicate_layer", lambda i: self.trigger("duplicatelayer"),
                     undo=undo, repeat=3, prepare=activate_base)
        activate_base()
        self.trigger("duplicatelayer")
        self.wait_idle()
        copy = doc.activeNode()
        if copy is None or copy.uniqueId() == base.uniqueId():
            raise Abort("the duplicated photo layer is not active")
        name = copy.name()
        self.results["photo"]["copy_layer"] = name

        def set_style(**changes):
            def do(i):
                if not copy.setLayerStyleFromAsl(self.photo_style(name, **changes)):
                    raise Abort("could not set the layer style of the photo copy")
            return do

        # Add Layer Mask with an elliptical selection active (the mask is made
        # from the selection, like the Layers panel button in Photoshop)
        mask_bytes = self.mask_ellipse(width, height)

        def select_ellipse():
            sel = Selection()
            sel.setPixelData(QByteArray(mask_bytes), 0, 0, width, height)
            doc.setSelection(sel)
            doc.setActiveNode(copy)
            self.pump(50)
            self.wait_idle()

        def undo_mask(i):
            self.trigger("edit_undo")
            self.wait_idle()
            select_ellipse()
        self.measure("photo_add_layer_mask", lambda i: self.trigger("add_new_transparency_mask"),
                     undo=undo_mask, repeat=3, prepare=select_ellipse)
        doc.setActiveNode(copy)
        self.pump(50)
        if doc.selection() is None:
            select_ellipse()
        self.trigger("add_new_transparency_mask")
        self.wait_idle()
        if not any(c.type() == "transparencymask" for c in copy.childNodes()):
            raise Abort("the layer mask was not added to the photo copy")
        if doc.selection() is not None:
            self.trigger("deselect")
            self.wait_idle()

        # Drop Shadow, Inner Shadow, Outer Glow, Stroke, Bevel on the masked
        # copy (undone between samples, then kept)
        self.measure("photo_add_layer_effects", set_style(), undo=undo, repeat=3,
                     harness_waits=True)
        set_style()(0)
        self.wait_idle()

        # edit one effect value at a time, back and forth
        for step, key, other in self.PHOTO_EDITS:
            def do(i, key=key, other=other):
                value = other if i % 2 == 0 else self.PHOTO_STYLE[key]
                set_style(**{key: value})(i)
            self.measure(step, do, harness_waits=True)

        # zoom: four steps in from Fit on Screen, four back out, then 100% / Fit
        self.measure("photo_zoom_in", lambda i: self.trigger("view_zoom_in"))
        self.measure("photo_zoom_out", lambda i: self.trigger("view_zoom_out"))
        self.measure("photo_zoom_100_and_fit",
                     lambda i: self.trigger("zoom_to_100pct" if i % 2 == 0 else "zoom_to_fit"))
        self.trigger("zoom_to_fit")
        self.wait_idle()

        # --- Dk's reports (batch 12): Move drag, effect off/on, mask cut ---

        # one effect off, then back on, with its eye in the Layers panel
        # (the same click Dk makes); each direction is its own step
        model, roles = self.layers_model()

        def effect_eye(label, enabled):
            idx = self.layers_index(model, name)
            if idx is None:
                raise Abort("%s is not in the Layers panel" % name)
            entries = model.data(idx, roles["layerEffects"]) or []
            entry = next((e for e in entries if e.get("name") == label), None)
            if entry is None:
                raise Abort("the Layers panel shows no %s effect" % label)
            if not model.setData(idx, {"key": entry["key"], "enabled": enabled},
                                 roles["layerEffectEnabled"]):
                raise Abort("the Layers panel refused to switch %s" % label)

        for label in ("Stroke", "Drop Shadow", "Outer Glow", "Inner Shadow", "Bevel & Emboss"):
            step = label.lower().replace(" & ", "_").replace(" ", "_")
            self.measure("photo_effect_%s_off" % step,
                         lambda i, label=label: effect_eye(label, False),
                         undo=lambda i, label=label: (effect_eye(label, True), self.wait_idle()),
                         repeat=3)
            self.measure("photo_effect_%s_on" % step,
                         lambda i, label=label: effect_eye(label, True),
                         undo=lambda i, label=label: (effect_eye(label, False), self.wait_idle()),
                         repeat=3,
                         prepare=lambda label=label: (effect_eye(label, False), self.wait_idle()))
            self.wait_idle()

        # Move tool: drag the masked copy across the canvas at Fit on Screen
        # (Instant Preview applies) and at 100%; undone between samples
        def move_drag(i):
            widget = self.canvas_widget()
            c = QPoint(widget.width() // 2, widget.height() // 2)
            d = QPoint(widget.width() // 8, widget.height() // 10)
            if i % 2:
                d = QPoint(-d.x(), -d.y())
            self.drag(widget, c, d)

        def prepare_move_photo(zoom_action):
            def prepare():
                doc.setActiveNode(copy)
                self.trigger(zoom_action)
                self.select_tool("KritaTransform/KisToolMove", "KisToolMove")
                self.wait_idle()
            return prepare
        self.measure("photo_move_drag_fit", move_drag, undo=undo, repeat=3,
                     prepare=prepare_move_photo("zoom_to_fit"))
        self.measure("photo_move_drag_100", move_drag, undo=undo, repeat=3,
                     prepare=prepare_move_photo("zoom_to_100pct"))
        self.trigger("zoom_to_fit")
        self.wait_idle()

        # marquee + Cut on the layer mask, like Dk's test; also checks that
        # the mask row's thumbnail shows the cut
        mask = next(c for c in copy.childNodes() if c.type() == "transparencymask")
        cut_index = [0]

        def mask_thumb():
            """The mask thumbnail the Layers panel shows on the copy's row
            (None when the panel doesn't offer it)."""
            m, r = self.layers_model()
            idx = self.layers_index(m, name)
            if idx is None or "inlineMaskThumbnail" not in r:
                self.log("  the Layers panel mask thumbnail is not available (row %s)"
                         % ("missing" if idx is None else "has no thumbnail role"))
                return None
            img = m.data(idx, r["inlineMaskThumbnail"])
            if img is None or img.isNull():
                return b""
            return bytes(img.constBits().asarray(img.sizeInBytes()))

        def select_box():
            k = cut_index[0] % 4
            x = round(width * (0.30 + 0.08 * k))
            y = round(height * 0.25)
            sel = Selection()
            sel.select(x, y, round(width * 0.12), round(height * 0.5), 255)
            doc.setSelection(sel)
            doc.setActiveNode(mask)
            self.pump(50)
            self.wait_idle()

        def cut(i):
            self.trigger("edit_cut")

        def after_cut(i):
            cut_index[0] += 1
            self.deselect()
            self.wait_idle()
            # Cut drops the selection, and measure() runs prepare only once:
            # select the next box (and the mask) for the next sample, or the
            # next Cut has no selection and cuts the whole layer
            select_box()

        self.measure("photo_mask_cut", cut, undo=after_cut, repeat=4, prepare=select_box)
        # the Layers panel thumbnail of the mask after one more cut
        before = mask_thumb()
        select_box()
        self.trigger("edit_cut")
        self.wait_idle()
        self.pump(600)
        after = mask_thumb()
        changed = None if before is None or after is None else after != before
        self.results["photo"]["mask_thumbnail_changed_after_cut"] = changed
        self.log("  mask thumbnail changed after cut: %s" % changed)
        self.deselect()
        self.wait_idle()
        doc.setActiveNode(copy)
        self.pump(50)

        # common filters on the copy (the layer with the effects)
        def run_filter(filter_id, settings):
            def do(i):
                f = self.app.filter(filter_id)
                if f is None:
                    raise Abort("filter %s is missing" % filter_id)
                cfg = f.configuration()
                for key, value in settings.items():
                    cfg.setProperty(key, value)
                f.setConfiguration(cfg)
                if not f.startFilter(copy, 0, 0, width, height):
                    raise Abort("filter %s did not start" % filter_id)
            return do

        def activate_copy():
            doc.setActiveNode(copy)
            self.pump(50)
        for filter_id, step, settings in self.PHOTO_FILTERS:
            self.measure(step, run_filter(filter_id, settings), undo=undo, repeat=3,
                         harness_waits=True, prepare=activate_copy)
        self.close_doc()


class PerfTestExtension(Extension):
    def __init__(self, parent):
        super().__init__(parent)
        self.test = None

    def setup(self):
        if not OUT:
            return
        print("perftest: plugin loaded, waiting for the main window", flush=True)
        Krita.instance().notifier().windowCreated.connect(self._window_created)

    def _window_created(self):
        if self.test is not None:
            return
        self.test = PerfTest()
        self.test.log("main window created")
        self.test.save()
        # let startup finish (docks, resources, the welcome page)
        QTimer.singleShot(5000, self.test.run)

    def createActions(self, window):
        pass
