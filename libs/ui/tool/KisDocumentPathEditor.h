/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KIS_DOCUMENT_PATH_EDITOR_H
#define KIS_DOCUMENT_PATH_EDITOR_H

#include <QPointF>
#include <QScopedPointer>

#include <KoDocumentPathHook.h>

/**
 * Edits the path selected in the Paths panel for the Path Selection and
 * Direct Selection tools. It keeps the selected anchor points in
 * KisImagePathsNotifier, which the Paths panel's canvas decoration draws.
 */
class KisDocumentPathEditor : public KoDocumentPathHook
{
public:
    KisDocumentPathEditor();
    ~KisDocumentPathEditor() override;

    bool isActive(KoCanvasBase *canvas) const override;
    void mousePress(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event) override;
    void mouseMove(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event) override;
    void mouseRelease(KoCanvasBase *canvas, Mode mode, KoPointerEvent *event) override;
    bool keyPress(KoCanvasBase *canvas, Mode mode, QKeyEvent *event) override;
    bool deleteSelection(KoCanvasBase *canvas, Mode mode) override;
    int penAutoMode(KoCanvasBase *canvas, KoPointerEvent *event) const override;
    void deactivate(KoCanvasBase *canvas) override;

private:
    struct Context;
    struct Drag;
    Context context(KoCanvasBase *canvas) const;
    QPointF imagePoint(const Context &ctx, KoPointerEvent *event) const;
    QPointF widgetPoint(const Context &ctx, KoPointerEvent *event) const;
    void cancel();

    QScopedPointer<Drag> m_drag;
};

#endif
