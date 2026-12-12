/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_DEVELOP_ENGINE_H
#define IS_DEVELOP_ENGINE_H

/**
 * Raw Develop engine (Filter > Raw Develop Filter..., and raw files opened
 * through the Raw Develop workspace).
 *
 * Plain C++17, no Qt or Krita types, so tools/filter-bench can build it on
 * its own. The work is split in two so slider moves stay cheap:
 *
 *  - analyse(): once per image. Works on a copy scaled to a long side of
 *    at most 1024 px: log luminance, edge-aware base layers for
 *    Highlights/Shadows and Clarity (guided filter coefficients), the haze
 *    map for Dehaze, the lateral chromatic aberration estimate and the
 *    statistics Auto uses. Everything is stored relative to the image, so
 *    the screen-size preview and the full-size result match.
 *
 *  - render(): one pass per output pixel, run in row bands on every core:
 *    lens geometry -> white balance/exposure -> lens vignetting -> dehaze ->
 *    local tone (Highlights, Shadows, Texture, Clarity, sharpening, noise
 *    reduction) -> 1D tone table (Contrast, Whites, Blacks, curves) -> one
 *    33^3 colour table (HSL, Vibrance, Saturation, Split Toning, Grayscale,
 *    Calibration, channel curves) -> Post Crop Vignetting, Grain.
 *    prepare() turns Settings into those tables (well under 1 ms).
 *
 * Pixels in and out are 16-bit B,G,R,A encoded with the sRGB curve (the
 * layer's own profile is kept; the curve is only the working encoding).
 */

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#ifdef IS_DEVELOP_STANDALONE
#define IS_DEVELOP_EXPORT
#else
#include "kritaui_export.h"
#define IS_DEVELOP_EXPORT KRITAUI_EXPORT
#endif

namespace IsDevelop {

/// Every slider in the workspace, in panel order.
enum Param {
    // Basic
    Temperature, Tint, Exposure, Contrast, Highlights, Shadows, Whites, Blacks,
    Texture, Clarity, Dehaze, Vibrance, Saturation,
    // Tone Curve (parametric)
    PcHighlights, PcLights, PcDarks, PcShadows, PcSplit1, PcSplit2, PcSplit3,
    // Detail
    SharpenAmount, SharpenRadius, SharpenDetail, SharpenMasking,
    NrLuminance, NrLumDetail, NrLumContrast, NrColor, NrColorDetail, NrColorSmooth,
    // HSL (8 colours each) and grayscale mix
    HueRed, HueOrange, HueYellow, HueGreen, HueAqua, HueBlue, HuePurple, HueMagenta,
    SatRed, SatOrange, SatYellow, SatGreen, SatAqua, SatBlue, SatPurple, SatMagenta,
    LumRed, LumOrange, LumYellow, LumGreen, LumAqua, LumBlue, LumPurple, LumMagenta,
    GrayRed, GrayOrange, GrayYellow, GrayGreen, GrayAqua, GrayBlue, GrayPurple, GrayMagenta,
    // Split Toning
    StHighHue, StHighSat, StBalance, StShadowHue, StShadowSat,
    // Lens Corrections (manual)
    LensDistortion, DefringePurple, DefringePurpleLo, DefringePurpleHi,
    DefringeGreen, DefringeGreenLo, DefringeGreenHi, LensVignette, LensVignetteMid,
    // Effects
    GrainAmount, GrainSize, GrainRoughness,
    PcvAmount, PcvMidpoint, PcvRoundness, PcvFeather, PcvHighlights,
    // Calibration
    CalShadowTint, CalRedHue, CalRedSat, CalGreenHue, CalGreenSat, CalBlueHue, CalBlueSat,
    ParamCount
};

struct ParamInfo {
    const char *key;      //!< settings key (presets, filter configuration, sidecars)
    const char *label;    //!< UI label (English source string)
    double min, max;
    double def;           //!< default for layers / JPEG / TIFF
    double rawDef;        //!< default for raw files
    int decimals;
};
IS_DEVELOP_EXPORT const ParamInfo &info(Param p);

enum Treatment { Color = 0, BlackWhite = 1 };
enum Profile { ProfileStandard = 0, ProfileVivid, ProfileFlat, ProfileMonochrome, ProfileCount };
enum WhiteBalanceMode { WbAsShot = 0, WbAuto, WbCustom };
enum VignetteStyle { HighlightPriority = 0, ColorPriority, PaintOverlay };

using Curve = std::vector<std::pair<double, double>>;   //!< points 0..255, sorted by x

struct IS_DEVELOP_EXPORT Settings {
    double v[ParamCount];
    int treatment = Color;
    int profile = ProfileStandard;
    int wbMode = WbAsShot;
    int pcvStyle = HighlightPriority;
    bool removeCA = false;
    Curve curve[4];        //!< point curves: 0 RGB, 1 red, 2 green, 3 blue

    explicit Settings(bool raw = false);
    bool operator==(const Settings &o) const;
    bool operator!=(const Settings &o) const { return !(*this == o); }

    //! settings as key/value text (only values that differ from the defaults are kept)
    std::map<std::string, std::string> toMap() const;
    //! starts from the defaults and applies the keys it knows
    static Settings fromMap(const std::map<std::string, std::string> &m, bool raw);
    static std::string curveToString(const Curve &c);
    static Curve curveFromString(const std::string &s);
    bool isDefault(bool raw) const { return *this == Settings(raw); }
};

//! point curve presets of the Point Curve menu
enum CurvePreset { CurveLinear = 0, CurveMedium, CurveStrong };
IS_DEVELOP_EXPORT Curve curvePreset(CurvePreset p);

/// Read-only view of 16-bit B,G,R,A pixels, planar or interleaved.
struct SourceView {
    int w = 0, h = 0;
    double ox = 0, oy = 0;          //!< position of pixel (0,0) in render coordinates
    const uint16_t *ch[4] = {nullptr, nullptr, nullptr, nullptr};
    int pixStep = 1;                //!< values between neighbours of one channel
    long long rowStride = 0;        //!< values between rows of one channel
    inline uint16_t at(int c, int x, int y) const { return ch[c][y * rowStride + (long long)x * pixStep]; }
};

/// Everything analyse() finds; made once per image.
struct IS_DEVELOP_EXPORT Analysis {
    int gw = 0, gh = 0;              //!< analysis grid size
    std::vector<float> logY;         //!< log2 luminance on the grid
    std::vector<float> aL, bL;       //!< guided filter coefficients, large scale
    std::vector<float> aM, bM;       //!< guided filter coefficients, Clarity scale
    std::vector<float> dark;         //!< haze map (0..1)
    std::vector<float> packed;       //!< aL bL aM bM dark interleaved, what render() reads
    float airLight[3] = {1, 1, 1};
    float caRed = 0, caBlue = 0;     //!< lateral CA: scale of R and B against G
    // statistics for Auto (linear luminance percentiles, grey-world gains)
    float p005 = 0, p05 = 0, p50 = 0.18f, p95 = 0.9f, p995 = 1;
    float greyR = 1, greyG = 1, greyB = 1;
    bool valid() const { return gw > 0; }
};

/// Where the pixels being rendered sit in the full image.
struct Frame {
    double imageW = 0, imageH = 0;   //!< full image size in full-size pixels
    double scale = 1;                //!< render pixels per full-size pixel
};

//! Builds the analysis from the whole image (any size; it is scaled down first).
IS_DEVELOP_EXPORT Analysis analyse(const SourceView &whole, bool threads = true);

/// Settings turned into tables; cheap, made again on every change.
struct IS_DEVELOP_EXPORT Prepared {
    Settings s;
    float gain[3] = {1, 1, 1};
    std::vector<float> tone;         //!< 1D tone table: log2 luminance -16..4 -> linear luminance
    std::vector<float> lut;          //!< 33^3 RGB colour table
    int lutSize = 33;
    bool needsGeometry = false;
    bool monochrome = false;
};
IS_DEVELOP_EXPORT Prepared prepare(const Settings &s, const Analysis &a);

/// What the preview should show instead of the result while a slider is Alt-dragged.
enum ViewMode { ViewNormal = 0, ViewClipHigh, ViewClipLow, ViewSharpenMask, ViewSharpenGray, ViewNoiseGray };

/**
 * Renders the rows [y0, y1) and columns [x0, x1) in render coordinates.
 * sink(y, rgba, n) gets each row as n * 4 floats (R, G, B, A, encoded 0..1).
 * The source must cover the area plus margin(); outside it the edge repeats.
 */
IS_DEVELOP_EXPORT void render(const SourceView &src, const Analysis &a, const Prepared &p, const Frame &f,
                              int x0, int y0, int x1, int y1,
                              const std::function<void(int, const float *, int)> &sink,
                              bool threads = true, ViewMode mode = ViewNormal,
                              const std::function<bool()> &cancelled = nullptr);

//! extra source pixels render() needs around an area (neighbourhoods and lens geometry)
IS_DEVELOP_EXPORT int margin(const Prepared &p, const Frame &f);

//! Auto button: Exposure, Contrast, Highlights, Shadows, Whites, Blacks from the analysis
IS_DEVELOP_EXPORT void autoTone(Settings &s, const Analysis &a);
//! Temperature/Tint that make the linear colour (r, g, b) neutral
IS_DEVELOP_EXPORT void whiteBalanceFrom(double r, double g, double b, double &temperature, double &tint);
//! Auto white balance (grey world)
IS_DEVELOP_EXPORT void autoWhiteBalance(Settings &s, const Analysis &a);
//! auto grayscale mix for the current colour settings
IS_DEVELOP_EXPORT void autoGrayMix(Settings &s);

//! the parametric curve (and the RGB point curve) as n values over 0..1, for the Tone Curve graph
IS_DEVELOP_EXPORT std::vector<float> curveForDisplay(const Settings &s, int n, bool withPointCurve);
//! a point curve sampled as n values over 0..1
IS_DEVELOP_EXPORT std::vector<float> pointCurve(const Curve &c, int n);

//! sRGB curve helpers
IS_DEVELOP_EXPORT float decode(float e);
IS_DEVELOP_EXPORT float encode(float l);

/// Reads Photoshop/Lightroom sidecar values (crs: namespace in an .xmp file or preset).
IS_DEVELOP_EXPORT bool readXmpSettings(const std::string &xmp, Settings &s);

} // namespace IsDevelop

#endif
