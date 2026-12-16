/*
 *  SPDX-FileCopyrightText: 2009 Edward Apap <schumifer@hotmail.com>
 *  SPDX-FileCopyrightText: 2013 Juan Palacios <jpalaciosdev@gmail.com>
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef DLG_CANVASSIZE
#define DLG_CANVASSIZE

#include <QDialog>

class QLabel;
class QGroupBox;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QToolButton;

/**
 * Image > Canvas Size, laid out like Photoshop's dialog: Current Size,
 * New Size with Relative and the 3x3 anchor, canvas extension color.
 */
class DlgCanvasSize : public QDialog
{
    Q_OBJECT

public:
    enum anchor { NORTH_WEST = 0, NORTH, NORTH_EAST, WEST, CENTER, EAST, SOUTH_WEST, SOUTH, SOUTH_EAST, NONE };

    /// @param resolution in pixels per point, as KisImage stores it.
    DlgCanvasSize(QWidget *parent, int width, int height, double resolution, double bytesPerPixel = 3.0);
    ~DlgCanvasSize() override;

    qint32 width() const;
    qint32 height() const;
    /// Where the old image's top-left corner lands on the new canvas.
    qint32 xOffset() const;
    qint32 yOffset() const;

private Q_SLOTS:
    void slotWidthEdited();
    void slotHeightEdited();
    void slotWidthUnitChanged(int index);
    void slotHeightUnitChanged(int index);
    void slotRelativeToggled(bool on);
    void slotAnchorClicked();

private:
    void refreshFields(QLineEdit *skip = nullptr);
    void updateAnchorButtons();

    const int m_origWidth;
    const int m_origHeight;
    const double m_ppi;
    const double m_bytesPerPixel;

    double m_widthPx;
    double m_heightPx;
    int m_widthUnit;
    int m_heightUnit;
    int m_anchor {CENTER};
    bool m_updating {false};

    QGroupBox *m_newSizeGroup {nullptr};
    QLineEdit *m_widthEdit {nullptr};
    QLineEdit *m_heightEdit {nullptr};
    QComboBox *m_widthUnitCombo {nullptr};
    QComboBox *m_heightUnitCombo {nullptr};
    QCheckBox *m_relative {nullptr};
    QToolButton *m_anchorButtons[9];
};

#endif // DLG_CANVASSIZE
