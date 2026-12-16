# SPDX-License-Identifier: GPL-3.0-or-later

import krita
from .imagestudio_scripts import ImageStudioScriptsExtension

krita.Krita.instance().addExtension(ImageStudioScriptsExtension(krita.Krita.instance()))
