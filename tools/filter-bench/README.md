# Filter bench

Correctness checks and timings for the pixel kernels of the PS-style filters
(`plugins/filters/imagestudioadjustments/IsBlurKernels.h`), without a Krita
build. Run `./build.sh` (needs clang and Qt 6 headers).

Result in the cloud container (4 cores), 2026-12-08:

```
Box r=7                      max alpha diff      1  max colour diff      8  mean    0.15 (of 65535)  OK
Shape disc r=6 (s=1)         max alpha diff      0  max colour diff      1  mean    0.03 (of 65535)  OK
Surface r=9 t=15 (hist)      max alpha diff      0  max colour diff     51  mean   11.11 (of 65535)  OK
Average                      mean R 33147.0 vs 33146.7  OK
Radial spin Best vs 512 (mean) max alpha diff      0  max colour diff   6812  mean  158.59 (of 65535)  OK
Smart edge kept              left 10000 right 50000 (want 10000 / 50000)  OK

Timing on 6000 x 4000, 4 threads:
  Average                           48 ms
  Box r=10                         269 ms
  Box r=100                        242 ms
  Box r=1000                       392 ms
  Shape r=10                      1089 ms
  Shape r=100                      289 ms
  Shape r=1000                     297 ms
  Radial spin 10 q=0              1833 ms
  Radial spin 10 q=1              2356 ms
  Radial spin 10 q=2              2304 ms
  Smart r=3   Low (tile 24.2 ms) ~     581 ms whole photo
  Smart r=10  Low (tile 24.2 ms) ~     582 ms whole photo
  Smart r=50  Low (tile 10.0 ms) ~     240 ms whole photo
  Surface r=5   t=15 (tile 92.4 ms) ~    2218 ms whole photo
  Surface r=20  t=15 (tile 102.5 ms) ~    2461 ms whole photo
  Surface r=100 t=15 (tile 114.7 ms) ~    2752 ms whole photo
```

Smart and Surface Blur run as normal per-tile jobs in the app, so their line
is one 512 px tile scaled to the whole photo. Times scale with cores.

## Blur Gallery (IsGalleryKernels.h, wave E)

`gallery_bench.cpp`: build like blur_bench (`clang++ -std=c++17 -O2 ... gallery_bench.cpp -lQt6Core`).
It checks that a Field pin of R px spreads with sigma ~ R / 2 (3..200 px) and times a 24 MP image on 4 cores:

| case | ms |
|---|---|
| Field 1 pin 15 px / 500 px | 940 / 980 |
| Field 3 pins | 950 |
| Iris 30 px (+ bokeh + noise) | 1190 (1210) |
| Tilt-Shift 15 px | 1150 |
| Spin 15° r 1200 px | 1790 |
| Path speed 50% | 1200 |

Field / Iris / Tilt-Shift cost the same at any blur size (mip pyramid + B-spline mix).
Spin and Path smear ~24-48 taps on a coarser level, and long smears are worked out on a
coarser grid and scaled up (Path went from 19 s to 1.2 s that way).

## liquify_bench.cpp

Filter > Liquify engine (IsLiquifyEngine.cpp): dab timings per tool, screen
redraw timings and a mesh save/load round trip. Build and run:

    QT="$(pkg-config --cflags Qt6Gui)"; clang++ -std=c++17 -O2 -fPIC $QT \
      -I../../plugins/filters/imagestudioadjustments liquify_bench.cpp \
      ../../plugins/filters/imagestudioadjustments/IsLiquifyEngine.cpp \
      -o /tmp/liquify_bench -lpthread $(pkg-config --libs Qt6Gui)
    /tmp/liquify_bench [photo.jpg] [out.png]
