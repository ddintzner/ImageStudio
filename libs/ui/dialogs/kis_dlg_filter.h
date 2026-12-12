/*
*  SPDX-FileCopyrightText: 2007 Cyrille Berger <cberger@cberger.net>
*
*  SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef _KIS_DLG_FILTER_H_
#define _KIS_DLG_FILTER_H_

#include <QDialog>

#include <kis_types.h>

class KisViewManager;
class KisFilterManager;

class KisDlgFilter : public QDialog
{

    Q_OBJECT

public:

    KisDlgFilter(KisViewManager *view, KisNodeSP node, KisFilterManager *filterManager, QWidget *parent = 0);

    ~KisDlgFilter() override;

    void setFilter(KisFilterSP f, KisFilterConfigurationSP overrideDefaultConfig);

protected Q_SLOTS:

    void slotOnAccept();
    void slotOnReject();

    void createMask();

    void enablePreviewToggled(bool checked);

    void filterSelectionChanged();

public Q_SLOTS:
    void adjustSize();

private:
    void startApplyingFilter(KisFilterConfigurationSP config, const QRect &previewRect = QRect());
    //! ImageStudio: the canvas area the live preview is limited to (empty = whole layer)
    QRect visiblePreviewRect() const;
    void setDialogTitle(KisFilterSP f);
    //! ImageStudio: Photoshop layout (settings left; OK/Cancel/extras/Preview right)
    void buildPsLayout();
    //! moves the settings widget's PS side-column pieces and sets up the preset row
    void arrangeForFilter();
    void setAltReset(bool alt);
    void savePreset();
    void loadPreset();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;


private Q_SLOTS:
    void slotFilterWidgetSizeChanged();
    void updatePreview();
    void slotCanvasRegionChanged();

private:
    struct Private;
    KisDlgFilter::Private* const d;
};

#endif
