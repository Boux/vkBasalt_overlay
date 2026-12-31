#include "painter.hpp"

#include "copy.frag.h"
#include "hud.frag.h"
#include "rectangle.vert.h"
#include "world.frag.h"

#include <map>
#include <utility>

namespace
{
    template<size_t size>
    vk::raii::ShaderModule makeShader(const Gpu& gpu, const uint32_t (&code)[size])
    {
        return {gpu.device, vk::ShaderModuleCreateInfo{.codeSize = sizeof(code), .pCode = code}};
    }

    vk::raii::DescriptorSetLayout makeTextureLayout(const Gpu& gpu)
    {
        const vk::DescriptorSetLayoutBinding binding = {
            .descriptorType = vk::DescriptorType::eCombinedImageSampler, .descriptorCount = 1, .stageFlags = vk::ShaderStageFlagBits::eFragment};
        return {gpu.device, vk::DescriptorSetLayoutCreateInfo{.bindingCount = 1, .pBindings = &binding}};
    }

    vk::raii::DescriptorPool makeDescriptorPool(const Gpu& gpu)
    {
        constexpr uint32_t           count = 8;
        const vk::DescriptorPoolSize size  = {vk::DescriptorType::eCombinedImageSampler, count};
        return {gpu.device,
                vk::DescriptorPoolCreateInfo{
                    .flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, .maxSets = count, .poolSizeCount = 1, .pPoolSizes = &size}};
    }

    constexpr vk::PushConstantRange DRAW_RANGE = {vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment, 0, sizeof(Draw)};

    vk::raii::PipelineLayout makeLayout(const Gpu& gpu, vk::DescriptorSetLayout textureLayout)
    {
        return {gpu.device,
                vk::PipelineLayoutCreateInfo{
                    .setLayoutCount = 1, .pSetLayouts = &textureLayout, .pushConstantRangeCount = 1, .pPushConstantRanges = &DRAW_RANGE}};
    }
} // namespace

Painter::Painter(const Gpu& gpu, const Options& options, vk::Format swapchainFormat)
    : gpu(gpu),
      isDepthReversed(options.depth == "reversed"),
      passes(gpu, options, swapchainFormat),
      sampler(gpu.device, vk::SamplerCreateInfo{}),
      textureLayout(makeTextureLayout(gpu)),
      descriptorPool(makeDescriptorPool(gpu)),
      layout(makeLayout(gpu, textureLayout)),
      vertexShader(makeShader(gpu, rectangle_vert)),
      worldShader(makeShader(gpu, world_frag)),
      copyShader(makeShader(gpu, copy_frag)),
      hudShader(makeShader(gpu, hud_frag)),
      worldTarget{COLOR_FORMAT, passes.getFirstSubpass(), DEPTH_FORMAT, true},
      imageTarget{COLOR_FORMAT, passes.getFirstSubpass()},
      screenTarget{swapchainFormat, passes.getFirstSubpass()},
      hudCoverTarget{options.isDirect ? swapchainFormat : COLOR_FORMAT, passes.getFirstSubpass(), options.hasHudDepth ? HUD_DEPTH_FORMAT : vk::Format::eUndefined},
      hudTarget{hudCoverTarget.format, passes.getHudSubpass(), hudCoverTarget.depthFormat},
      shadowTarget{SHADOW_FORMAT, passes.getFirstSubpass()},
      sky(makePipeline(worldShader, worldTarget, Blend::Off)),
      box(makePipeline(hudShader, worldTarget, Blend::Off)),
      copy(makePipeline(copyShader, hudCoverTarget, Blend::Off)),
      hud(makePipeline(hudShader, hudTarget, Blend::Alpha)),
      panel(makePipeline(hudShader, hudTarget, Blend::Off)),
      glow(makePipeline(hudShader, hudTarget, Blend::Add)),
      mask(makePipeline(hudShader, hudTarget, Blend::WriteMask)),
      masked(makePipeline(hudShader, hudTarget, Blend::ReadMask)),
      changeColors(makePipeline(copyShader, imageTarget, Blend::Off)),
      copyToScreen(makePipeline(copyShader, screenTarget, Blend::Off)),
      drawOnScreen(makePipeline(hudShader, screenTarget, Blend::Alpha)),
      light(makePipeline(hudShader, shadowTarget, Blend::Off)),
      shadow(makePipeline(hudShader, shadowTarget, Blend::Alpha))
{
}

vk::raii::DescriptorSet Painter::makeTexture(vk::ImageView view) const
{
    const vk::DescriptorSetLayout setLayout = textureLayout;
    auto sets = vk::raii::DescriptorSets(gpu.device, {.descriptorPool = descriptorPool, .descriptorSetCount = 1, .pSetLayouts = &setLayout});

    const vk::DescriptorImageInfo image = {sampler, view, vk::ImageLayout::eShaderReadOnlyOptimal};
    gpu.device.updateDescriptorSets(
        vk::WriteDescriptorSet{
            .dstSet = sets.front(), .descriptorCount = 1, .descriptorType = vk::DescriptorType::eCombinedImageSampler, .pImageInfo = &image},
        {});
    return std::move(sets.front());
}

void Painter::beginPass(Commands& commands, const PassTarget& color, vk::AttachmentLoadOp loadOp, vk::ImageView depth) const
{
    passes.begin(commands, color, loadOp, depth, getDepth(1));
    setViewport(commands, color.extent);
}

void Painter::startHudSubpass(Commands& commands, vk::Extent2D extent) const
{
    passes.startHudSubpass(commands);
    setViewport(commands, extent);
}

void Painter::setViewport(const Commands& commands, vk::Extent2D extent)
{
    commands->setViewport(0, vk::Viewport{0, 0, float(extent.width), float(extent.height), 0, 1});
    commands->setScissor(0, vk::Rect2D{{}, extent});
}

void Painter::draw(const Commands& commands, vk::Pipeline pipeline, const Draw& draw, vk::DescriptorSet texture) const
{
    commands->bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
    if (texture)
        commands->bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout, 0, texture, {});
    commands->pushConstants<Draw>(layout, DRAW_RANGE.stageFlags, 0, draw);

    const bool     isFullScreen = draw.rect == Draw().rect;
    const uint32_t vertices     = isFullScreen ? 3 : 4;
    commands->draw(draw.gridVertices ? draw.gridVertices : vertices, 1, 0, 0);
}

void Painter::clearDepth(const Commands& commands, vk::Extent2D extent) const
{
    const vk::ClearAttachment clear = {.aspectMask = vk::ImageAspectFlagBits::eDepth, .clearValue = vk::ClearDepthStencilValue{getDepth(1), 0}};
    commands->clearAttachments(clear, vk::ClearRect{{{}, extent}, 0, 1});
}

void Painter::clearColor(const Commands& commands, vk::Rect2D area) const
{
    const vk::ClearAttachment clear = {.aspectMask = vk::ImageAspectFlagBits::eColor, .clearValue = vk::ClearColorValue{0.7f, 0.2f, 0.5f, 1.0f}};
    commands->clearAttachments(clear, vk::ClearRect{area, 0, 1});
}

vk::raii::Pipeline Painter::makePipeline(vk::ShaderModule fragment, const PipelineTarget& target, Blend blend) const
{
    const vk::PipelineShaderStageCreateInfo stages[] = {
        {.stage = vk::ShaderStageFlagBits::eVertex, .module = vertexShader, .pName = "main"},
        {.stage = vk::ShaderStageFlagBits::eFragment, .module = fragment, .pName = "main"},
    };
    const vk::PipelineVertexInputStateCreateInfo   vertexInput   = {};
    const vk::PipelineInputAssemblyStateCreateInfo inputAssembly = {.topology = vk::PrimitiveTopology::eTriangleStrip};
    const vk::PipelineViewportStateCreateInfo      viewport      = {.viewportCount = 1, .scissorCount = 1};
    const vk::PipelineRasterizationStateCreateInfo rasterization = {.lineWidth = 1};
    const vk::PipelineMultisampleStateCreateInfo   multisample   = {.rasterizationSamples = vk::SampleCountFlagBits::e1};
    const vk::PipelineDepthStencilStateCreateInfo  depthStencil  = {
         .depthTestEnable  = target.usesDepth,
         .depthWriteEnable = target.usesDepth,
         .depthCompareOp   = isDepthReversed ? vk::CompareOp::eGreaterOrEqual : vk::CompareOp::eLessOrEqual};

    using enum vk::BlendFactor;
    static const std::map<Blend, std::pair<vk::BlendFactor, vk::BlendFactor>> FACTORS = {
        {Blend::Off, {eOne, eZero}},
        {Blend::Alpha, {eSrcAlpha, eOneMinusSrcAlpha}},
        {Blend::Add, {eSrcAlpha, eOne}},
        {Blend::WriteMask, {eOne, eZero}},
        {Blend::ReadMask, {eDstAlpha, eOneMinusDstAlpha}},
    };
    const auto [source, destination] = FACTORS.at(blend);

    const vk::PipelineColorBlendAttachmentState attachment = {
        .blendEnable         = blend != Blend::Off && blend != Blend::WriteMask,
        .srcColorBlendFactor = source,
        .dstColorBlendFactor = destination,
        .srcAlphaBlendFactor = eOne,
        .dstAlphaBlendFactor = eOneMinusSrcAlpha,
        .colorWriteMask      = blend == Blend::WriteMask ? vk::ColorComponentFlagBits::eA : vk::FlagTraits<vk::ColorComponentFlagBits>::allFlags};
    const vk::PipelineColorBlendStateCreateInfo colorBlend      = {.attachmentCount = 1, .pAttachments = &attachment};
    const vk::DynamicState                      dynamicStates[] = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};
    const vk::PipelineDynamicStateCreateInfo    dynamicState    = {.dynamicStateCount = 2, .pDynamicStates = dynamicStates};
    const vk::PipelineRenderingCreateInfo       rendering       = {.colorAttachmentCount    = 1,
                                                                   .pColorAttachmentFormats = &target.format,
                                                                   .depthAttachmentFormat   = target.depthFormat,
                                                                   .stencilAttachmentFormat = target.depthFormat == HUD_DEPTH_FORMAT ? HUD_DEPTH_FORMAT : vk::Format::eUndefined};
    const vk::RenderPass                        renderPass      = passes.getRenderPass(target.format, vk::AttachmentLoadOp::eDontCare, target.depthFormat);
    return {gpu.device,
            nullptr,
            vk::GraphicsPipelineCreateInfo{.pNext               = renderPass ? nullptr : &rendering,
                                           .stageCount          = 2,
                                           .pStages             = stages,
                                           .pVertexInputState   = &vertexInput,
                                           .pInputAssemblyState = &inputAssembly,
                                           .pViewportState      = &viewport,
                                           .pRasterizationState = &rasterization,
                                           .pMultisampleState   = &multisample,
                                           .pDepthStencilState  = &depthStencil,
                                           .pColorBlendState    = &colorBlend,
                                           .pDynamicState       = &dynamicState,
                                           .layout              = layout,
                                           .renderPass          = renderPass,
                                           .subpass             = target.subpass}};
}
