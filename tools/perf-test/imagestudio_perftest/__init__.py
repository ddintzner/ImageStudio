# SPDX-License-Identifier: GPL-3.0-or-later
#
# ImageStudio CI speed test, loaded as a Python plugin by the real app.
# It only does something when IMAGESTUDIO_PERFTEST_OUT is set, see
# tools/perf-test/README.md.

from krita import Krita

from .perftest import PerfTestExtension

Krita.instance().addExtension(PerfTestExtension(Krita.instance()))
