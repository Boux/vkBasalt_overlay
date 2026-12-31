#include "passes.hpp"

#include <array>
#include <vector>

namespace
{
    struct OldStructs
    {
        using Attachment = vk::AttachmentDescription;
        using Reference  = vk::AttachmentReference;
        using Subpass    = vk::SubpassDescription;
        using Dependency = vk::SubpassDependency;
        using CreateInfo = vk::RenderPassCreateInfo;
    };

    struct NewStructs
    {
        using Attachment = vk::AttachmentDescription2;
        using Reference  = vk::AttachmentReference2;
        using Subpass    = vk::SubpassDescription2;
        using Dependency = vk::SubpassDependency2;
        using CreateInfo = vk::RenderPassCreateInfo2;
    };

    vk::AttachmentStoreOp getStoreOp(vk::Format depthFormat)
    {
        return depthFormat == Passes::HUD_DEPTH_FORMAT ? vk::AttachmentStoreOp::eDontCare : vk::AttachmentStoreOp::eStore;
    }

    uint32_t getSubpassCount(const Options& options)
    {
        if (options.passes != "subpasses")
            return 1;
        return options.hud == "next-subpass" ? 3 : 2;
    }

    template<typename Structs>
    vk::raii::RenderPass
    makeRenderPass(const Gpu& gpu, vk::Format format, vk::ImageLayout layout, vk::AttachmentLoadOp loadOp, vk::Format depthFormat, uint32_t subpassCount)
    {
        const bool                                        hasDepth    = depthFormat != vk::Format::eUndefined;
        const std::array<typename Structs::Attachment, 2> attachments = {{
            {.format        = format,
             .loadOp        = loadOp,
             .storeOp       = vk::AttachmentStoreOp::eStore,
             .initialLayout = loadOp == vk::AttachmentLoadOp::eLoad ? layout : vk::ImageLayout::eUndefined,
             .finalLayout   = layout},
            {.format         = depthFormat,
             .loadOp         = vk::AttachmentLoadOp::eClear,
             .storeOp        = getStoreOp(depthFormat),
             .stencilLoadOp  = vk::AttachmentLoadOp::eDontCare,
             .stencilStoreOp = vk::AttachmentStoreOp::eDontCare,
             .finalLayout    = vk::ImageLayout::eDepthStencilAttachmentOptimal},
        }};

        const typename Structs::Reference color   = {.attachment = 0, .layout = vk::ImageLayout::eColorAttachmentOptimal};
        const typename Structs::Reference depth   = {.attachment = 1, .layout = vk::ImageLayout::eDepthStencilAttachmentOptimal};
        const typename Structs::Subpass   subpass = {
              .colorAttachmentCount = 1, .pColorAttachments = &color, .pDepthStencilAttachment = hasDepth ? &depth : nullptr};
        const std::vector<typename Structs::Subpass> subpasses(subpassCount, subpass);

        std::vector<typename Structs::Dependency> dependencies;
        for (uint32_t subpass = 1; subpass < subpassCount; subpass++)
            dependencies.push_back({.srcSubpass    = subpass - 1,
                                    .dstSubpass    = subpass,
                                    .srcStageMask  = vk::PipelineStageFlagBits::eAllGraphics,
                                    .dstStageMask  = vk::PipelineStageFlagBits::eAllGraphics,
                                    .srcAccessMask = vk::AccessFlagBits::eMemoryWrite,
                                    .dstAccessMask = vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite});
        return {gpu.device,
                typename Structs::CreateInfo{.attachmentCount = hasDepth ? 2u : 1u,
                                             .pAttachments    = attachments.data(),
                                             .subpassCount    = subpassCount,
                                             .pSubpasses      = subpasses.data(),
                                             .dependencyCount = subpassCount - 1,
                                             .pDependencies   = dependencies.data()}};
    }
} // namespace

Passes::Passes(const Gpu& gpu, const Options& options, vk::Format swapchainFormat)
    : gpu(gpu),
      usesObjects(options.passes != "dynamic"),
      isImageless(options.passes == "imageless"),
      hasJobs(options.hasJobs),
      subpassCount(getSubpassCount(options)),
      swapchainFormat(swapchainFormat)
{
}

vk::ImageLayout Passes::getLayout(vk::Format format) const
{
    if (!usesObjects)
        return vk::ImageLayout::eColorAttachmentOptimal;
    return format == swapchainFormat ? vk::ImageLayout::ePresentSrcKHR : vk::ImageLayout::eShaderReadOnlyOptimal;
}

// DXVK also allows copies of its images
vk::ImageUsageFlags Passes::getUsage(vk::Format format) const
{
    using enum vk::ImageUsageFlagBits;
    if (format == swapchainFormat)
        return eColorAttachment;
    if (format == DEPTH_FORMAT || format == HUD_DEPTH_FORMAT)
        return eDepthStencilAttachment | eSampled;
    return usesObjects ? eColorAttachment | eSampled : eColorAttachment | eSampled | eTransferSrc;
}

vk::RenderPass Passes::getRenderPass(vk::Format format, vk::AttachmentLoadOp loadOp, vk::Format depthFormat) const
{
    if (!usesObjects)
        return nullptr;

    const RenderPassKey key   = {format, loadOp, depthFormat};
    const auto          found = renderPasses.find(key);
    if (found != renderPasses.end())
        return found->second;

    const auto make = isImageless ? makeRenderPass<NewStructs> : makeRenderPass<OldStructs>;
    return renderPasses.emplace(key, make(gpu, format, getLayout(format), loadOp, depthFormat, subpassCount)).first->second;
}

vk::Framebuffer Passes::getFramebuffer(const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth) const
{
    const FramebufferKey key   = {color.view, depth};
    const auto           found = framebuffers.find(key);
    if (found != framebuffers.end())
        return found->second;
    return framebuffers.emplace(key, makeFramebuffer(color, renderPass, depth)).first->second;
}

vk::raii::Framebuffer Passes::makeFramebuffer(const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth) const
{
    const std::array          views      = {color.view, depth};
    vk::FramebufferCreateInfo createInfo = {.renderPass      = renderPass,
                                            .attachmentCount = depth ? 2u : 1u,
                                            .pAttachments    = views.data(),
                                            .width           = color.extent.width,
                                            .height          = color.extent.height,
                                            .layers          = 1};
    if (!isImageless)
        return {gpu.device, createInfo};

    const auto getInfo = [&](const vk::Format& format) {
        return vk::FramebufferAttachmentImageInfo{.usage           = getUsage(format),
                                                  .width           = color.extent.width,
                                                  .height          = color.extent.height,
                                                  .layerCount      = 1,
                                                  .viewFormatCount = 1,
                                                  .pViewFormats    = &format};
    };
    const std::array                           infos       = {getInfo(color.format), getInfo(DEPTH_FORMAT)};
    const vk::FramebufferAttachmentsCreateInfo attachments = {.attachmentImageInfoCount = createInfo.attachmentCount,
                                                              .pAttachmentImageInfos    = infos.data()};
    createInfo.setPNext(&attachments).setFlags(vk::FramebufferCreateFlagBits::eImageless);
    return {gpu.device, createInfo};
}

void Passes::begin(Commands& commands, const PassTarget& color, vk::AttachmentLoadOp loadOp, vk::ImageView depth, float clearDepth) const
{
    isHud                        = color.isHud;
    const vk::Format depthFormat = isHud ? HUD_DEPTH_FORMAT : DEPTH_FORMAT;
    if (usesObjects)
        return beginObject(commands, color, getRenderPass(color.format, loadOp, depth ? depthFormat : vk::Format::eUndefined), depth, clearDepth);

    const vk::RenderingAttachmentInfo colorAttachment = {
        .imageView = color.view, .imageLayout = getLayout(color.format), .loadOp = loadOp, .storeOp = vk::AttachmentStoreOp::eStore};
    const vk::RenderingAttachmentInfo depthAttachment = {.imageView   = depth,
                                                         .imageLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
                                                         .loadOp      = vk::AttachmentLoadOp::eClear,
                                                         .storeOp     = getStoreOp(depthFormat),
                                                         .clearValue  = vk::ClearDepthStencilValue{clearDepth, 0}};
    commands->beginRendering({.renderArea           = {{}, color.extent},
                              .layerCount           = 1,
                              .colorAttachmentCount = 1,
                              .pColorAttachments    = &colorAttachment,
                              .pDepthAttachment     = depth ? &depthAttachment : nullptr,
                              .pStencilAttachment   = depth && isHud ? &depthAttachment : nullptr});
}

void Passes::beginObject(Commands& commands, const PassTarget& color, vk::RenderPass renderPass, vk::ImageView depth, float clearDepth) const
{
    const std::array<vk::ClearValue, 2>     clearValues = {vk::ClearColorValue{}, vk::ClearDepthStencilValue{clearDepth, 0}};
    const std::array                        views       = {color.view, depth};
    const vk::RenderPassAttachmentBeginInfo attachments = {.attachmentCount = depth ? 2u : 1u, .pAttachments = views.data()};
    const vk::RenderPassBeginInfo           info        = {.pNext           = isImageless ? &attachments : nullptr,
                                                           .renderPass      = renderPass,
                                                           .framebuffer     = getFramebuffer(color, renderPass, depth),
                                                           .renderArea      = {{}, color.extent},
                                                           .clearValueCount = clearValues.size(),
                                                           .pClearValues    = clearValues.data()};
    if (isImageless)
        return commands->beginRenderPass2(info, {.contents = vk::SubpassContents::eInline});

    job = vk::CommandBufferInheritanceInfo{.renderPass = renderPass, .subpass = 0, .framebuffer = info.framebuffer};
    commands->beginRenderPass(info, getContents(0));
    goToSubpass(commands, getFirstSubpass());
    if (getContents(job.subpass) != vk::SubpassContents::eInline)
        commands.beginJob(job);
}

vk::SubpassContents Passes::getContents(uint32_t subpass) const
{
    const bool isDrawing = subpass == getFirstSubpass() || subpass == getHudSubpass();
    return hasJobs && isHud && isDrawing ? vk::SubpassContents::eSecondaryCommandBuffers : vk::SubpassContents::eInline;
}

void Passes::goToSubpass(Commands& commands, uint32_t newSubpass) const
{
    while (job.subpass < newSubpass)
        commands->nextSubpass(getContents(++job.subpass));
}

void Passes::startHudSubpass(Commands& commands) const
{
    if (hasJobs)
        commands.endJob();
    goToSubpass(commands, getHudSubpass());
    if (hasJobs)
        commands.beginJob(job);
}

void Passes::end(Commands& commands) const
{
    if (hasJobs && isHud)
        commands.endJob();
    if (!usesObjects)
        return commands->endRendering();
    if (isImageless)
        return commands->endRenderPass2({});
    goToSubpass(commands, subpassCount - 1);
    commands->endRenderPass();
}
