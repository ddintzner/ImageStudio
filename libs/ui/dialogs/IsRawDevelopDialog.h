/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_RAW_DEVELOP_DIALOG_H
#define IS_RAW_DEVELOP_DIALOG_H

#include <QDialog>
#include <QPointer>
#include <QSize>

#include <functional>
#include <memory>
#include <vector>

#include <kis_types.h>

#include "IsDevelopEngine.h"
#include "kritaui_export.h"

class KisPropertiesConfiguration;

/**
 * The Raw Develop workspace (our Camera Raw): Filter > Raw Develop
 * Filter... (Shift+Ctrl+A) on a layer, and the window raw files open in.
 *
 * Layout follows the PS 2019 Camera Raw 11 dialog: tools across the top,
 * a large preview with zoom and Before/After views, histogram and readout
 * at the top right, eleven panel tabs (Basic, Tone Curve, Detail,
 * HSL/Grayscale, Split Toning, Lens Corrections, Transform, Effects,
 * Calibration, Presets, Snapshots), and OK/Cancel (filter) or
 * Open Image/Done/Cancel (raw files).
 *
 * The preview renders a screen-size copy with IsDevelopEngine on a worker
 * thread; while a slider is dragged a half-size draft is drawn first. At
 * zoom levels above the copy's size the visible area is rendered from the
 * full-size pixels.
 */
class KRITAUI_EXPORT IsRawDevelopDialog : public QDialog
{
    Q_OBJECT
public:
    enum Mode { FilterMode, OpenMode };
    enum OpenResult { Cancelled, OpenImage, Done };

    /// 16-bit BGRA pixels of an area of the image at a given scale
    struct Pixels {
        int w = 0, h = 0;
        std::vector<quint16> bgra;
    };
    /**
     * Returns the pixels of \p fullRect (full-size coordinates) scaled by
     * \p scale (<= 1). Called on a worker thread.
     */
    using RegionProvider = std::function<bool(const QRect &fullRect, double scale, Pixels &out)>;

    struct Info {
        QString fileName;      //!< raw file name (Open mode)
        QString camera;        //!< camera make and model
        QString shot;          //!< "f/2.8  1/250 s  ISO 800  50 mm"
    };

    IsRawDevelopDialog(Mode mode, QWidget *parent = nullptr);
    ~IsRawDevelopDialog() override;

    /**
     * The image: full size, a whole-image copy (any size, long side about
     * 2048 px works best) and the provider for zoomed-in areas.
     */
    void setImage(const QSize &fullSize, Pixels proxy, RegionProvider provider);
    void setInfo(const Info &info);

    void setSettings(const IsDevelop::Settings &s);
    IsDevelop::Settings settings() const;

    //! Open mode: which button closed the window
    OpenResult openResult() const;
    //! Open mode: workflow options (8 or 16 bits per channel)
    bool sixteenBit() const;
    void setSixteenBit(bool on);

    // ---- helpers used by the filter, the raw importer and the filter manager

    //! Runs the workspace for a layer. Returns false on Cancel. \p io holds the start and the result.
    static bool runFilter(QWidget *parent, KisPaintDeviceSP device, const QRect &imageBounds,
                          IsDevelop::Settings &io);
    //! downscaled copy of BGRA16 pixels (area average), long side at most \p maxSide
    static Pixels scaled(const quint16 *bgra, int w, int h, int maxSide);
    static IsDevelop::Settings fromConfiguration(const KisPropertiesConfiguration *config, bool raw = false);
    static void toConfiguration(const IsDevelop::Settings &s, KisPropertiesConfiguration *config);
    //! settings file text (presets, sidecars): one "key=value" per line
    static QString toText(const IsDevelop::Settings &s);
    static IsDevelop::Settings fromText(const QString &text, bool raw);
    //! the defaults saved with "Save New Raw Develop Defaults"
    static IsDevelop::Settings savedDefaults(bool raw);
    //! remembered for the panel menu's "Previous Conversion"
    static void rememberPrevious(const IsDevelop::Settings &s);

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void showEvent(QShowEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

#endif
