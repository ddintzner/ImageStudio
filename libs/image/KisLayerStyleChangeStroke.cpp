/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisLayerStyleChangeStroke.h"

#include <QAtomicInt>
#include <QSharedPointer>

#include "kis_image.h"
#include "kis_layer.h"
#include "kis_psd_layer_style.h"
#include "kis_abstract_projection_plane.h"
#include "kis_layer_style_projection_plane.h"
#include <QMutex>
#include "kis_stroke_strategy_undo_command_based.h"
#include "kis_processing_applicator.h"
#include "commands_new/kis_set_layer_style_command.h"
#include "commands_new/KisHoldUIUpdatesCommand.h"

namespace {

/// what the low-res pass leaves for the full-resolution pass
struct PreviewState
{
    QAtomicInt applied {0};
    QMutex mutex;
    KisLayerStyleProjectionPlaneSP rendersBefore; // the plane before the preview replaced it
};

/**
 * The full-resolution command. When the low-res pass already gave the layer
 * this very style object, its first redo only re-renders (setDirty): calling
 * setLayerStyle() again would build a new projection plane that adopts the
 * low-res pass's plane, for no gain.
 */
class SetStyleAfterPreviewCommand : public KisSetLayerStyleCommand
{
public:
    SetStyleAfterPreviewCommand(KisLayerSP layer, KisPSDLayerStyleSP oldStyle, KisPSDLayerStyleSP newStyle,
                                QSharedPointer<PreviewState> previewApplied)
        : KisSetLayerStyleCommand(layer, oldStyle, newStyle),
          m_layer(layer),
          m_newStyle(newStyle),
          m_previewApplied(previewApplied)
    {
    }

    void redo() override {
        QSharedPointer<PreviewState> state = m_previewApplied;
        m_previewApplied.clear(); // later redos (after undo) are ordinary

        if (state && state->applied.loadAcquire() && m_layer->layerStyle() == m_newStyle) {
            KisLayerStyleProjectionPlaneSP before;
            {
                QMutexLocker l(&state->mutex);
                before = state->rendersBefore;
                state->rendersBefore.clear();
            }
            /**
             * A new plane again, adopting from the plane *before* the
             * preview: at full resolution unchanged effects keep their
             * renders and recolorable ones (shadow opacity/color...) get
             * restyled, which the low-res pass can't do. The preview plane
             * only ever had low-res renders.
             */
            const QRect oldRect = m_layer->projectionPlane()->changeRect(m_layer->extent(), KisLayer::N_FILTHY);
            m_layer->setLayerStyleAdoptingFrom(m_newStyle, before);
            const QRect newRect = m_layer->projectionPlane()->changeRect(m_layer->extent(), KisLayer::N_FILTHY);
            m_layer->setDirty(oldRect | newRect);
            return;
        }
        KisSetLayerStyleCommand::redo();
    }

private:
    KisLayerSP m_layer;
    KisPSDLayerStyleSP m_newStyle;
    QSharedPointer<PreviewState> m_previewApplied;
};

/**
 * The low-res (Instant Preview) pass: sets the style and renders the layer at
 * the stroke's level of detail. Its command goes to the LoD undo store, which
 * is thrown away; the full-resolution stroke records the real undo step.
 */
class PreviewCommand : public KisSetLayerStyleCommand
{
public:
    PreviewCommand(KisLayerSP layer, KisPSDLayerStyleSP oldStyle, KisPSDLayerStyleSP newStyle,
                   QSharedPointer<PreviewState> previewApplied)
        : KisSetLayerStyleCommand(layer, oldStyle, newStyle),
          m_layer(layer),
          m_newStyle(newStyle),
          m_previewApplied(previewApplied)
    {
    }

    void redo() override {
        {
            QMutexLocker l(&m_previewApplied->mutex);
            m_previewApplied->rendersBefore = m_layer->layerStyleRenders();
        }
        // the preview plane adopts nothing: copying full-res renders would
        // cost more than the low-res pass itself
        const QRect oldRect = m_layer->projectionPlane()->changeRect(m_layer->extent(), KisLayer::N_FILTHY);
        m_layer->setLayerStyleAdoptingFrom(m_newStyle, KisLayerStyleProjectionPlaneSP());
        const QRect newRect = m_layer->projectionPlane()->changeRect(m_layer->extent(), KisLayer::N_FILTHY);
        m_layer->setDirty(oldRect | newRect);
        m_previewApplied->applied.storeRelease(1);
    }

private:
    KisLayerSP m_layer;
    KisPSDLayerStyleSP m_newStyle;
    QSharedPointer<PreviewState> m_previewApplied;
};

/**
 * A job for the full-resolution stroke only: its low-res twin does nothing
 * (the strokes queue gives every job of a stroke with a low-res buddy a
 * clone for the buddy).
 */
class Lod0OnlyData : public KisStrokeStrategyUndoCommandBased::Data
{
public:
    Lod0OnlyData(KUndo2Command *command, Sequentiality sequentiality)
        : Data(KUndo2CommandSP(command), false, sequentiality, NORMAL)
    {
    }

    KisStrokeJobData* createLodClone(int levelOfDetail) override {
        Q_UNUSED(levelOfDetail);
        return new Data(KUndo2CommandSP(), false, sequentiality(), exclusivity(), false);
    }
};

class Strategy : public KisStrokeStrategyUndoCommandBased
{
public:
    Strategy(KisImageSP image, KisLayerSP layer,
             KisPSDLayerStyleSP oldStyle, KisPSDLayerStyleSP newStyle,
             QSharedPointer<PreviewState> previewApplied,
             KUndo2CommandSP initCommand = KUndo2CommandSP())
        : KisStrokeStrategyUndoCommandBased(kundo2_i18n("Change Layer Style"), false,
                                            image.data(), initCommand),
          m_image(image),
          m_layer(layer),
          m_oldStyle(oldStyle),
          m_newStyle(newStyle),
          m_previewApplied(previewApplied)
    {
    }

    KisStrokeStrategy* createLodClone(int levelOfDetail) override {
        Q_UNUSED(levelOfDetail);
        if (!m_layer->supportsLodPainting()) return 0;

        KUndo2CommandSP cmd(new PreviewCommand(m_layer, m_oldStyle, m_newStyle, m_previewApplied));
        return new Strategy(m_image, m_layer, m_oldStyle, m_newStyle, m_previewApplied, cmd);
    }

private:
    KisImageSP m_image;
    KisLayerSP m_layer;
    KisPSDLayerStyleSP m_oldStyle;
    KisPSDLayerStyleSP m_newStyle;
    QSharedPointer<PreviewState> m_previewApplied;
};

}

void KisLayerStyleChangeStroke::run(KisImageSP image, KisLayerSP layer,
                                    KisPSDLayerStyleSP oldStyle, KisPSDLayerStyleSP newStyle)
{
    /**
     * Off by default until the batch 15 undo_redo crash is cleared: then
     * it's the plain one-redraw command stroke from before (opt in with
     * IMAGESTUDIO_FX_LOD_STYLE=1).
     */
    static const bool lodStyleEnabled = qEnvironmentVariableIntValue("IMAGESTUDIO_FX_LOD_STYLE") > 0;
    if (!lodStyleEnabled) {
        KisProcessingApplicator::runSingleCommandStrokeInOneRedraw(image, new KisSetLayerStyleCommand(layer, oldStyle, newStyle));
        return;
    }

    QSharedPointer<PreviewState> previewApplied(new PreviewState());

    KisStrokeId id = image->startStroke(new Strategy(image, layer, oldStyle, newStyle, previewApplied));

    // the full-resolution pass reaches the canvas in one go (the low-res
    // preview stays on screen until then); same as runSingleCommandStrokeInOneRedraw
    image->addJob(id, new Lod0OnlyData(new KisHoldUIUpdatesCommand(image.data(), KisCommandUtils::FlipFlopCommand::INITIALIZING),
                                       KisStrokeJobData::BARRIER));
    image->addJob(id, new Lod0OnlyData(new SetStyleAfterPreviewCommand(layer, oldStyle, newStyle, previewApplied),
                                       KisStrokeJobData::SEQUENTIAL));
    image->addJob(id, new Lod0OnlyData(new KisHoldUIUpdatesCommand(image.data(), KisCommandUtils::FlipFlopCommand::FINALIZING),
                                       KisStrokeJobData::BARRIER));
    image->endStroke(id);
}
