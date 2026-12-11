/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef IS_LIQUIFY_DIALOG_H
#define IS_LIQUIFY_DIALOG_H

#include <QDialog>
#include <QImage>
#include <QList>

#include <filter/kis_filter.h>

class IsLiquifyCanvas;

/// What the Liquify window works on (filled from KisFilter::WorkspaceContext).
struct IsLiquifyInput {
    QString title;              //!< document name, e.g. "santa.psd"
    QImage layer;               //!< the active layer over the canvas, display colours
    QImage backdrop;            //!< all visible layers merged, same size
    QImage selection;           //!< Grayscale8 selection over the canvas, null if none
    QList<qreal> horizontalGuides;
    QList<qreal> verticalGuides;
    KisFilterConfigurationSP lastConfiguration;
};
class IsPsValueField;
class IsLiquifyRow;
class QAbstractButton;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QPushButton;
class QToolButton;
class QVBoxLayout;

/**
 * PS 2019's Liquify window: tools on the left (Push Warp, Reconstruct,
 * Smooth, Twirl Clockwise, Pucker, Bloat, Push Left, Freeze Mask, Thaw
 * Mask, Face (later), Hand, Zoom), the layer in the middle, Properties on
 * the right (Brush Tool Options, Face-Aware Liquify (later), Load Mesh
 * Options, Mask Options, View Options, Brush Reconstruct Options) and
 * Preview / Cancel / OK at the bottom. Keys as in PS.
 */
class IsLiquifyDialog : public QDialog
{
    Q_OBJECT
public:
    IsLiquifyDialog(const IsLiquifyInput &context, QWidget *parent = nullptr);
    ~IsLiquifyDialog() override;

    //! the mesh to store in the filter configuration
    QByteArray meshBytes() const;
    bool pinEdges() const;

protected:
    void done(int r) override;

private:
    void buildTools(QVBoxLayout *column);
    QWidget *buildPanel();
    void setTool(int tool);
    void syncBrush();
    void updateTitle();
    void updateAltState();
    void loadMesh();
    void saveMesh();
    void loadLastMesh();
    void maskOp(int op, int source);
    void reconstructDialog();
    void resetAll();
    void saveSettings();

    IsLiquifyInput m_ctx;
    IsLiquifyCanvas *m_canvas = nullptr;
    QButtonGroup *m_tools = nullptr;
    IsLiquifyRow *m_size = nullptr;
    IsLiquifyRow *m_density = nullptr;
    IsLiquifyRow *m_pressure = nullptr;
    IsLiquifyRow *m_rate = nullptr;
    QCheckBox *m_stylus = nullptr;
    QCheckBox *m_pin = nullptr;
    QPushButton *m_loadLast = nullptr;
    QCheckBox *m_showGuides = nullptr;
    QCheckBox *m_showImage = nullptr;
    QCheckBox *m_showMesh = nullptr;
    QComboBox *m_meshSize = nullptr;
    QComboBox *m_meshColor = nullptr;
    QCheckBox *m_showMask = nullptr;
    QComboBox *m_maskColor = nullptr;
    QCheckBox *m_showBackdrop = nullptr;
    QComboBox *m_backdropUse = nullptr;
    QComboBox *m_backdropMode = nullptr;
    IsLiquifyRow *m_backdropOpacity = nullptr;
    QCheckBox *m_preview = nullptr;
    QPushButton *m_cancel = nullptr;
    QComboBox *m_zoom = nullptr;
    bool m_altShown = false;
};

#endif
