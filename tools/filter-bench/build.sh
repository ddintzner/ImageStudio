#!/bin/sh
# Builds and runs blur_bench (needs Qt 6 headers, e.g. apt qt6-base-dev).
cd "$(dirname "$0")"
QT=$(pkg-config --cflags Qt6Core 2>/dev/null || echo "-I/usr/include/x86_64-linux-gnu/qt6 -I/usr/include/x86_64-linux-gnu/qt6/QtCore")
clang++ -std=c++17 -O2 -march=x86-64-v2 -fPIC $QT -I../../plugins/filters/imagestudioadjustments blur_bench.cpp -o /tmp/blur_bench -lpthread -lQt6Core && /tmp/blur_bench
