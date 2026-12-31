#include "frame_recorder/tracked_objects.hpp"

#include <algorithm>
#include <string_view>

namespace vkBasalt
{
    namespace
    {
        using scoped_lock = std::lock_guard<std::mutex>;

        constexpr VkGraphicsPipelineLibraryFlagsEXT ALL_PARTS =
            VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT | VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT
            | VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT | VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT;

        template<typename T>
        const T* findInChain(const void* pNext, VkStructureType type)
        {
            const VkBaseInStructure* pStruct = (const VkBaseInStructure*) pNext;
            while (pStruct && pStruct->sType != type)
                pStruct = pStruct->pNext;
            return (const T*) pStruct;
        }

        size_t hashBytes(const void* pData, size_t size)
        {
            return std::hash<std::string_view>()({(const char*) pData, size});
        }

        const VkPipelineLibraryCreateInfoKHR* findLibraries(const VkGraphicsPipelineCreateInfo& createInfo)
        {
            return findInChain<VkPipelineLibraryCreateInfoKHR>(createInfo.pNext, VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR);
        }

        // The pointers for the other parts are ignored by Vulkan, so they don't have to be valid
        VkGraphicsPipelineLibraryFlagsEXT getDefinedParts(const VkGraphicsPipelineCreateInfo& createInfo)
        {
            const auto* pParts = findInChain<VkGraphicsPipelineLibraryCreateInfoEXT>(createInfo.pNext,
                                                                                     VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT);
            if (pParts)
                return pParts->flags;

            const auto* pLibraries = findLibraries(createInfo);
            return pLibraries && pLibraries->libraryCount ? 0 : ALL_PARTS;
        }

        bool isDynamic(const VkGraphicsPipelineCreateInfo& createInfo, VkDynamicState state)
        {
            const VkPipelineDynamicStateCreateInfo* pDynamicState = createInfo.pDynamicState;
            if (!pDynamicState)
                return false;

            const VkDynamicState* pEnd = pDynamicState->pDynamicStates + pDynamicState->dynamicStateCount;
            return std::find(pDynamicState->pDynamicStates, pEnd, state) != pEnd;
        }

        bool discardsAllPixels(const VkGraphicsPipelineCreateInfo& createInfo)
        {
            return createInfo.pRasterizationState && createInfo.pRasterizationState->rasterizerDiscardEnable
                   && !isDynamic(createInfo, VK_DYNAMIC_STATE_RASTERIZER_DISCARD_ENABLE);
        }

        // Without a depth attachment, pDepthStencilState doesn't have to be valid
        bool hasNoDepthAttachment(const VkGraphicsPipelineCreateInfo& createInfo)
        {
            if (createInfo.renderPass)
                return false;

            const auto* pRendering = findInChain<VkPipelineRenderingCreateInfo>(createInfo.pNext, VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO);
            return !pRendering
                   || (pRendering->depthAttachmentFormat == VK_FORMAT_UNDEFINED && pRendering->stencilAttachmentFormat == VK_FORMAT_UNDEFINED);
        }

        void readDepthState(const VkGraphicsPipelineCreateInfo& createInfo, bool isWholePipeline, RecordedPipeline& pipeline)
        {
            if (isWholePipeline && hasNoDepthAttachment(createInfo))
            {
                pipeline.depthTest   = false;
                pipeline.depthWrite  = false;
                pipeline.stencilTest = false;
                return;
            }

            if (!createInfo.pDepthStencilState)
                return;
            if (!isDynamic(createInfo, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE))
                pipeline.depthTest = createInfo.pDepthStencilState->depthTestEnable;
            if (!isDynamic(createInfo, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE))
                pipeline.depthWrite = createInfo.pDepthStencilState->depthWriteEnable;
            if (!isDynamic(createInfo, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE))
                pipeline.stencilTest = createInfo.pDepthStencilState->stencilTestEnable;
            if (!isDynamic(createInfo, VK_DYNAMIC_STATE_STENCIL_OP))
                pipeline.stencilOps = {createInfo.pDepthStencilState->front, createInfo.pDepthStencilState->back};
        }

        void readBlendState(const VkGraphicsPipelineCreateInfo& createInfo, RecordedPipeline& pipeline)
        {
            if (isDynamic(createInfo, VK_DYNAMIC_STATE_COLOR_BLEND_ENABLE_EXT) || isDynamic(createInfo, VK_DYNAMIC_STATE_COLOR_BLEND_EQUATION_EXT))
                return;

            const VkPipelineColorBlendStateCreateInfo* pBlendState = createInfo.pColorBlendState;
            if (pBlendState && pBlendState->attachmentCount && pBlendState->pAttachments)
                pipeline.blend = pBlendState->pAttachments[0];
        }

        void addMissingParts(RecordedPipeline& pipeline, const RecordedPipeline& library)
        {
            if (!pipeline.fragmentShader)
                pipeline.fragmentShader = library.fragmentShader;
            if (!pipeline.blend)
                pipeline.blend = library.blend;
            if (!pipeline.depthTest)
                pipeline.depthTest = library.depthTest;
            if (!pipeline.depthWrite)
                pipeline.depthWrite = library.depthWrite;
            if (!pipeline.stencilTest)
                pipeline.stencilTest = library.stencilTest;
            if (!pipeline.stencilOps)
                pipeline.stencilOps = library.stencilOps;
        }
    } // namespace

    void TrackedObjects::addImage(VkImage image, const VkImageCreateInfo& createInfo)
    {
        scoped_lock l(mutex);
        const VkExtent2D extent = {createInfo.extent.width, createInfo.extent.height};
        const bool       canBeCopied = (createInfo.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) && createInfo.samples == VK_SAMPLE_COUNT_1_BIT
                                 && createInfo.imageType == VK_IMAGE_TYPE_2D && !(createInfo.flags & VK_IMAGE_CREATE_PROTECTED_BIT);
        const bool       isMultisampled = createInfo.samples != VK_SAMPLE_COUNT_1_BIT;
        images[image] =
            std::make_shared<RecordedImage>(RecordedImage{nextImageId++, extent, createInfo.format, false, image, canBeCopied, isMultisampled});
    }

    void TrackedObjects::addSwapchainImage(VkImage image, VkExtent2D extent, VkFormat format)
    {
        scoped_lock l(mutex);
        images[image] = std::make_shared<RecordedImage>(RecordedImage{nextImageId++, extent, format, true, image, true, false});
    }

    void TrackedObjects::removeImage(VkImage image)
    {
        scoped_lock l(mutex);
        images.erase(image);
    }

    void TrackedObjects::addView(VkImageView view, const VkImageViewCreateInfo& createInfo)
    {
        scoped_lock l(mutex);
        auto it     = images.find(createInfo.image);
        views[view] = {it == images.end() ? nullptr : it->second,
                       createInfo.format,
                       createInfo.subresourceRange.baseMipLevel,
                       createInfo.subresourceRange.baseArrayLayer};
    }

    void TrackedObjects::removeView(VkImageView view)
    {
        scoped_lock l(mutex);
        views.erase(view);
    }

    void TrackedObjects::addFramebuffer(VkFramebuffer framebuffer, const VkFramebufferCreateInfo& createInfo)
    {
        // The images are only given when the render pass begins
        if (createInfo.flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT)
            return;

        scoped_lock              l(mutex);
        std::vector<TrackedView> attachments;
        for (uint32_t i = 0; i < createInfo.attachmentCount; i++)
            attachments.push_back(findView(createInfo.pAttachments[i]));
        framebuffers[framebuffer] = std::move(attachments);
    }

    void TrackedObjects::removeFramebuffer(VkFramebuffer framebuffer)
    {
        scoped_lock l(mutex);
        framebuffers.erase(framebuffer);
    }

    void TrackedObjects::addRenderPass(VkRenderPass renderPass, TrackedRenderPass trackedRenderPass)
    {
        scoped_lock l(mutex);
        renderPasses[renderPass] = std::move(trackedRenderPass);
    }

    VkRenderPass TrackedObjects::removeRenderPass(VkRenderPass renderPass)
    {
        scoped_lock l(mutex);
        const auto  removed = renderPasses.extract(renderPass);
        return removed ? removed.mapped().continuation : VK_NULL_HANDLE;
    }

    void TrackedObjects::addShader(VkShaderModule shader, const VkShaderModuleCreateInfo& createInfo)
    {
        const size_t hash = hashBytes(createInfo.pCode, createInfo.codeSize);
        scoped_lock  l(mutex);
        shaders[shader] = hash;
    }

    void TrackedObjects::removeShader(VkShaderModule shader)
    {
        scoped_lock l(mutex);
        shaders.erase(shader);
    }

    void TrackedObjects::addPipeline(VkPipeline pipeline, const VkGraphicsPipelineCreateInfo& createInfo)
    {
        scoped_lock      l(mutex);
        RecordedPipeline recordedPipeline = readPipeline(createInfo);
        recordedPipeline.id               = nextPipelineId++;
        pipelines[pipeline]               = std::make_shared<RecordedPipeline>(recordedPipeline);
    }

    void TrackedObjects::removePipeline(VkPipeline pipeline)
    {
        scoped_lock l(mutex);
        pipelines.erase(pipeline);
        pipelineVersion++;
    }

    std::shared_ptr<const RecordedImage> TrackedObjects::findImage(VkImage image)
    {
        scoped_lock l(mutex);
        auto        it = images.find(image);
        return it == images.end() ? nullptr : it->second;
    }

    std::shared_ptr<const RecordedPipeline> TrackedObjects::findPipeline(VkPipeline pipeline)
    {
        scoped_lock l(mutex);
        auto        it = pipelines.find(pipeline);
        return it == pipelines.end() ? nullptr : it->second;
    }

    VkRenderPass TrackedObjects::findContinuation(VkRenderPass renderPass)
    {
        scoped_lock l(mutex);
        auto        it = renderPasses.find(renderPass);
        return it == renderPasses.end() ? VK_NULL_HANDLE : it->second.continuation;
    }

    RecordedTarget TrackedObjects::getTarget(const VkRenderingAttachmentInfo& attachment)
    {
        scoped_lock       l(mutex);
        const TrackedView view = findView(attachment.imageView);
        const auto        resolveImage = attachment.resolveMode ? findView(attachment.resolveImageView).image : nullptr;
        return {view.image,      view.format,            attachment.loadOp,     resolveImage,        view.mipLevel,
                view.arrayLayer, attachment.imageLayout, attachment.clearValue, attachment.imageView};
    }

    std::vector<RecordedPass> TrackedObjects::getPasses(const VkRenderPassBeginInfo& beginInfo)
    {
        scoped_lock l(mutex);
        auto        renderPass = renderPasses.find(beginInfo.renderPass);
        if (renderPass == renderPasses.end())
            return {RecordedPass()};

        std::vector<TrackedView> attachments;
        const auto* pImageless = findInChain<VkRenderPassAttachmentBeginInfo>(beginInfo.pNext, VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO);
        for (uint32_t i = 0; pImageless && i < pImageless->attachmentCount; i++)
            attachments.push_back(findView(pImageless->pAttachments[i]));

        auto framebuffer = framebuffers.find(beginInfo.framebuffer);
        if (framebuffer != framebuffers.end())
            attachments = framebuffer->second;

        std::vector<RecordedPass> passes;
        for (uint32_t subpass = 0; subpass < renderPass->second.subpasses.size(); subpass++)
            passes.push_back(getPass(renderPass->second, subpass, attachments, beginInfo));
        return passes;
    }

    RecordedPass TrackedObjects::getPass(const TrackedRenderPass&        renderPass,
                                         uint32_t                        subpass,
                                         const std::vector<TrackedView>& attachments,
                                         const VkRenderPassBeginInfo&    beginInfo)
    {
        const auto getView   = [&](uint32_t attachment) { return attachment < attachments.size() ? attachments[attachment] : TrackedView(); };
        const auto getTarget = [&](uint32_t attachment, uint32_t resolveAttachment) {
            const TrackedView view   = getView(attachment);
            const auto        loadOp = subpass ? VK_ATTACHMENT_LOAD_OP_LOAD : renderPass.loadOps[attachment];
            const VkClearValue clearValue = attachment < beginInfo.clearValueCount ? beginInfo.pClearValues[attachment] : VkClearValue();
            return RecordedTarget{view.image,    view.format,    loadOp,                              getView(resolveAttachment).image,
                                  view.mipLevel, view.arrayLayer, renderPass.finalLayouts[attachment], clearValue,
                                  VK_NULL_HANDLE};
        };

        RecordedPass          pass;
        const TrackedSubpass& trackedSubpass = renderPass.subpasses[subpass];
        pass.isNextSubpass                   = subpass > 0;
        for (size_t i = 0; i < trackedSubpass.colorAttachments.size(); i++)
        {
            const uint32_t resolveAttachment = trackedSubpass.resolveAttachments.empty() ? VK_ATTACHMENT_UNUSED : trackedSubpass.resolveAttachments[i];
            if (trackedSubpass.colorAttachments[i] != VK_ATTACHMENT_UNUSED)
                pass.colorTargets.push_back(getTarget(trackedSubpass.colorAttachments[i], resolveAttachment));
        }
        if (trackedSubpass.depthAttachment != VK_ATTACHMENT_UNUSED)
            pass.depthTarget = getTarget(trackedSubpass.depthAttachment, VK_ATTACHMENT_UNUSED);
        return pass;
    }

    TrackedView TrackedObjects::findView(VkImageView view)
    {
        auto it = views.find(view);
        return it == views.end() ? TrackedView() : it->second;
    }

    RecordedPipeline TrackedObjects::readPipeline(const VkGraphicsPipelineCreateInfo& createInfo)
    {
        RecordedPipeline pipeline;

        const auto* pLibraries = findLibraries(createInfo);
        for (uint32_t i = 0; pLibraries && i < pLibraries->libraryCount; i++)
        {
            auto library = pipelines.find(pLibraries->pLibraries[i]);
            if (library != pipelines.end())
                addMissingParts(pipeline, *library->second);
        }

        const VkGraphicsPipelineLibraryFlagsEXT parts           = getDefinedParts(createInfo);
        const bool                              isWholePipeline = parts == ALL_PARTS;
        if (isWholePipeline && discardsAllPixels(createInfo))
            return pipeline;

        if (parts & VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT)
        {
            const auto* pEnd   = createInfo.pStages + createInfo.stageCount;
            const auto* pStage = std::find_if(createInfo.pStages, pEnd, [](const auto& stage) { return stage.stage == VK_SHADER_STAGE_FRAGMENT_BIT; });
            if (pStage != pEnd)
                pipeline.fragmentShader = hashShader(*pStage);
            readDepthState(createInfo, isWholePipeline, pipeline);
        }

        if ((parts & VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT) && hasColorAttachments(createInfo))
            readBlendState(createInfo, pipeline);

        return pipeline;
    }

    size_t TrackedObjects::hashShader(const VkPipelineShaderStageCreateInfo& stage)
    {
        auto shader = shaders.find(stage.module);
        if (shader != shaders.end())
            return shader->second;

        const auto* pCode = findInChain<VkShaderModuleCreateInfo>(stage.pNext, VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        if (pCode)
            return hashBytes(pCode->pCode, pCode->codeSize);

        const auto* pIdentifier = findInChain<VkPipelineShaderStageModuleIdentifierCreateInfoEXT>(
            stage.pNext, VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_MODULE_IDENTIFIER_CREATE_INFO_EXT);
        return pIdentifier ? hashBytes(pIdentifier->pIdentifier, pIdentifier->identifierSize) : 0;
    }

    // Without color attachments, pColorBlendState doesn't have to be valid
    bool TrackedObjects::hasColorAttachments(const VkGraphicsPipelineCreateInfo& createInfo)
    {
        if (!createInfo.renderPass)
        {
            const auto* pRendering = findInChain<VkPipelineRenderingCreateInfo>(createInfo.pNext, VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO);
            return pRendering && pRendering->colorAttachmentCount;
        }

        auto renderPass = renderPasses.find(createInfo.renderPass);
        if (renderPass == renderPasses.end() || createInfo.subpass >= renderPass->second.subpasses.size())
            return false;

        const std::vector<uint32_t>& colorAttachments = renderPass->second.subpasses[createInfo.subpass].colorAttachments;
        return std::any_of(colorAttachments.begin(), colorAttachments.end(), [](uint32_t i) { return i != VK_ATTACHMENT_UNUSED; });
    }
} // namespace vkBasalt
