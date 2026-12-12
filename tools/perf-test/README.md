# Speed test after each Windows build

The `speed-test` job in `.github/workflows/windows-build.yml` runs after the
Windows build, on its own runner, so the build artifacts are uploaded
whatever it finds. It takes about 10 to 15 minutes.

## What it does

1. Unpacks the portable zip that the build just made.
2. Installs `imagestudio_perftest` as a Python plugin in the runner's
   ImageStudio profile and starts the real app (`run-speed-test.ps1`).
3. Inside the app the plugin builds a 7000 x 1700 document with 14 layers:
   a background, 7 paint layers (5 with layer styles: drop shadow, inner
   shadow, outer glow, stroke, bevel), a group with 2 layers and a drop
   shadow, and Curves, Hue/Saturation and Levels adjustment layers. It saves
   the document as .kra, closes it, and then times:

   | Step | How it is done |
   |---|---|
   | `open_document` | File > Open of the saved .kra |
   | `visibility_*` | the Toggle Layer Visibility action (same code as the eye) on a layer with effects, a plain layer, Curves, the group |
   | `effects_toggle_in_layers_panel` | the Effects eye in the Layers panel (its model) |
   | `edit_layer_style` | changing the drop shadow distance (scripting call, see below) |
   | `filter_*` | Gaussian Blur, Unsharp Mask, Hue/Saturation on a full-canvas layer |
   | `move_nudge_layer_with_effects` | Move tool, Shift+arrow nudges |
   | `raise_lower_layer` | Ctrl+] / Ctrl+[ |
   | `duplicate_layer_with_effects` | Ctrl+J |
   | `undo_redo` | undo and redo of a visibility change |
   | `photo_open` | File > Open of the test photo (JPG) |
   | `photo_duplicate_layer` | Ctrl+J on the photo layer |
   | `photo_add_layer_mask` | Add Layer Mask on the copy with an elliptical selection (middle 60% x 84%) |
   | `photo_add_layer_effects` | Drop Shadow (distance 60, spread 15, size 120), Inner Shadow (30/60), Outer Glow (120, spread 10), Stroke 24 px, Bevel 60 (soften 4) on the masked copy: sizes for a 7000 px image |
   | `photo_edit_*` | Drop Shadow opacity 75/35, distance 60/200, size 120/300, spread 15/40; Stroke size 24/60 |
   | `photo_zoom_in`, `photo_zoom_out`, `photo_zoom_100_and_fit` | View > Zoom In/Out four steps each way, 100% / Fit on Screen |
   | `photo_effect_<effect>_off`, `_on` | One effect's eye in the Layers panel off, then on (Stroke, Drop Shadow, Outer Glow, Inner Shadow, Bevel & Emboss) |
   | `photo_move_drag_fit`, `photo_move_drag_100` | Move tool mouse drag of the masked copy (30 moves, 16 ms apart) at Fit on Screen (Instant Preview) and at 100% |
   | `photo_mask_cut` | Rectangular selection, Edit > Cut on the copy's layer mask; afterwards the log says whether the Layers panel mask thumbnail changed |
   | `photo_filter_*` | Gaussian Blur 25 px, Unsharp Mask 150% / 8 px, Hue/Saturation +20, Motion Blur 120 px on the copy (with its effects) |

   Each step runs 4 times (filters and duplicate 3, open 2) and the median
   counts. A step lasts until the image is idle again; the test polls
   `Document.isIdle()` from a timer, so the test itself never blocks the UI.
4. `compare.py` writes the report (job summary and `speed-test-results`
   artifact) and fails the job when:
   * the app crashed or hung, or a step broke;
   * a step made the UI wait for the image longer than 250 ms. These are the
     waits behind "Waiting for image operation to complete..." (that dialog
     appears after 1 s). The app logs every such wait when
     `IMAGESTUDIO_PERF_LOG` is set (`libs/image/KisBusyWaitBroker.cpp`);
   * the UI froze for longer than 500 ms (a 5 ms heartbeat timer that stopped
     ticking);
   * a step is more than 1.5x and 150 ms slower than `baselines.json`.

The test also switches on the app's performance recorder
(`Krita.setPerformanceRecording`, the same recorder as Help > Save Performance
Report) and logs, per step, where the slowest sample spent its time
(`perf fx:` and `perf:` lines; "Where the time went" table in the report):
time and megapixels per layer effect, split by full resolution (lod0) and
Instant Preview (lod1+), recomposite jobs, how many cores were busy, and
"first repaint", the time until the first canvas repaint after the first
recomposite finished (when the change first shows on screen). Recording adds
a little overhead to every step.

`edit_layer_style` goes through `Node.setLayerStyleFromAsl`, which waits for
the image itself, so only its time is judged, not its waits.

## The test photo

The photo steps mirror Dk's hand tests on a 6999 x 1732 film still. That
photo is copyrighted, so it is never committed here and never uploaded with
the results. CI downloads it from the link in the `SPEED_TEST_PHOTO_URL`
repository secret (Settings > Secrets and variables > Actions). If the link
needs a token, put it in `SPEED_TEST_PHOTO_TOKEN`; it is sent as
`Authorization: Bearer`. For a file in a private GitHub repository use
`https://api.github.com/repos/OWNER/REPO/contents/PATH` with a fine-grained
token that can read that repository's contents.

Without the secret (or when the download fails) CI uses `make_photo.py`, a
generated photo-like JPG of the same size and file size. The report says
which photo was used; `photo_*` baselines and Photoshop times are only
compared against runs that used the same kind of photo.

## Baselines

`baselines.json` starts with no step times, so at first only crashes,
blocking waits and freezes fail the job. Every run uploads
`new-baselines.json` with its own medians: when a run is good, copy it over
`tools/perf-test/baselines.json` to make those times the bar. Limits are in
the same file.

## Running it on your own PC

    pwsh tools/perf-test/run-speed-test.ps1 -AppDir C:\path\to\unzipped\imagestudio -OutDir C:\temp\speed -Photo C:\path\to\photo.jpg

Without `-Photo` it generates the stand-in photo (needs `pip install numpy
pillow`) or skips the photo steps.

It enables the plugin in your ImageStudio profile; remove
`enable_imagestudio_perftest=true` from `%LOCALAPPDATA%\imagestudiorc` (or the
plugin from `%APPDATA%\ImageStudio\krita\pykrita`) afterwards. The plugin does
nothing unless `IMAGESTUDIO_PERFTEST_OUT` is set.

## Photoshop targets

`photoshop/speed-test.jsx` builds the same document in Photoshop and times the
same steps. Run it with File > Scripts > Browse…; it writes
`photoshop-results.json` to Documents\ImageStudio speed test. For the photo
steps put the photo in that folder as `test-photo.jpg` (or
`rudolphs-still-1.jpg`); otherwise it asks for one at the start. Saved as
`photoshop/photoshop-targets.json` (Photoshop 27.2, Dk's PC, 2026-12-07, real photo, large effect and filter sizes),
`compare.py` shows them as a "Photoshop ms" column; they never fail the build.
Scripted timing has a floor: an empty `app.refresh()` costs about 1.3 s and is
subtracted, and every step still shows about 0.7 s, so treat the targets as an
upper bound for Photoshop.
