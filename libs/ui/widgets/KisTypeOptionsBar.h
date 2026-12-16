/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_TYPE_OPTIONS_BAR_H
#define KIS_TYPE_OPTIONS_BAR_H

#include <QPointer>
#include <QTimer>
#include <QWidget>

#include "kritaui_export.h"

class KisViewManager;
class QComboBox;
class QToolButton;
class QButtonGroup;

/**
 * The options bar while the Type tool is active, laid out like the classic
 * editor's: orientation, font family, font style, size, anti-aliasing,
 * alignment, colour, Warp Text, the Character/Paragraph panels toggle, and
 * Cancel / Commit while text is being typed.
 *
 * Changes go to the highlighted text while typing, else to the selected
 * type layer, else they become the settings for the next text
 * (KisTypeLayerUtils::applyProperties).
 */
class KRITAUI_EXPORT KisTypeOptionsBar : public QWidget
{
    Q_OBJECT
public:
    explicit KisTypeOptionsBar(QWidget *parent = nullptr);

    void setViewManager(KisViewManager *view);

public Q_SLOTS:
    /// reads the current settings into the controls
    void refresh();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void applyFamily(const QString &family);
    void applyStyle(int index);
    void applySize(const QString &text);
    void pickColor();
    void togglePanels();
    bool userIsEditingAField() const;

    QPointer<KisViewManager> m_view;
    QToolButton *m_orientation {nullptr};
    QComboBox *m_family {nullptr};
    QComboBox *m_style {nullptr};
    QComboBox *m_size {nullptr};
    QComboBox *m_antiAlias {nullptr};
    QButtonGroup *m_align {nullptr};
    QToolButton *m_color {nullptr};
    QToolButton *m_warp {nullptr};
    QToolButton *m_panels {nullptr};
    QToolButton *m_cancel {nullptr};
    QToolButton *m_commit {nullptr};
    QString m_styleFamily;
    QTimer m_refreshTimer;
    bool m_updating {false};
};

#endif
