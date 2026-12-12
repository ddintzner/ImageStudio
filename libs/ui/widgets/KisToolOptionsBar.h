/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KIS_TOOL_OPTIONS_BAR_H
#define KIS_TOOL_OPTIONS_BAR_H

#include <QHash>
#include <QPointF>
#include <QPointer>
#include <QVariant>
#include <QWidget>

#include <kritaui_export.h>

class QAction;
class QButtonGroup;
class QHBoxLayout;
class QMenu;
class QToolButton;

/**
 * ImageStudio: the options bar of one tool, laid out like the classic
 * editor's. One class builds every bar that is not the painting, selection
 * or Move bar: the retouching tools (Dodge, Burn, Sponge, Blur, Sharpen,
 * Smudge, Spot Healing), Crop, Eyedropper, Ruler, Gradient, Paint Bucket,
 * the pen, path and shape tools, Hand, Zoom and Rotate View.
 *
 * Every control has a key. The owner (KisPaintopBox) reads and writes
 * values by key and listens to optionChanged / actionTriggered, so the
 * bar stays plain Qt and a harness can render it without the app.
 *
 * Bars that use the shared blend Mode and Opacity controls (Gradient,
 * Paint Bucket, shapes in Pixels mode) leave an empty modeSlot() where the
 * owner puts those controls while the bar is shown.
 *
 * The shape tools and the Pen have three groups the owner shows by the
 * mode list: "shapeGroup" (Fill, Stroke, W/H), "pixelsGroup" (Mode,
 * Opacity, Anti-alias) and "pathGroup" (Make: Selection, Mask, Shape).
 */
class KRITAUI_EXPORT KisToolOptionsBar : public QWidget
{
    Q_OBJECT
public:
    /// Bar ids, also the names used in the tool-to-bar table
    static QStringList barIds();
    /// The bar for @p barId, or nullptr for an unknown id
    static KisToolOptionsBar *create(const QString &barId, QWidget *parent = nullptr);

    QString barId() const { return m_barId; }

    /// Where the owner puts the shared Mode and Opacity controls, or nullptr
    QWidget *modeSlot() const { return m_modeSlot; }

    bool hasOption(const QString &key) const;
    QVariant option(const QString &key) const;

    /// A button the owner fills in, such as the gradient or pattern picker
    QToolButton *button(const QString &key) const;
    /// The widget of control @p key (a field, list, button or group), or nullptr
    QWidget *control(const QString &key) const { return m_controls.value(key); }

    /// Shows a gradient or pattern on its picker button
    void setSwatch(const QString &key, const QImage &image);

public Q_SLOTS:
    /// Sets a control without emitting optionChanged
    void setOption(const QString &key, const QVariant &value);
    void setOptionEnabled(const QString &key, bool enabled);
    void setOptionVisible(const QString &key, bool visible);
    /// Greys one entry of a list or of a menu choice
    void setItemEnabled(const QString &key, int index, bool enabled);
    /// Ruler: passes the measured line on as lineChanged
    void setLine(const QPointF &start, const QPointF &end) { Q_EMIT lineChanged(start, end); }

Q_SIGNALS:
    void optionChanged(const QString &key, const QVariant &value);
    /// A push button or a plain menu item
    void actionTriggered(const QString &key);
    void lineChanged(const QPointF &start, const QPointF &end);

private:
    explicit KisToolOptionsBar(const QString &barId, QWidget *parent);

    // building blocks, each adds to the bar's layout
    void separator();
    void label(const QString &text);
    void field(const QString &key, const QString &caption, const QString &suffix, qreal min, qreal max,
               qreal value, bool chevron = true, int width = 0);
    void angleField(const QString &key = QStringLiteral("angle"));
    void check(const QString &key, const QString &text, bool on, const QString &toolTip = QString());
    void combo(const QString &key, const QString &caption, const QStringList &items, int current,
               int minWidth = 0, const QList<int> &disabledItems = {});
    void toggle(const QString &key, const QString &icon, const QString &toolTip, bool on = false);
    void push(const QString &key, const QString &text, const QString &toolTip = QString());
    void iconPush(const QString &key, const QString &icon, const QString &toolTip);
    void iconGroup(const QString &key, const QStringList &icons, const QStringList &toolTips, int current);
    void radioGroup(const QString &key, const QString &caption, const QStringList &items, int current,
                    const QList<int> &disabledItems = {});
    QMenu *menuButton(const QString &key, const QString &icon, const QString &toolTip);
    void menuItem(QMenu *menu, const QString &key, const QString &text, bool checkable = false,
                  bool on = false, bool enabled = true);
    void menuChoice(QMenu *menu, const QString &key, const QStringList &items, int current);
    void readout(const QString &key, const QString &caption, int width = 52);
    void swatch(const QString &key, const QString &toolTip, int width);
    void addModeSlot();
    /// Puts what is added until endGroup() in one widget, shown and hidden
    /// as a whole with setOptionVisible(@p key)
    void beginGroup(const QString &key);
    void endGroup();
    /// Fill, Stroke, stroke width / type and W, link, H of the shape tools and the Pen
    void shapeStyleControls();
    void commitCancel();
    void stretch();

    // the bars
    void buildRetouch();
    void buildSpotHealing();
    void buildCrop();
    void buildEyedropper();
    void buildRuler();
    void buildGradient();
    void buildFill();
    void buildFillExtra();
    void buildPen(bool freeform);
    void buildPathSelect();
    void buildShape();
    void buildHand();
    void buildZoom();
    void buildRotateView();
    void buildArtboard();
    void buildFrame();
    void buildMagnetic();
    void buildExtra();
    void pathButtons(bool shapeMenus);

    QString m_barId;
    QHBoxLayout *m_layout {nullptr};
    QHBoxLayout *m_outerLayout {nullptr};     ///< while a group is being built
    QWidget *m_group {nullptr};
    QString m_groupKey;
    QWidget *m_modeSlot {nullptr};
    QHash<QString, QPointer<QWidget>> m_controls;
    QHash<QString, QButtonGroup *> m_groups;
    QHash<QString, QAction *> m_actions;
    QHash<QString, QList<QAction *>> m_choices;
    QHash<QString, QList<QWidget *>> m_extras;   ///< captions and icons that go with a control
};

#endif
