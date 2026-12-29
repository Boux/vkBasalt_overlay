#include "frame_recorder/hooks.hpp"

#include <string_view>
#include <type_traits>
#include <unordered_map>

#include "frame_recorder/frame_recorder.hpp"
#include "hud_finder/command_buffers.hpp"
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

        VKAPI_ATTR VkResult VKAPI_CALL allocateCommandBuffers(VkDevice                           device,
                                                              const VkCommandBufferAllocateInfo* pAllocateInfo,
                                                              VkCommandBuffer*                   pCommandBuffers)
        {
            LogicalDevice* pLogicalDevice = findDevice(device);
            VkResult       result         = pLogicalDevice->vkd.AllocateCommandBuffers(device, pAllocateInfo, pCommandBuffers);
            if (result == VK_SUCCESS)
                addCommandBuffers(pLogicalDevice, pAllocateInfo->commandPool, pAllocateInfo->commandBufferCount, pCommandBuffers);
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL freeCommandBuffers(VkDevice               device,
                                                      VkCommandPool          commandPool,
                                                      uint32_t               count,
                                                      const VkCommandBuffer* pCommandBuffers)
        {
            removeCommandBuffers(count, pCommandBuffers);
            findDevice(device)->vkd.FreeCommandBuffers(device, commandPool, count, pCommandBuffers);
        }

        VKAPI_ATTR void VKAPI_CALL destroyCommandPool(VkDevice device, VkCommandPool commandPool, const VkAllocationCallbacks* pAllocator)
        {
            LogicalDevice* pLogicalDevice = findDevice(device);
            if (commandPool)
                removeCommandPool(pLogicalDevice, commandPool);
            pLogicalDevice->vkd.DestroyCommandPool(device, commandPool, pAllocator);
        }

        VKAPI_ATTR VkResult VKAPI_CALL beginCommandBuffer(VkCommandBuffer commandBuffer, const VkCommandBufferBeginInfo* pBeginInfo)
        {
            if (frameRecorder.isRecording())
                frameRecorder.beginCommandBuffer(commandBuffer);

            TrackedCommandBuffer& tracked = getTrackedCommandBuffer(commandBuffer);
            tracked.hudCommands.begin(commandBuffer, tracked.pLogicalDevice, *pBeginInfo);
            return tracked.pLogicalDevice->vkd.BeginCommandBuffer(commandBuffer, pBeginInfo);
        }

        template<auto Record, typename... Args>
        void VKAPI_CALL recordCommand(VkCommandBuffer commandBuffer, Args... args)
        {
            Record(commandBuffer, args...);
        }

        // Next is the function of the next layer, Record tells the frame recorder about the call, and Track the HUD finder
        template<auto Next, auto Record, auto Track, typename... Args>
        VKAPI_ATTR void VKAPI_CALL callCommand(VkCommandBuffer commandBuffer, Args... args)
        {
            if (frameRecorder.isRecording())
                callBeforeThreadExit<&recordCommand<Record, Args...>, void, VkCommandBuffer, Args...>(commandBuffer, args...);

            TrackedCommandBuffer& tracked = getTrackedCommandBuffer(commandBuffer);
            Track(tracked.hudCommands, args...);
            (tracked.pLogicalDevice->vkd.*Next)(commandBuffer, args...);
        }

        // For everything that draws. The HUD is drawn again on images of our own.
        template<auto Next, auto Record, auto Track, typename... Args>
        VKAPI_ATTR void VKAPI_CALL callDraw(VkCommandBuffer commandBuffer, Args... args)
        {
            callCommand<Next, Record, Track, Args...>(commandBuffer, args...);

            TrackedCommandBuffer& tracked = getTrackedCommandBuffer(commandBuffer);
            while (tracked.hudCommands.goToNextImage())
                (tracked.pLogicalDevice->vkd.*Next)(commandBuffer, args...);
        }

        template<auto Next, auto Record, typename... Args>
        VKAPI_ATTR void VKAPI_CALL endPassCommand(VkCommandBuffer commandBuffer, Args... args)
        {
            if (frameRecorder.isRecording())
                Record(commandBuffer, args...);

            TrackedCommandBuffer& tracked = getTrackedCommandBuffer(commandBuffer);
            (tracked.pLogicalDevice->vkd.*Next)(commandBuffer, args...);
            tracked.hudCommands.endPass();
        }

        template<auto Next, auto Record, auto Track, typename... Args>
        PFN_vkVoidFunction getCommandHook(void(VKAPI_PTR* DeviceDispatch::*)(VkCommandBuffer, Args...))
        {
            return getHook<&callCommand<Next, Record, Track, Args...>>();
        }

        // Blocking the signal is too slow for functions that the game calls for every draw, so nothing that they use can
        // have a destructor
        template<auto Next, auto Record, auto Track, typename... Args>
        PFN_vkVoidFunction getDrawHook(void(VKAPI_PTR* DeviceDispatch::*)(VkCommandBuffer, Args...))
        {
            return (PFN_vkVoidFunction) &callCommand<Next, Record, Track, Args...>;
        }

        template<auto Next, auto Record, auto Track, typename... Args>
        PFN_vkVoidFunction getRepeatedDrawHook(void(VKAPI_PTR* DeviceDispatch::*)(VkCommandBuffer, Args...))
        {
            return (PFN_vkVoidFunction) &callDraw<Next, Record, Track, Args...>;
        }

        template<auto Next, auto Record, typename... Args>
        PFN_vkVoidFunction getEndPassHook(void(VKAPI_PTR* DeviceDispatch::*)(VkCommandBuffer, Args...))
        {
            return getHook<&endPassCommand<Next, Record, Args...>>();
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

        constexpr auto ignore = [](auto&&...) {};

        constexpr auto trackBeginRendering = [](HudCommands& commands, const VkRenderingInfo* pInfo) { commands.beginRendering(*pInfo); };

        constexpr auto trackBeginRenderPass = [](HudCommands& commands, const VkRenderPassBeginInfo* pBeginInfo, auto) {
            commands.beginRenderPass(*pBeginInfo);
        };

        constexpr auto trackNextSubpass = [](HudCommands& commands, auto...) { commands.nextSubpass(); };

        constexpr auto trackExecuteCommands = [](HudCommands& commands, uint32_t count, const VkCommandBuffer* pSecondaries) {
            for (uint32_t i = 0; i < count; i++)
                commands.executeCommands(getTrackedCommandBuffer(pSecondaries[i]).hudCommands);
        };

        constexpr auto trackBeginScope = [](HudCommands& commands, auto...) { commands.beginScope(); };

        constexpr auto trackEndScope = [](HudCommands& commands, auto...) { commands.endScope(); };

        constexpr auto trackBindPipeline = [](HudCommands& commands, VkPipelineBindPoint bindPoint, VkPipeline pipeline) {
            if (bindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS)
                commands.bindPipeline(pipeline);
        };

        constexpr auto trackDepthTest = [](HudCommands& commands, VkBool32 enabled) { commands.setDepthTest(enabled); };

        constexpr auto trackDepthWrite = [](HudCommands& commands, VkBool32 enabled) { commands.setDepthWrite(enabled); };

        constexpr auto trackStencilTest = [](HudCommands& commands, VkBool32 enabled) { commands.setStencilTest(enabled); };

        constexpr auto trackStencilOp = [](HudCommands& commands, auto... args) { commands.setStencilOp(args...); };

        constexpr auto trackClearAttachments = [](HudCommands& commands, uint32_t count, const VkClearAttachment* pAttachments, auto...) {
            commands.clearAttachments(count, pAttachments);
        };

        constexpr auto trackDraw = [](HudCommands& commands, uint32_t vertices, uint32_t instances, auto...) { commands.draw(vertices * instances); };

        constexpr auto trackDrawIndirect = [](HudCommands& commands, auto...) { commands.draw(0); };

        // Both structs have a different size
        constexpr auto trackDrawMulti =
            [](HudCommands& commands, uint32_t count, const auto* pInfos, uint32_t instances, uint32_t, uint32_t stride, auto...) {
                using DrawInfo = std::remove_cvref_t<decltype(*pInfos)>;
                for (uint32_t i = 0; i < count; i++)
                    commands.draw(getVertexCount(*(const DrawInfo*) ((const char*) pInfos + i * stride)) * instances);
            };

        constexpr auto trackTransfer = [](HudCommands& commands, VkImage, VkImageLayout, VkImage destination, auto...) {
            commands.transfer(destination);
        };

        constexpr auto trackTransfer2 = [](HudCommands& commands, const auto* pInfo) { commands.transfer(pInfo->dstImage); };

        constexpr auto trackClearImage = [](HudCommands& commands, VkImage image, auto...) { commands.clearImage(image); };

        std::unordered_map<std::string_view, PFN_vkVoidFunction> getHooks()
        {
#define OBJECT_HOOK(func, hook) {"vk" #func, getHook<&hook>()}
#define COMMAND_HOOK(func, record, track) {"vk" #func, getCommandHook<&DeviceDispatch::func, record, track>(&DeviceDispatch::func)}
#define DRAW_HOOK(func, record, track) {"vk" #func, getDrawHook<&DeviceDispatch::func, record, track>(&DeviceDispatch::func)}
#define REPEATED_DRAW_HOOK(func, record, track) {"vk" #func, getRepeatedDrawHook<&DeviceDispatch::func, record, track>(&DeviceDispatch::func)}
#define END_PASS_HOOK(func) {"vk" #func, getEndPassHook<&DeviceDispatch::func, endPass>(&DeviceDispatch::func)}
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
                OBJECT_HOOK(AllocateCommandBuffers, allocateCommandBuffers),
                OBJECT_HOOK(FreeCommandBuffers, freeCommandBuffers),
                OBJECT_HOOK(DestroyCommandPool, destroyCommandPool),
                OBJECT_HOOK(BeginCommandBuffer, beginCommandBuffer),

                COMMAND_HOOK(CmdExecuteCommands, executeCommands, trackExecuteCommands),
                COMMAND_HOOK(CmdBeginRendering, beginRendering, trackBeginRendering),
                COMMAND_HOOK(CmdBeginRenderingKHR, beginRendering, trackBeginRendering),
                END_PASS_HOOK(CmdEndRendering),
                END_PASS_HOOK(CmdEndRenderingKHR),
#ifdef VK_KHR_maintenance10
                END_PASS_HOOK(CmdEndRendering2KHR),
#endif
                COMMAND_HOOK(CmdBeginRenderPass, beginRenderPass, trackBeginRenderPass),
                COMMAND_HOOK(CmdBeginRenderPass2, beginRenderPass, trackBeginRenderPass),
                COMMAND_HOOK(CmdBeginRenderPass2KHR, beginRenderPass, trackBeginRenderPass),
                COMMAND_HOOK(CmdNextSubpass, nextSubpass, trackNextSubpass),
                COMMAND_HOOK(CmdNextSubpass2, nextSubpass, trackNextSubpass),
                COMMAND_HOOK(CmdNextSubpass2KHR, nextSubpass, trackNextSubpass),
                END_PASS_HOOK(CmdEndRenderPass),
                END_PASS_HOOK(CmdEndRenderPass2),
                END_PASS_HOOK(CmdEndRenderPass2KHR),

                COMMAND_HOOK(CmdBeginQuery, ignore, trackBeginScope),
                COMMAND_HOOK(CmdBeginQueryIndexedEXT, ignore, trackBeginScope),
                COMMAND_HOOK(CmdBeginTransformFeedbackEXT, ignore, trackBeginScope),
                COMMAND_HOOK(CmdBeginConditionalRenderingEXT, ignore, trackBeginScope),
                COMMAND_HOOK(CmdEndQuery, ignore, trackEndScope),
                COMMAND_HOOK(CmdEndQueryIndexedEXT, ignore, trackEndScope),
                COMMAND_HOOK(CmdEndTransformFeedbackEXT, ignore, trackEndScope),
                COMMAND_HOOK(CmdEndConditionalRenderingEXT, ignore, trackEndScope),
#ifdef VK_KHR_device_address_commands
                COMMAND_HOOK(CmdBeginTransformFeedback2EXT, ignore, trackBeginScope),
                COMMAND_HOOK(CmdBeginConditionalRendering2EXT, ignore, trackBeginScope),
                COMMAND_HOOK(CmdEndTransformFeedback2EXT, ignore, trackEndScope),
#endif

                DRAW_HOOK(CmdBindPipeline, bindPipeline, trackBindPipeline),
                DRAW_HOOK(CmdSetDepthTestEnable, setDepthTest, trackDepthTest),
                DRAW_HOOK(CmdSetDepthTestEnableEXT, setDepthTest, trackDepthTest),
                DRAW_HOOK(CmdSetDepthWriteEnable, setDepthWrite, trackDepthWrite),
                DRAW_HOOK(CmdSetDepthWriteEnableEXT, setDepthWrite, trackDepthWrite),
                DRAW_HOOK(CmdSetStencilTestEnable, ignore, trackStencilTest),
                DRAW_HOOK(CmdSetStencilTestEnableEXT, ignore, trackStencilTest),
                DRAW_HOOK(CmdSetStencilOp, ignore, trackStencilOp),
                DRAW_HOOK(CmdSetStencilOpEXT, ignore, trackStencilOp),

                REPEATED_DRAW_HOOK(CmdClearAttachments, ignore, trackClearAttachments),

                REPEATED_DRAW_HOOK(CmdDraw, draw, trackDraw),
                REPEATED_DRAW_HOOK(CmdDrawIndexed, draw, trackDraw),
                REPEATED_DRAW_HOOK(CmdDrawMultiEXT, drawMultiVertices, trackDrawMulti),
                REPEATED_DRAW_HOOK(CmdDrawMultiIndexedEXT, drawMultiIndexed, trackDrawMulti),
                REPEATED_DRAW_HOOK(CmdDrawIndirect, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndirectCount, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndirectCountKHR, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndexedIndirect, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndexedIndirectCount, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndexedIndirectCountKHR, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawMeshTasksEXT, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawMeshTasksIndirectEXT, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawMeshTasksIndirectCountEXT, drawIndirect, trackDrawIndirect),
#ifdef VK_KHR_device_address_commands
                REPEATED_DRAW_HOOK(CmdDrawIndirect2KHR, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndirectCount2KHR, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndexedIndirect2KHR, drawIndirect, trackDrawIndirect),
                REPEATED_DRAW_HOOK(CmdDrawIndexedIndirectCount2KHR, drawIndirect, trackDrawIndirect),
                DRAW_HOOK(CmdDispatchIndirect2KHR, dispatch, ignore),
#endif

                DRAW_HOOK(CmdDispatch, dispatch, ignore),
                DRAW_HOOK(CmdDispatchBase, dispatch, ignore),
                DRAW_HOOK(CmdDispatchIndirect, dispatch, ignore),

                COMMAND_HOOK(CmdCopyImage, transfer<COPY>, trackTransfer),
                COMMAND_HOOK(CmdCopyImage2, transfer2<COPY>, trackTransfer2),
                COMMAND_HOOK(CmdCopyImage2KHR, transfer2<COPY>, trackTransfer2),
                COMMAND_HOOK(CmdBlitImage, transfer<BLIT>, trackTransfer),
                COMMAND_HOOK(CmdBlitImage2, transfer2<BLIT>, trackTransfer2),
                COMMAND_HOOK(CmdBlitImage2KHR, transfer2<BLIT>, trackTransfer2),
                COMMAND_HOOK(CmdResolveImage, transfer<RESOLVE>, trackTransfer),
                COMMAND_HOOK(CmdResolveImage2, transfer2<RESOLVE>, trackTransfer2),
                COMMAND_HOOK(CmdResolveImage2KHR, transfer2<RESOLVE>, trackTransfer2),
                COMMAND_HOOK(CmdClearColorImage, clearImage, trackClearImage),
            };
#undef OBJECT_HOOK
#undef COMMAND_HOOK
#undef DRAW_HOOK
#undef REPEATED_DRAW_HOOK
#undef END_PASS_HOOK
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
