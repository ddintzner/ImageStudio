/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_DLG_LOAD_SAVE_SELECTION_H
#define KIS_DLG_LOAD_SAVE_SELECTION_H

#include <QDialog>
#include <QPointer>

#include <KisSelectionTags.h>
#include <kis_types.h>
#include <kis_selection_mask.h>
#include "kritaui_export.h"

class KisDocument;
class KisViewManager;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QRadioButton;

/**
 * Select > Save Selection and Select > Load Selection, laid out like the
 * classic desktop editor's dialogs: Destination/Source group (Document,
 * Channel, Name or Invert), Operation group, OK/Cancel on the right.
 *
 * Saved selections are document alpha channels (see KisAlphaChannels).
 */
namespace KisLoadSaveSelection {

/// Select > Save Selection...
KRITAUI_EXPORT void saveSelection(KisViewManager *view);

/// Select > Load Selection...
KRITAUI_EXPORT void loadSelection(KisViewManager *view);

/// The Channels panel's Save Selection as Channel button: a new "Alpha N"
/// channel from the current selection, no dialog
KRITAUI_EXPORT void saveSelectionToNewChannel(KisViewManager *view);

/// Load @p channel (an alpha channel of the view's image) as the selection
KRITAUI_EXPORT void loadChannel(KisViewManager *view, KisSelectionMaskSP channel,
                                SelectionAction action);

/// Puts @p selection into @p image as a new channel (@p target null) or
/// combines it with the existing channel @p target, as one undo step
KRITAUI_EXPORT void storeInChannel(KisImageSP image, KisPixelSelectionSP selection,
                                   KisSelectionMaskSP target, const QString &name,
                                   SelectionAction action);
}

class KisDlgSaveSelection : public QDialog
{
    Q_OBJECT
public:
    KisDlgSaveSelection(KisViewManager *view, QWidget *parent = nullptr);

    KisDocument *document() const;
    KisSelectionMaskSP channel() const;     ///< null for New
    QString channelName() const;
    SelectionAction operation() const;

private:
    void fillChannels();
    void updateOperations();

    QList<QPointer<KisDocument>> m_documents;
    QComboBox *m_document {nullptr};
    QComboBox *m_channel {nullptr};
    QLineEdit *m_name {nullptr};
    QButtonGroup *m_operation {nullptr};
    QRadioButton *m_first {nullptr};
    QList<KisSelectionMaskSP> m_channels;
};

class KisDlgLoadSelection : public QDialog
{
    Q_OBJECT
public:
    KisDlgLoadSelection(KisViewManager *view, QWidget *parent = nullptr);

    /// The selection to load, already inverted if Invert is on, in the
    /// current image's bounds; null if nothing is chosen
    KisPixelSelectionSP selection() const;
    SelectionAction operation() const;

private:
    void fillChannels();

    struct Source {
        QString name;
        KisPaintDeviceSP device;    ///< a layer's pixels (use their alpha)
        KisSelectionMaskSP channel; ///< or an alpha channel
        KisMaskSP mask;             ///< or a layer mask
    };

    KisViewManager *m_view {nullptr};
    QList<QPointer<KisDocument>> m_documents;
    QList<Source> m_sources;
    QComboBox *m_document {nullptr};
    QComboBox *m_channel {nullptr};
    QCheckBox *m_invert {nullptr};
    QButtonGroup *m_operation {nullptr};
};

#endif
