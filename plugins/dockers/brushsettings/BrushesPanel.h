/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef BRUSHES_PANEL_H
#define BRUSHES_PANEL_H

#include <functional>

#include <QAbstractScrollArea>
#include <QImage>
#include <QSet>
#include <QVector>
#include <QWidget>

#include "BrushSettingsWidgets.h"

class QLineEdit;
class QSlider;
class QToolButton;
class BrushSettingsSlider;

/// one brush preset in the Brushes panel
struct BrushesPanelItem {
    int resourceId {-1};
    QString name;
    QString md5;
    BrushPanelIcons::Kind tool {BrushPanelIcons::BrushTool};
};

/// a brush group: a tag, or the brushes of an imported .abr file
struct BrushesPanelGroup {
    QString key;            ///< "tag:<url>" or "storage:<location>", saved with the open groups
    QString name;
    bool editable {false};  ///< tag groups can be renamed, deleted and dropped on
    int depth {0};
    QVector<int> items;     ///< indexes into the item list
    QVector<int> children;  ///< indexes into the group list
};

struct BrushesPanelContent {
    QVector<BrushesPanelItem> items;
    QVector<BrushesPanelGroup> groups;
    QVector<int> topGroups;     ///< groups at the top level, in order
    QVector<int> looseItems;    ///< brushes in no group, shown after the groups
};

/**
 * The list of the Brushes panel: groups that fold open, each showing its
 * brushes as stroke thumbnails with names, two or more to a row.
 */
class QTimer;
class QLabel;

class BrushGroupView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    enum ViewMode { StrokeView, NameView };

    /// a thumbnail by resource, in device pixels; a null image while it is being painted
    using ThumbnailProvider = std::function<QImage(const BrushesPanelItem &item, const QSize &devicePixels)>;

    BrushGroupView(QWidget *parent = nullptr);

    void setContent(const BrushesPanelContent &content);
    const BrushesPanelContent &content() const { return m_content; }

    void setThumbnailProvider(const ThumbnailProvider &provider);
    void setFilter(const QString &text);
    void setThumbnailHeight(int height);
    int thumbnailHeight() const { return m_thumbHeight; }
    void setViewMode(ViewMode mode);
    ViewMode viewMode() const { return m_viewMode; }

    /// the classic panel's view options, which combine: Brush Name, Brush
    /// Stroke, Brush Tip and Show Additional Preset Info
    void setViewOptions(bool names, bool strokes, bool tips, bool info);
    bool showNames() const { return m_showNames; }
    bool showStrokes() const { return m_showStrokes; }
    bool showTips() const { return m_showTips; }
    bool showInfo() const { return m_showInfo; }
    void setTipProvider(const ThumbnailProvider &provider) { m_tipProvider = provider; }
    /// short text such as the size, shown with Show Additional Preset Info
    void setInfoProvider(const std::function<QString(const BrushesPanelItem &)> &provider) { m_infoProvider = provider; }

    void setCurrentResource(int resourceId);
    int currentResource() const { return m_current; }
    /// the group of the current brush, or the last group clicked; -1 for none
    int currentGroup() const { return m_currentGroup; }

    QSet<QString> expandedGroups() const { return m_expanded; }
    void setExpandedGroups(const QSet<QString> &keys);

    /// repaint after a thumbnail arrived
    void thumbnailsChanged();

Q_SIGNALS:
    void brushActivated(int resourceId);
    void brushRenameRequested(int resourceId);
    void groupRenameRequested(int group);
    /// @p group is -1 for empty space, @p resourceId -1 for a group row
    void contextMenuRequested(int group, int resourceId, const QPoint &globalPos);
    void brushDropped(int resourceId, int fromGroup, int toGroup);
    /// Alt-click on a brush, as in the classic editor: delete without asking
    void brushDeleteRequested(int resourceId);
    void expandedGroupsChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void leaveEvent(QEvent *event) override;

private:
    struct Row {
        enum Type { Header, Items } type {Header};
        int group {-1};     ///< the group this row shows or belongs to
        int depth {0};
        QVector<int> items;
        int y {0};
        int height {0};
    };
    struct Hit {
        int row {-1};
        int group {-1};
        int item {-1};      ///< index into the item list
        QRect rect;
    };

    void relayout();
    void addGroupRows(int group, int depth);
    void addItemRows(const QVector<int> &items, int group, int depth);
    bool matches(int item) const;
    bool groupHasMatches(int group) const;
    int columns(int depth) const;
    QRect itemRect(const Row &row, int column) const;
    Hit hitAt(const QPoint &pos) const;
    int groupOfItem(int item) const;

    void paintHeader(QPainter &p, const Row &row, const QRect &rect);
    void paintItem(QPainter &p, const BrushesPanelItem &item, const QRect &rect, bool current);

private:
    BrushesPanelContent m_content;
    ThumbnailProvider m_provider;
    ThumbnailProvider m_tipProvider;
    std::function<QString(const BrushesPanelItem &)> m_infoProvider;
    bool m_showNames {true};
    bool m_showStrokes {true};
    bool m_showTips {false};
    bool m_showInfo {false};
    QTimer *m_hoverTimer {nullptr};
    QLabel *m_hoverPreview {nullptr};
    int m_hoverItem {-1};
    QPoint m_hoverPos;
    void showHoverPreview();
    void hideHoverPreview();
    QString m_filter;
    ViewMode m_viewMode {StrokeView};
    int m_thumbHeight {45};
    int m_current {-1};
    int m_currentGroup {-1};
    QSet<QString> m_expanded;
    QVector<Row> m_rows;
    int m_contentHeight {0};
    QPoint m_pressPos;
    int m_pressItem {-1};
    int m_pressGroup {-1};
    int m_dropGroup {-1};
};

/// the row of recently used brushes, each with its tip and size
class BrushRecentStrip : public QWidget
{
    Q_OBJECT
public:
    struct Entry {
        BrushesPanelItem item;
        int size {0};
    };
    using TipProvider = std::function<QImage(const BrushesPanelItem &item, const QSize &devicePixels)>;

    BrushRecentStrip(QWidget *parent = nullptr);
    void setEntries(const QVector<Entry> &entries);
    void setTipProvider(const TipProvider &provider);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    void brushActivated(int resourceId);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QRect tileRect(int index) const;

    QVector<Entry> m_entries;
    TipProvider m_provider;
};

/**
 * The Brushes panel without its dock: brush size, search, recent brushes,
 * the brush groups and the bottom bar.
 */
class BrushesPanel : public QWidget
{
    Q_OBJECT
public:
    BrushesPanel(QWidget *parent = nullptr);

    BrushSettingsSlider *sizeSlider() const { return m_size; }
    QToolButton *settingsButton() const { return m_settingsButton; }
    QLineEdit *searchField() const { return m_search; }
    BrushRecentStrip *recentStrip() const { return m_recent; }
    BrushGroupView *groupView() const { return m_view; }
    QSlider *thumbnailSlider() const { return m_thumbSlider; }

    void setSearchVisible(bool visible);
    void setRecentVisible(bool visible);

Q_SIGNALS:
    void newGroupRequested();
    void newBrushRequested();
    void deleteRequested();

private:
    BrushSettingsSlider *m_size {nullptr};
    QToolButton *m_settingsButton {nullptr};
    QWidget *m_searchRow {nullptr};
    QLineEdit *m_search {nullptr};
    BrushRecentStrip *m_recent {nullptr};
    BrushGroupView *m_view {nullptr};
    QSlider *m_thumbSlider {nullptr};
};

class BrushTipAngleWidget;

/**
 * The brush picker of the options bar, as in Photoshop: the tip with its
 * angle and roundness, Size and Hardness, the gear menu and New Brush,
 * then search, recent brushes and the brush groups, and the thumbnail
 * size at the bottom. Shows the same groups as the Brushes panel.
 */
class BrushPresetPicker : public QWidget
{
    Q_OBJECT
public:
    BrushPresetPicker(QWidget *parent = nullptr);

    BrushTipAngleWidget *angleWidget() const { return m_angle; }
    BrushSettingsSlider *sizeSlider() const { return m_size; }
    BrushSettingsSlider *hardnessSlider() const { return m_hardness; }
    QToolButton *menuButton() const { return m_menuButton; }
    QLineEdit *searchField() const { return m_search; }
    BrushRecentStrip *recentStrip() const { return m_recent; }
    BrushGroupView *groupView() const { return m_view; }
    QSlider *thumbnailSlider() const { return m_thumbSlider; }

    void setSearchVisible(bool visible);
    void setRecentVisible(bool visible);
    /// Hardness and roundness only apply to round tips; image tips grey them out
    void setTipControlsEnabled(bool hardness, bool angle);

    /// the size the picker opens at: the size it was last resized to
    void setPreferredSize(const QSize &size) { m_preferredSize = size; updateGeometry(); }
    QSize sizeHint() const override;

Q_SIGNALS:
    void newBrushRequested();
    /// the user is done: a double-click on a brush, or Enter
    void closeRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    BrushTipAngleWidget *m_angle {nullptr};
    BrushSettingsSlider *m_size {nullptr};
    BrushSettingsSlider *m_hardness {nullptr};
    QToolButton *m_menuButton {nullptr};
    QWidget *m_searchRow {nullptr};
    QLineEdit *m_search {nullptr};
    BrushRecentStrip *m_recent {nullptr};
    BrushGroupView *m_view {nullptr};
    QSlider *m_thumbSlider {nullptr};
    QSize m_preferredSize {430, 520};
};

#endif // BRUSHES_PANEL_H
