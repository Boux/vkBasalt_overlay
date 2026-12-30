#include "hud_finder/draw_state.hpp"

#include <algorithm>
#include <memory>

#include "frame_recorder/frame_recorder.hpp"
#include "hud_finder/hud_canvas.hpp"
#include "hud_finder/recent_lookups.hpp"
#include "thread_exit.hpp"

namespace vkBasalt
{
    namespace
    {
        constinit thread_local RecentLookups<VkPipeline, PipelineTraits, 64> recentPipelines = {};

        PipelineTraits VKAPI_CALL lookUpPipeline(VkPipeline pipeline)
        {
            const std::shared_ptr<const RecordedPipeline> pPipeline = frameRecorder.objects.findPipeline(pipeline);
            if (!pPipeline)
                return {};

            constexpr VkColorComponentFlags RGB = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;

            PipelineTraits traits;
            traits.fragmentShader = pPipeline->fragmentShader;
            traits.isOpaque       = pPipeline->blend && !pPipeline->blend->blendEnable;
            traits.drawsColor     = !pPipeline->blend || (pPipeline->blend->colorWriteMask & RGB);
            traits.depthTest      = pPipeline->depthTest;
            traits.depthWrite     = pPipeline->depthWrite;
            traits.stencilTest    = pPipeline->stencilTest;
            if (pPipeline->stencilOps)
                traits.canDrawAgain = std::all_of(pPipeline->stencilOps->begin(), pPipeline->stencilOps->end(), [](const VkStencilOpState& state) {
                    return vkBasalt::canDrawAgain(state.failOp, state.passOp, state.depthFailOp, state.compareOp);
                });
            return traits;
        }

        PipelineTraits getPipelineTraits(VkPipeline pipeline)
        {
            const uint32_t version = frameRecorder.objects.getPipelineVersion();
            if (const PipelineTraits* pTraits = recentPipelines.find(pipeline, version))
                return *pTraits;

            const PipelineTraits traits = callBeforeThreadExit<&lookUpPipeline, PipelineTraits, VkPipeline>(pipeline);
            recentPipelines.add(pipeline, version, traits);
            return traits;
        }
    } // namespace

    void DrawState::setStencilOp(VkStencilFaceFlags faces, VkStencilOp failOp, VkStencilOp passOp, VkStencilOp depthFailOp, VkCompareOp compareOp)
    {
        const bool canDraw = canDrawAgain(failOp, passOp, depthFailOp, compareOp);
        if (faces & VK_STENCIL_FACE_FRONT_BIT)
            canFaceDrawAgain[0] = canDraw;
        if (faces & VK_STENCIL_FACE_BACK_BIT)
            canFaceDrawAgain[1] = canDraw;
    }

    const PipelineTraits& DrawState::getTraits()
    {
        if (traitsPipeline != pipeline)
        {
            traits         = getPipelineTraits(pipeline);
            traitsPipeline = pipeline;
        }
        return traits;
    }

    bool DrawState::writesDepth()
    {
        const PipelineTraits& current = getTraits();
        return current.depthTest.value_or(depthTest.value_or(false)) && current.depthWrite.value_or(depthWrite.value_or(false));
    }

    bool DrawState::canDrawStencilAgain()
    {
        const PipelineTraits& current = getTraits();
        if (!current.stencilTest.value_or(stencilTest.value_or(false)))
            return true;
        return current.canDrawAgain.value_or(canFaceDrawAgain[0] && canFaceDrawAgain[1]);
    }
} // namespace vkBasalt
