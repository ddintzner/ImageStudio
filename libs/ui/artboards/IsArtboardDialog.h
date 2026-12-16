/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef IS_ARTBOARD_DIALOG_H
#define IS_ARTBOARD_DIALOG_H

#include <QDialog>
#include <QSize>

#include <kritaui_export.h>

class QComboBox;
class QLineEdit;
class QSpinBox;

/**
 * ImageStudio: the New Artboard dialog (Name, Set Artboard to Preset,
 * Width, Height) and, without the preset list, the New Frame dialog.
 * Plain Qt so a harness can render it.
 */
class KRITAUI_EXPORT IsArtboardDialog : public QDialog
{
    Q_OBJECT
public:
    enum Kind { Artboard, Frame };

    IsArtboardDialog(Kind kind, const QString &name, const QSize &size, QWidget *parent = nullptr);

    QString name() const;
    QSize size() const;
    /// The chosen preset's name, or empty for Custom
    QString presetName() const;

private:
    void presetChosen(int index);
    void sizeEdited();

    Kind m_kind;
    QLineEdit *m_name {nullptr};
    QComboBox *m_preset {nullptr};
    QSpinBox *m_width {nullptr};
    QSpinBox *m_height {nullptr};
    bool m_updating {false};
};

#endif
