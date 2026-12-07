# SPDX-License-Identifier: GPL-3.0-or-later
"""File > Scripts > Browse...: pick a script file and run it, like Photoshop.

Python (.py) scripts run in ImageStudio's Python with the krita module already
imported (the same names the Scripter gives: Krita, Document, Node, ...).
Photoshop JavaScript (.jsx/.js) is not supported yet; picking one says so.
"""

import os
import traceback

from krita import Extension, Krita

try:
    from PyQt6.QtWidgets import QFileDialog, QMessageBox
except ImportError:
    from PyQt5.QtWidgets import QFileDialog, QMessageBox

from builtins import i18n

SETTINGS_GROUP = "ImageStudioScripts"
LAST_FOLDER_KEY = "lastBrowseFolder"


class ImageStudioScriptsExtension(Extension):

    def __init__(self, parent):
        super().__init__(parent)

    def setup(self):
        pass

    def createActions(self, window):
        # The action is listed in krita5.xmlgui under File > Scripts, so the
        # menu places it; "tools/scripts" is only the fallback location.
        action = window.createAction("is_scripts_browse", i18n("Browse..."), "tools/scripts")
        action.setToolTip(i18n("Run a script file"))
        # Tells the C++ fallback (no Python) that a real handler is attached.
        action.setProperty("imagestudio_handled", True)
        action.triggered.connect(self.browse)

    def _parent(self):
        window = Krita.instance().activeWindow()
        return window.qwindow() if window else None

    def browse(self):
        app = Krita.instance()
        start = app.readSetting(SETTINGS_GROUP, LAST_FOLDER_KEY, "")
        if not start or not os.path.isdir(start):
            start = os.path.expanduser("~")

        path, _ = QFileDialog.getOpenFileName(
            self._parent(),
            i18n("Load"),
            start,
            i18n("All Formats (*.py *.jsx *.js *.jsxbin);;Python Scripts (*.py)"))
        if not path:
            return

        app.writeSetting(SETTINGS_GROUP, LAST_FOLDER_KEY, os.path.dirname(path))

        ext = os.path.splitext(path)[1].lower()
        if ext in (".jsx", ".js", ".jsxbin"):
            QMessageBox.information(
                self._parent(),
                i18n("Scripts"),
                i18n("Photoshop JavaScript files (.jsx) can't run in ImageStudio yet.\n\n"
                     "Browse... runs Python (.py) scripts that use ImageStudio's scripting API."))
            return

        self.run_python_file(path)

    def run_python_file(self, path):
        try:
            with open(path, "rb") as f:
                source = f.read()
            code = compile(source, path, "exec")
        except (OSError, SyntaxError) as e:
            self._show_error(path, "".join(traceback.format_exception_only(type(e), e)))
            return

        namespace = {"__name__": "__main__", "__file__": path, "__builtins__": __builtins__}
        exec("from krita import *", namespace)

        script_dir = os.path.dirname(path)
        import sys
        added_path = script_dir not in sys.path
        if added_path:
            sys.path.insert(0, script_dir)
        try:
            exec(code, namespace)
        except SystemExit:
            pass
        except Exception:
            self._show_error(path, traceback.format_exc())
        finally:
            if added_path:
                try:
                    sys.path.remove(script_dir)
                except ValueError:
                    pass

    def _show_error(self, path, details):
        box = QMessageBox(self._parent())
        box.setIcon(QMessageBox.Icon.Warning)
        box.setWindowTitle(i18n("Scripts"))
        box.setText(i18n("The script \"{0}\" stopped with an error.").format(os.path.basename(path)))
        box.setDetailedText(details)
        box.exec()
