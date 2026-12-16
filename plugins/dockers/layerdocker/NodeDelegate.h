/*
  SPDX-FileCopyrightText: 2006 Gábor Lehel <illissius@gmail.com>

  SPDX-License-Identifier: LGPL-2.0-or-later
*/

#ifndef KIS_DOCUMENT_SECTION_DELEGATE_H
#define KIS_DOCUMENT_SECTION_DELEGATE_H

#include <QAbstractItemDelegate>
#include <QStyleOptionViewItem>
class QMouseEvent;
class NodeView;

class KisNodeModel;

/**
 * See KisNodeModel and NodeView.
 *
 * A delegate provides the gui machinery, using Qt's model/view terminology.
 * This class is owned by NodeView to do the work of generating the
 * graphical representation of each item.
 */
class NodeDelegate: public QAbstractItemDelegate
{
    Q_OBJECT

public:
    explicit NodeDelegate(NodeView *view, QObject *parent = 0);
    ~NodeDelegate() override;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void drawBranches(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) override;

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex& index) const override;

    void toggleSolo(const QModelIndex &index);
    /// ImageStudio: show or hide one layer, as a plain click on its eye
    void toggleVisible(const QModelIndex &index);

    void slotUpdateIcon();

public:
    /// ImageStudio: true if \p pos is on the layer thumbnail of \p index's row
    bool isThumbnailAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &pos) const;
    /// ImageStudio: whether \p pos is on the layer mask thumbnail of the row
    bool isMaskThumbnailAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &pos) const;
    /// ImageStudio: the effects-stack row under \p pos (0 = "Effects", 1.. = an
    /// effect), or -1 when \p pos is not on the layer's effects stack
    int effectsRowAt(const QStyleOptionViewItem &option, const QModelIndex &index, const QPoint &pos) const;

Q_SIGNALS:
    void resetVisibilityStasis();
    /// ImageStudio: double-click on the fx badge or the effects stack
    void sigOpenLayerStyle();
    /// ImageStudio: double-click on a layer mask: show the Properties panel
    void sigOpenProperties();
    /// ImageStudio: double-click on a layer thumbnail (Layer Style, or the
    /// Properties panel for an adjustment or fill layer)
    void sigThumbnailDoubleClicked();
    /// ImageStudio: a modifier-click on a layer mask (Qt::KeyboardModifiers)
    void sigMaskClicked(int modifiers);
    /// ImageStudio: Alt-click on a layer row
    void sigFitLayerToScreen();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    typedef KisNodeModel Model;
    typedef NodeView View;
    class Private;
    Private* const d;

    static QStyleOptionViewItem getOptions(const QStyleOptionViewItem &option, const QModelIndex &index);
    void drawProgressBar(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    void drawColorLabel(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void drawFrame(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    QRect thumbnailClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    /// ImageStudio: the layer mask's thumbnail on its layer's row, or an invalid rect
    QRect maskThumbnailClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    /// ImageStudio: the chain between the layer and mask thumbnails
    QRect maskLinkClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    /// ImageStudio: everything before the layer name (arrow, thumbnail or folder, mask)
    QRect leadingRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;

    // ImageStudio: the layer's effects stack, drawn under its row
    int effectsRowCount(const QModelIndex &index) const;
    QStyleOptionViewItem mainRowOption(const QStyleOptionViewItem &option) const;
    QRect fxBadgeRect(const QStyleOptionViewItem &mainOption, const QModelIndex &index) const;
    QRect effectEyeRect(const QStyleOptionViewItem &option, const QModelIndex &index, int row) const;
    void drawFxBadge(QPainter *p, const QStyleOptionViewItem &mainOption, const QModelIndex &index) const;
    void drawEffects(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    bool effectsEditorEvent(QMouseEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index);
    void drawThumbnail(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    QRect iconsRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    QRect textRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void drawText(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void drawIcons(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    QRect visibilityClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void drawVisibilityIcon(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    QRect decorationClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void drawDecoration(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void drawExpandButton(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;
    void drawAnimatedDecoration(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const;

    void drawSelectedButton(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index,
                            QStyle *style) const;

    // In here we handle the intricacies required to tie the state of selection and "current" index.
    void changeSelectionAndCurrentIndex(const QModelIndex &index);

    // The area taken by the color preview rect for some types of filter masks.
    QRect filterColorClickRect(const QStyleOptionViewItem &option, const QModelIndex &index) const;

public Q_SLOTS:
    void slotConfigChanged();
private Q_SLOTS:
    void slotResetState();
};

#endif
