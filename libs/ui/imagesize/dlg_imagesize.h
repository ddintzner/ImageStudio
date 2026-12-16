/*
 *  SPDX-FileCopyrightText: 2004 Boudewijn Rempt <boud@valdyas.org>
 *  SPDX-FileCopyrightText: 2013 Juan Palacios <jpalaciosdev@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef DLG_IMAGESIZE
#define DLG_IMAGESIZE

#include <QDialog>
#include <QImage>

class QLabel;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QToolButton;
class QMenu;

namespace ImageSizePs { class LinkBracket; }

/**
 * Image > Image Size, laid out like Photoshop's dialog: preview on the left;
 * Image Size, Dimensions, Fit To, linked Width/Height, Resolution and
 * Resample on the right.
 */
class DlgImageSize : public QDialog
{
    Q_OBJECT

public:
    /**
     * @param bytesPerPixel bytes of one flattened pixel (colour channels only),
     *        used for the "Image Size: 34.7M" line.
     * @param preview a thumbnail of the image; may be null.
     */
    DlgImageSize(QWidget *parent, int width, int height, double resolution,
                 double bytesPerPixel = 3.0, const QImage &preview = QImage());
    ~DlgImageSize() override;

    qint32 desiredWidth() const;
    qint32 desiredHeight() const;
    double desiredResolution() const;

    /// Id of the KisFilterStrategy to resample with; empty means automatic.
    QString resampleFilterId() const;

private Q_SLOTS:
    void slotWidthEdited();
    void slotHeightEdited();
    void slotResolutionEdited();
    void slotUnitChanged(int index);
    void slotResolutionUnitChanged(int index);
    void slotResampleToggled(bool on);
    void slotLinkToggled(bool on);
    void slotFitToActivated(int index);
    void slotDimensionsUnitTriggered();

private:
    struct FitPreset {
        QString label;
        double width;   // in @c unit
        double height;
        int unit;       // ImageSizePs::LengthUnit
        double ppi;
    };

    void buildUi();
    void refreshFields(QLineEdit *skip = nullptr);
    void markCustom();
    double resolutionPpi() const { return m_ppi; }

    // original image
    const int m_origWidth;
    const int m_origHeight;
    const double m_origPpi;
    const double m_bytesPerPixel;
    QImage m_preview;

    // current values
    double m_widthPx;
    double m_heightPx;
    double m_ppi;
    int m_unit;
    int m_dimensionsUnit;
    bool m_updating {false};

    QList<FitPreset> m_presets;

    QLabel *m_sizeValue {nullptr};
    QLabel *m_dimensionsValue {nullptr};
    QToolButton *m_dimensionsButton {nullptr};
    QComboBox *m_fitTo {nullptr};
    QLineEdit *m_widthEdit {nullptr};
    QLineEdit *m_heightEdit {nullptr};
    QComboBox *m_widthUnit {nullptr};
    QComboBox *m_heightUnit {nullptr};
    QLineEdit *m_resolutionEdit {nullptr};
    QComboBox *m_resolutionUnit {nullptr};
    QCheckBox *m_resample {nullptr};
    QComboBox *m_resampleMethod {nullptr};
    ImageSizePs::LinkBracket *m_link {nullptr};
    QWidget *m_previewWidget {nullptr};
};

#endif // DLG_IMAGESIZE
