#include "frame_recorder/hooks.hpp"

#include <string_view>
#include <unordered_map>

#include "frame_recorder/frame_recorder.hpp"
#include "logical_device.hpp"
#include "thread_exit.hpp"

namespace vkBasalt
{
    namespace
    {
        VKAPI_ATTR VkResult VKAPI_CALL createImageView(VkDevice                     device,
                                                       const VkImageViewCreateInfo* pCreateInfo,
                                                       const VkAllocationCallbacks* pAllocator,
                                                       VkImageView*                 pView)
        {
            VkResult result = findDevice(device)->vkd.CreateImageView(device, pCreateInfo, pAllocator, pView);
            if (result == VK_SUCCESS)
                frameRecorder.objects.addView(*pView, *pCreateInfo);
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL destroyImageView(VkDevice device, VkImageView view, const VkAllocationCallbacks* pAllocator)
        {
            frameRecorder.objects.removeView(view);
            findDevice(device)->vkd.DestroyImageView(device, view, pAllocator);
        }

        VKAPI_ATTR VkResult VKAPI_CALL createFramebuffer(VkDevice                       device,
                                                         const VkFramebufferCreateInfo* pCreateInfo,
                                                         const VkAllocationCallbacks*   pAllocator,
                                                         VkFramebuffer*                 pFramebuffer)
        {
            VkResult result = findDevice(device)->vkd.CreateFramebuffer(device, pCreateInfo, pAllocator, pFramebuffer);
            if (result == VK_SUCCESS)
                frameRecorder.objects.addFramebuffer(*pFramebuffer, *pCreateInfo);
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL destroyFramebuffer(VkDevice device, VkFramebuffer framebuffer, const VkAllocationCallbacks* pAllocator)
        {
            frameRecorder.objects.removeFramebuffer(framebuffer);
            findDevice(device)->vkd.DestroyFramebuffer(device, framebuffer, pAllocator);
        }

        template<typename CreateInfo>
        TrackedRenderPass readRenderPass(const CreateInfo& createInfo)
        {
            TrackedRenderPass renderPass;
            for (uint32_t i = 0; i < createInfo.attachmentCount; i++)
                renderPass.loadOps.push_back(createInfo.pAttachments[i].loadOp);

            for (uint32_t i = 0; i < createInfo.subpassCount; i++)
            {
                const auto&    subpass = createInfo.pSubpasses[i];
                TrackedSubpass trackedSubpass;
                for (uint32_t j = 0; j < subpass.colorAttachmentCount; j++)
                    trackedSubpass.colorAttachments.push_back(subpass.pColorAttachments[j].attachment);
                for (uint32_t j = 0; subpass.pResolveAttachments && j < subpass.colorAttachmentCount; j++)
                    trackedSubpass.resolveAttachments.push_back(subpass.pResolveAttachments[j].attachment);
                if (subpass.pDepthStencilAttachment)
                    trackedSubpass.depthAttachment = subpass.pDepthStencilAttachment->attachment;
                renderPass.subpasses.push_back(std::move(trackedSubpass));
            }
            return renderPass;
        }

        template<auto Next, typename CreateInfo>
        VKAPI_ATTR VkResult VKAPI_CALL createRenderPass(VkDevice                     device,
                                                        const CreateInfo*            pCreateInfo,
                                                        const VkAllocationCallbacks* pAllocator,
                                                        VkRenderPass*                pRenderPass)
        {
            VkResult result = (findDevice(device)->vkd.*Next)(device, pCreateInfo, pAllocator, pRenderPass);
            if (result == VK_SUCCESS)
                frameRecorder.objects.addRenderPass(*pRenderPass, readRenderPass(*pCreateInfo));
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL destroyRenderPass(VkDevice device, VkRenderPass renderPass, const VkAllocationCallbacks* pAllocator)
        {
            frameRecorder.objects.removeRenderPass(renderPass);
            findDevice(device)->vkd.DestroyRenderPass(device, renderPass, pAllocator);
        }

        VKAPI_ATTR VkResult VKAPI_CALL createShaderModule(VkDevice                        device,
                                                          const VkShaderModuleCreateInfo* pCreateInfo,
                                                          const VkAllocationCallbacks*    pAllocator,
                                                          VkShaderModule*                 pShaderModule)
        {
            VkResult result = findDevice(device)->vkd.CreateShaderModule(device, pCreateInfo, pAllocator, pShaderModule);
            if (result == VK_SUCCESS)
                frameRecorder.objects.addShader(*pShaderModule, *pCreateInfo);
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL destroyShaderModule(VkDevice device, VkShaderModule shaderModule, const VkAllocationCallbacks* pAllocator)
        {
            frameRecorder.objects.removeShader(shaderModule);
            findDevice(device)->vkd.DestroyShaderModule(device, shaderModule, pAllocator);
        }

        VKAPI_ATTR VkResult VKAPI_CALL createGraphicsPipelines(VkDevice                            device,
                                                               VkPipelineCache                     cache,
                                                               uint32_t                            count,
                                                               const VkGraphicsPipelineCreateInfo* pCreateInfos,
                                                               const VkAllocationCallbacks*        pAllocator,
                                                               VkPipeline*                         pPipelines)
        {
            VkResult result = findDevice(device)->vkd.CreateGraphicsPipelines(device, cache, count, pCreateInfos, pAllocator, pPipelines);

            // Some can succeed when others fail
            for (uint32_t i = 0; i < count; i++)
            {
                if (pPipelines[i])
                    frameRecorder.objects.addPipeline(pPipelines[i], pCreateInfos[i]);
            }
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL destroyPipeline(VkDevice device, VkPipeline pipeline, const VkAllocationCallbacks* pAllocator)
        {
            frameRecorder.objects.removePipeline(pipeline);
            findDevice(device)->vkd.DestroyPipeline(device, pipeline, pAllocator);
        }

        VKAPI_ATTR VkResult VKAPI_CALL beginCommandBuffer(VkCommandBuffer commandBuffer, const VkCommandBufferBeginInfo* pBeginInfo)
        {
            if (frameRecorder.isRecording())
                frameRecorder.beginCommandBuffer(commandBuffer);
            return findDevice(commandBuffer)->vkd.BeginCommandBuffer(commandBuffer, pBeginInfo);
        }

        // Next is the function of the next layer, Record tells the frame recorder about the call
        template<auto Next, auto Record, typename... Args>
        VKAPI_ATTR void VKAPI_CALL recordCommand(VkCommandBuffer commandBuffer, Args... args)
        {
            if (frameRecorder.isRecording())
                Record(commandBuffer, args...);
            (findDevice(commandBuffer)->vkd.*Next)(commandBuffer, args...);
        }

        template<auto Next, auto Record, typename... Args>
        PFN_vkVoidFunction getCommandHook(void(VKAPI_PTR* DeviceDispatch::*)(VkCommandBuffer, Args...))
        {
            // TODO use getHook when findDevice no longer locks: blocking the signal is too slow for every draw
            return (PFN_vkVoidFunction) &recordCommand<Next, Record, Args...>;
        }

        constexpr auto beginRendering = [](VkCommandBuffer commandBuffer, const VkRenderingInfo* pInfo) {
            RecordedPass pass;
            pass.isContinuation = pInfo->flags & VK_RENDERING_RESUMING_BIT;
            for (uint32_t i = 0; i < pInfo->colorAttachmentCount; i++)
            {
                if (pInfo->pColorAttachments[i].imageView)
                    pass.colorTargets.push_back(frameRecorder.objects.getTarget(pInfo->pColorAttachments[i]));
            }
            if (pInfo->pDepthAttachment && pInfo->pDepthAttachment->imageView)
                pass.depthTarget = frameRecorder.objects.getTarget(*pInfo->pDepthAttachment);
            frameRecorder.beginPass(commandBuffer, std::move(pass));
        };

        constexpr auto beginRenderPass = [](VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo* pBeginInfo, auto) {
            frameRecorder.beginRenderPass(commandBuffer, *pBeginInfo);
        };

        constexpr auto nextSubpass = [](VkCommandBuffer commandBuffer, auto...) { frameRecorder.nextSubpass(commandBuffer); };

        constexpr auto endPass = [](VkCommandBuffer commandBuffer, auto...) { frameRecorder.endPass(commandBuffer); };

        constexpr auto executeCommands = [](VkCommandBuffer commandBuffer, uint32_t count, const VkCommandBuffer* pSecondaries) {
            frameRecorder.executeCommands(commandBuffer, count, pSecondaries);
        };

        constexpr auto bindPipeline = [](VkCommandBuffer commandBuffer, VkPipelineBindPoint bindPoint, VkPipeline pipeline) {
            if (bindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS)
                frameRecorder.bindPipeline(commandBuffer, pipeline);
        };

        constexpr auto setDepthTest = [](VkCommandBuffer commandBuffer, VkBool32 enabled) { frameRecorder.setDepthTest(commandBuffer, enabled); };

        constexpr auto setDepthWrite = [](VkCommandBuffer commandBuffer, VkBool32 enabled) { frameRecorder.setDepthWrite(commandBuffer, enabled); };

        constexpr auto draw = [](VkCommandBuffer commandBuffer, uint32_t vertices, uint32_t instances, auto...) {
            frameRecorder.draw(commandBuffer, vertices * instances);
        };

        constexpr auto drawIndirect = [](VkCommandBuffer commandBuffer, auto...) { frameRecorder.draw(commandBuffer, 0); };

        // The vertex count is at a different place in the two structs
        uint32_t getVertexCount(const VkMultiDrawInfoEXT& info) { return info.vertexCount; }
        uint32_t getVertexCount(const VkMultiDrawIndexedInfoEXT& info) { return info.indexCount; }

        template<typename DrawInfo>
        void drawMulti(VkCommandBuffer commandBuffer, uint32_t count, const DrawInfo* pInfos, uint32_t instances, uint32_t stride)
        {
            for (uint32_t i = 0; i < count; i++)
                frameRecorder.draw(commandBuffer, getVertexCount(*(const DrawInfo*) ((const char*) pInfos + i * stride)) * instances);
        }

        constexpr auto drawMultiVertices = [](VkCommandBuffer           commandBuffer,
                                              uint32_t                  count,
                                              const VkMultiDrawInfoEXT* pInfos,
                                              uint32_t                  instances,
                                              uint32_t,
                                              uint32_t stride) { drawMulti(commandBuffer, count, pInfos, instances, stride); };

        constexpr auto drawMultiIndexed = [](VkCommandBuffer                  commandBuffer,
                                             uint32_t                         count,
                                             const VkMultiDrawIndexedInfoEXT* pInfos,
                                             uint32_t                         instances,
                                             uint32_t,
                                             uint32_t stride,
                                             const int32_t*) { drawMulti(commandBuffer, count, pInfos, instances, stride); };

        constexpr auto dispatch = [](VkCommandBuffer commandBuffer, auto...) { frameRecorder.dispatch(commandBuffer); };

        constexpr char COPY[]    = "copy";
        constexpr char BLIT[]    = "blit";
        constexpr char RESOLVE[] = "resolve";

        template<const char* name>
        constexpr auto transfer = [](VkCommandBuffer commandBuffer, VkImage source, VkImageLayout, VkImage destination, auto...) {
            frameRecorder.transfer(commandBuffer, name, source, destination);
        };

        template<const char* name>
        constexpr auto transfer2 = [](VkCommandBuffer commandBuffer, const auto* pInfo) {
            frameRecorder.transfer(commandBuffer, name, pInfo->srcImage, pInfo->dstImage);
        };

        constexpr auto clearImage = [](VkCommandBuffer commandBuffer, VkImage image, auto...) {
            frameRecorder.transfer(commandBuffer, "clear", VK_NULL_HANDLE, image);
        };

        std::unordered_map<std::string_view, PFN_vkVoidFunction> getHooks()
        {
#define OBJECT_HOOK(func, hook) {"vk" #func, getHook<&hook>()}
#define COMMAND_HOOK(func, record) {"vk" #func, getCommandHook<&DeviceDispatch::func, record>(&DeviceDispatch::func)}
            return {
                OBJECT_HOOK(CreateImageView, createImageView),
                OBJECT_HOOK(DestroyImageView, destroyImageView),
                OBJECT_HOOK(CreateFramebuffer, createFramebuffer),
                OBJECT_HOOK(DestroyFramebuffer, destroyFramebuffer),
                {"vkCreateRenderPass", getHook<&createRenderPass<&DeviceDispatch::CreateRenderPass, VkRenderPassCreateInfo>>()},
                {"vkCreateRenderPass2", getHook<&createRenderPass<&DeviceDispatch::CreateRenderPass2, VkRenderPassCreateInfo2>>()},
                {"vkCreateRenderPass2KHR", getHook<&createRenderPass<&DeviceDispatch::CreateRenderPass2KHR, VkRenderPassCreateInfo2>>()},
                OBJECT_HOOK(DestroyRenderPass, destroyRenderPass),
                OBJECT_HOOK(CreateShaderModule, createShaderModule),
                OBJECT_HOOK(DestroyShaderModule, destroyShaderModule),
                OBJECT_HOOK(CreateGraphicsPipelines, createGraphicsPipelines),
                OBJECT_HOOK(DestroyPipeline, destroyPipeline),
                OBJECT_HOOK(BeginCommandBuffer, beginCommandBuffer),

                COMMAND_HOOK(CmdExecuteCommands, executeCommands),
                COMMAND_HOOK(CmdBeginRendering, beginRendering),
                COMMAND_HOOK(CmdBeginRenderingKHR, beginRendering),
                COMMAND_HOOK(CmdEndRendering, endPass),
                COMMAND_HOOK(CmdEndRenderingKHR, endPass),
#ifdef VK_KHR_maintenance10
                COMMAND_HOOK(CmdEndRendering2KHR, endPass),
#endif
                COMMAND_HOOK(CmdBeginRenderPass, beginRenderPass),
                COMMAND_HOOK(CmdBeginRenderPass2, beginRenderPass),
                COMMAND_HOOK(CmdBeginRenderPass2KHR, beginRenderPass),
                COMMAND_HOOK(CmdNextSubpass, nextSubpass),
                COMMAND_HOOK(CmdNextSubpass2, nextSubpass),
                COMMAND_HOOK(CmdNextSubpass2KHR, nextSubpass),
                COMMAND_HOOK(CmdEndRenderPass, endPass),
                COMMAND_HOOK(CmdEndRenderPass2, endPass),
                COMMAND_HOOK(CmdEndRenderPass2KHR, endPass),

                COMMAND_HOOK(CmdBindPipeline, bindPipeline),
                COMMAND_HOOK(CmdSetDepthTestEnable, setDepthTest),
                COMMAND_HOOK(CmdSetDepthTestEnableEXT, setDepthTest),
                COMMAND_HOOK(CmdSetDepthWriteEnable, setDepthWrite),
                COMMAND_HOOK(CmdSetDepthWriteEnableEXT, setDepthWrite),

                COMMAND_HOOK(CmdDraw, draw),
                COMMAND_HOOK(CmdDrawIndexed, draw),
                COMMAND_HOOK(CmdDrawMultiEXT, drawMultiVertices),
                COMMAND_HOOK(CmdDrawMultiIndexedEXT, drawMultiIndexed),
                COMMAND_HOOK(CmdDrawIndirect, drawIndirect),
                COMMAND_HOOK(CmdDrawIndirectCount, drawIndirect),
                COMMAND_HOOK(CmdDrawIndirectCountKHR, drawIndirect),
                COMMAND_HOOK(CmdDrawIndexedIndirect, drawIndirect),
                COMMAND_HOOK(CmdDrawIndexedIndirectCount, drawIndirect),
                COMMAND_HOOK(CmdDrawIndexedIndirectCountKHR, drawIndirect),
                COMMAND_HOOK(CmdDrawMeshTasksEXT, drawIndirect),
                COMMAND_HOOK(CmdDrawMeshTasksIndirectEXT, drawIndirect),
                COMMAND_HOOK(CmdDrawMeshTasksIndirectCountEXT, drawIndirect),
#ifdef VK_KHR_device_address_commands
                COMMAND_HOOK(CmdDrawIndirect2KHR, drawIndirect),
                COMMAND_HOOK(CmdDrawIndirectCount2KHR, drawIndirect),
                COMMAND_HOOK(CmdDrawIndexedIndirect2KHR, drawIndirect),
                COMMAND_HOOK(CmdDrawIndexedIndirectCount2KHR, drawIndirect),
                COMMAND_HOOK(CmdDispatchIndirect2KHR, dispatch),
#endif

                COMMAND_HOOK(CmdDispatch, dispatch),
                COMMAND_HOOK(CmdDispatchBase, dispatch),
                COMMAND_HOOK(CmdDispatchIndirect, dispatch),

                COMMAND_HOOK(CmdCopyImage, transfer<COPY>),
                COMMAND_HOOK(CmdCopyImage2, transfer2<COPY>),
                COMMAND_HOOK(CmdCopyImage2KHR, transfer2<COPY>),
                COMMAND_HOOK(CmdBlitImage, transfer<BLIT>),
                COMMAND_HOOK(CmdBlitImage2, transfer2<BLIT>),
                COMMAND_HOOK(CmdBlitImage2KHR, transfer2<BLIT>),
                COMMAND_HOOK(CmdResolveImage, transfer<RESOLVE>),
                COMMAND_HOOK(CmdResolveImage2, transfer2<RESOLVE>),
                COMMAND_HOOK(CmdResolveImage2KHR, transfer2<RESOLVE>),
                COMMAND_HOOK(CmdClearColorImage, clearImage),
            };
#undef OBJECT_HOOK
#undef COMMAND_HOOK
        }
    } // namespace

    PFN_vkVoidFunction findFrameRecorderHook(const char* name)
    {
        if (!FrameRecorder::isEnabled())
            return nullptr;

        static const auto& hooks = *new std::unordered_map(getHooks());  // Never destroyed, see frameRecorder
        auto               it    = hooks.find(name);
        return it == hooks.end() ? nullptr : it->second;
    }
} // namespace vkBasalt
