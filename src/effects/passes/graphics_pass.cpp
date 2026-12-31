#include "effects/passes/graphics_pass.hpp"

#include <algorithm>
#include <iterator>
#include <string>

#include "effects/passes/reshade_conversions.hpp"
#include "effects/passes/stages.hpp"
#include "framebuffer.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr uint32_t MAX_ATTACHMENTS = 9;  // 8 render targets and the stencil image

        constexpr VkAccessFlags attachmentWrites = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        constexpr VkAccessFlags attachmentAccess =
            attachmentWrites | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;

        VkAttachmentDescription getTargetDescription(VkFormat format, bool isCleared)
        {
            return {.format         = format,
                    .samples        = VK_SAMPLE_COUNT_1_BIT,
                    .loadOp         = isCleared ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
                    .storeOp        = VK_ATTACHMENT_STORE_OP_STORE,
                    .stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                    .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                    .initialLayout  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    .finalLayout    = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        }

        VkAttachmentDescription getStencilDescription(VkFormat format, bool isCleared)
        {
            return {.format         = format,
                    .samples        = VK_SAMPLE_COUNT_1_BIT,
                    .loadOp         = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                    .storeOp        = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                    .stencilLoadOp  = isCleared ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
                    .stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE,
                    .initialLayout  = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                    .finalLayout    = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        }

        VkPipelineColorBlendAttachmentState getBlendState(const reshadefx::effect::pass& pass, uint32_t target)
        {
            return {.blendEnable         = pass.blend_enable[target],
                    .srcColorBlendFactor = convertReshadeBlendFactor(pass.source_color_blend_factor[target]),
                    .dstColorBlendFactor = convertReshadeBlendFactor(pass.dest_color_blend_factor[target]),
                    .colorBlendOp        = convertReshadeBlendOp(pass.color_blend_op[target]),
                    .srcAlphaBlendFactor = convertReshadeBlendFactor(pass.source_alpha_blend_factor[target]),
                    .dstAlphaBlendFactor = convertReshadeBlendFactor(pass.dest_alpha_blend_factor[target]),
                    .alphaBlendOp        = convertReshadeBlendOp(pass.alpha_blend_op[target]),
                    .colorWriteMask      = pass.render_target_write_mask[target]};
        }

        VkStencilOpState getStencilState(const reshadefx::effect::pass& pass)
        {
            return {.failOp      = convertReshadeStencilOp(pass.stencil_fail_op),
                    .passOp      = convertReshadeStencilOp(pass.stencil_pass_op),
                    .depthFailOp = convertReshadeStencilOp(pass.stencil_depth_fail_op),
                    .compareOp   = convertReshadeCompareOp(pass.stencil_comparison_func),
                    .compareMask = pass.stencil_read_mask,
                    .writeMask   = pass.stencil_write_mask,
                    .reference   = pass.stencil_reference_value};
        }

        VkPipelineShaderStageCreateInfo
        getStage(VkShaderStageFlagBits stage, VkShaderModule shader, const std::string& entryPoint, const VkSpecializationInfo& constants)
        {
            return {.sType               = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                    .stage               = stage,
                    .module              = shader,
                    .pName               = entryPoint.c_str(),
                    .pSpecializationInfo = &constants};
        }
    } // namespace

    // Delegates to the default constructor so that the destructor still cleans up if this one throws
    GraphicsPass::GraphicsPass(LogicalDevice* pLogicalDevice, const GraphicsPassInfo& info) : GraphicsPass()
    {
        this->pLogicalDevice = pLogicalDevice;
        extent               = info.extent;
        vertices             = info.pass.num_vertices;

        createRenderPass(info);
        createPipeline(info);

        std::vector<std::vector<VkImageView>> views;
        std::transform(info.targets.begin(), info.targets.end(), std::back_inserter(views), [](const RenderTarget& target) { return target.views; });
        if (info.stencil)
            views.push_back(info.stencil->views);
        framebuffers = createFramebuffers(pLogicalDevice, renderPass, extent, views);
    }

    GraphicsPass::~GraphicsPass()
    {
        if (!pLogicalDevice)
            return;
        pLogicalDevice->vkd.DestroyPipeline(pLogicalDevice->device, pipeline, nullptr);
        for (VkFramebuffer framebuffer : framebuffers)
            pLogicalDevice->vkd.DestroyFramebuffer(pLogicalDevice->device, framebuffer, nullptr);
        pLogicalDevice->vkd.DestroyRenderPass(pLogicalDevice->device, renderPass, nullptr);
    }

    void GraphicsPass::record(VkCommandBuffer commandBuffer, uint32_t imageIndex) const
    {
        const VkClearValue clearValues[MAX_ATTACHMENTS] = {};

        VkRenderPassBeginInfo beginInfo = {};
        beginInfo.sType                 = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        beginInfo.renderPass            = renderPass;
        beginInfo.framebuffer           = framebuffers[imageIndex];
        beginInfo.renderArea            = {{0, 0}, extent};
        beginInfo.clearValueCount       = MAX_ATTACHMENTS;
        beginInfo.pClearValues          = clearValues;

        pLogicalDevice->vkd.CmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
        pLogicalDevice->vkd.CmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        pLogicalDevice->vkd.CmdDraw(commandBuffer, vertices, 1, 0, 0);
        pLogicalDevice->vkd.CmdEndRenderPass(commandBuffer);
    }

    void GraphicsPass::createRenderPass(const GraphicsPassInfo& info)
    {
        std::vector<VkAttachmentDescription> attachments;
        std::vector<VkAttachmentReference>   targetReferences;
        for (const RenderTarget& target : info.targets)
        {
            targetReferences.push_back({static_cast<uint32_t>(attachments.size()), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
            attachments.push_back(getTargetDescription(target.format, info.pass.clear_render_targets));
        }

        const VkAttachmentReference stencilReference = {static_cast<uint32_t>(attachments.size()), VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        if (info.stencil)
            attachments.push_back(getStencilDescription(info.stencil->format, info.clearsStencil));

        VkSubpassDescription subpass    = {};
        subpass.pipelineBindPoint       = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount    = targetReferences.size();
        subpass.pColorAttachments       = targetReferences.data();
        subpass.pDepthStencilAttachment = info.stencil ? &stencilReference : nullptr;

        // Before this pass: wait for passes that sampled our render targets or drew to them
        VkSubpassDependency dependencies[2] = {};
        dependencies[0].srcSubpass          = VK_SUBPASS_EXTERNAL;
        dependencies[0].dstSubpass          = 0;
        dependencies[0].srcStageMask        = samplingStages | attachmentStages;
        dependencies[0].dstStageMask        = attachmentStages;
        dependencies[0].srcAccessMask       = attachmentWrites;
        dependencies[0].dstAccessMask       = attachmentAccess;

        // After this pass: later passes can sample our render targets or draw to them again
        dependencies[1].srcSubpass    = 0;
        dependencies[1].dstSubpass    = VK_SUBPASS_EXTERNAL;
        dependencies[1].srcStageMask  = attachmentStages;
        dependencies[1].dstStageMask  = samplingStages | attachmentStages;
        dependencies[1].srcAccessMask = attachmentWrites;
        dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | attachmentAccess;

        VkRenderPassCreateInfo createInfo = {};
        createInfo.sType                  = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        createInfo.attachmentCount        = attachments.size();
        createInfo.pAttachments           = attachments.data();
        createInfo.subpassCount           = 1;
        createInfo.pSubpasses             = &subpass;
        createInfo.dependencyCount        = std::size(dependencies);
        createInfo.pDependencies          = dependencies;

        VkRenderPass   newRenderPass;
        const VkResult result = pLogicalDevice->vkd.CreateRenderPass(pLogicalDevice->device, &createInfo, nullptr, &newRenderPass);
        throwIfFailed(result, "create a render pass");
        renderPass = newRenderPass;
    }

    void GraphicsPass::createPipeline(const GraphicsPassInfo& info)
    {
        const VkPipelineShaderStageCreateInfo stages[] = {
            getStage(VK_SHADER_STAGE_VERTEX_BIT, info.vertexShader, info.pass.vs_entry_point, info.constants),
            getStage(VK_SHADER_STAGE_FRAGMENT_BIT, info.pixelShader, info.pass.ps_entry_point, info.constants),
        };

        VkPipelineVertexInputStateCreateInfo vertexInput = {};
        vertexInput.sType                                = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

        VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
        inputAssembly.sType                                  = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology                               = convertReshadeTopology(info.pass.topology);

        const VkViewport viewport = {0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
        const VkRect2D   scissor  = {{0, 0}, extent};

        VkPipelineViewportStateCreateInfo viewportState = {};
        viewportState.sType                             = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount                     = 1;
        viewportState.pViewports                        = &viewport;
        viewportState.scissorCount                      = 1;
        viewportState.pScissors                         = &scissor;

        VkPipelineRasterizationStateCreateInfo rasterization = {};
        rasterization.sType                                  = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterization.polygonMode                            = VK_POLYGON_MODE_FILL;
        rasterization.cullMode                               = VK_CULL_MODE_NONE;
        rasterization.lineWidth                              = 1.0f;

        VkPipelineMultisampleStateCreateInfo multisample = {};
        multisample.sType                                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisample.rasterizationSamples                 = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineDepthStencilStateCreateInfo depthStencil = {};
        depthStencil.sType                                 = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthCompareOp                        = VK_COMPARE_OP_ALWAYS;
        depthStencil.stencilTestEnable                     = info.pass.stencil_enable;
        depthStencil.front                                 = getStencilState(info.pass);
        depthStencil.back                                  = depthStencil.front;
        depthStencil.maxDepthBounds                        = 1.0f;

        std::vector<VkPipelineColorBlendAttachmentState> blendStates;
        for (uint32_t i = 0; i < info.targets.size(); i++)
            blendStates.push_back(getBlendState(info.pass, i));

        VkPipelineColorBlendStateCreateInfo colorBlend = {};
        colorBlend.sType                               = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlend.logicOp                             = VK_LOGIC_OP_NO_OP;
        colorBlend.attachmentCount                     = blendStates.size();
        colorBlend.pAttachments                        = blendStates.data();

        VkGraphicsPipelineCreateInfo createInfo = {};
        createInfo.sType                        = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        createInfo.stageCount                   = info.pixelShader ? 2 : 1;
        createInfo.pStages                      = stages;
        createInfo.pVertexInputState            = &vertexInput;
        createInfo.pInputAssemblyState          = &inputAssembly;
        createInfo.pViewportState               = &viewportState;
        createInfo.pRasterizationState          = &rasterization;
        createInfo.pMultisampleState            = &multisample;
        createInfo.pDepthStencilState           = &depthStencil;
        createInfo.pColorBlendState             = &colorBlend;
        createInfo.layout                       = info.pipelineLayout;
        createInfo.renderPass                   = renderPass;
        createInfo.basePipelineIndex            = -1;

        VkPipeline     newPipeline;
        const VkResult result =
            pLogicalDevice->vkd.CreateGraphicsPipelines(pLogicalDevice->device, VK_NULL_HANDLE, 1, &createInfo, nullptr, &newPipeline);
        throwIfFailed(result, "create the pipeline for " + info.pass.ps_entry_point);
        pipeline = newPipeline;
    }
} // namespace vkBasalt
