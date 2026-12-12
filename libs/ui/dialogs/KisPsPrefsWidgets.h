/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_PS_PREFS_WIDGETS_H
#define KIS_PS_PREFS_WIDGETS_H

#include <QString>
#include <QStringList>

class QBoxLayout;
class QCheckBox;
class QComboBox;
class QDialog;
class QLineEdit;
class QGroupBox;
class QLabel;
class QLayout;
class QListWidget;
class QPushButton;
class QVBoxLayout;
class QWidget;

/**
 * Qt-only building blocks for ImageStudio's Photoshop-style Preferences
 * dialog: page bodies, groups, greyed-out planned settings, the compact page
 * list and the rounded OK / Cancel / Prev / Next buttons. Kept free of Krita
 * classes so the preview harness renders exactly this code.
 */
namespace KisPsPrefs
{
/// A page body: a frameless scroll area whose content gets a vertical layout.
QWidget *createPage(QVBoxLayout **layout);

/// A group box with Photoshop's look (title on the frame line).
/// ownSetting is kept for callers; no tag is shown (Dk 2026-12-08).
QGroupBox *group(const QString &title, bool ownSetting = false, QVBoxLayout **layout = nullptr);

/// A greyed-out control for a Photoshop setting that is not built yet.
QCheckBox *plannedCheck(const QString &text);
QComboBox *plannedCombo(const QStringList &items);

/// "Label:  widget" row, label right-aligned to a fixed width like Photoshop.
QLayout *row(const QString &label, QWidget *field, int labelWidth = 170, QWidget *extra = nullptr);

/// Move an existing settings widget into a new layout, keeping it hidden if
/// it was hidden.
void adopt(QWidget *widget, QBoxLayout *into);

/// Formerly the blue "ImageStudio" tag; now an empty, hidden label so
/// Photoshop pages look like Photoshop.
QLabel *ownTag();

/// Info icon + text, like Photoshop's (i) notes.
QWidget *infoNote(const QString &text);

/// Text shown in the page's Description box when the pointer is over a widget.
void setDescription(QWidget *widget, const QString &title, const QString &text);

/// Photoshop's page list: compact, small left-aligned text, grey selection.
QListWidget *createPageList();
/// Adds a non-selectable heading row with a line above it.
void addPageListHeading(QListWidget *list, const QString &text);

/// Photoshop's rounded dialog buttons (OK, Cancel, Prev, Next).
QPushButton *roundButton(const QString &text, bool isDefault = false);

/// Photoshop's search field: placeholder and text light enough to read
/// on the dark title bar.
QLineEdit *searchField(const QString &placeholder);

/// Makes the dialog frameless and returns Photoshop's own title bar for it:
/// title on the left, `right` (the search field) next to the close button.
/// Dragging the bar moves the window; the close button rejects the dialog.
QWidget *dialogTitleBar(QDialog *dialog, const QString &title, QWidget *right);

/// Remove '&' mnemonics from every label, button and group title below
/// root: Photoshop's dialogs show no underlined letters.
void stripMnemonics(QWidget *root);
}

#endif
