#include "frame_recorder/hooks.hpp"

#include <algorithm>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "depth_finder/depth_finder.hpp"
#include "format.hpp"
#include "frame_recorder/frame_recorder.hpp"
#include "hud_finder/command_buffers.hpp"
#include "hud_finder/restarted_rendering.hpp"
#include "logical_device.hpp"
#include "thread_exit.hpp"

namespace vkBasalt
{
    namespace
    {
        bool isShared(const VkImageCreateInfo& createInfo)
        {
            const VkBaseInStructure* pNext = (const VkBaseInStructure*) createInfo.pNext;
            while (pNext && pNext->sType != VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO)
                pNext = pNext->pNext;
            return pNext;
        }

        // The finders have to be able to copy the images that the game draws to
        bool needsCopies(const VkImageCreateInfo& gameInfo)
        {
            if (gameInfo.samples != VK_SAMPLE_COUNT_1_BIT || (gameInfo.usage & VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT))
                return false;
            if (isDepthFormat(gameInfo.format))
                return DepthFinder::isEnabled() && (gameInfo.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);

            // Other programs that use the same image have to create it with the same usage
            return (gameInfo.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) && gameInfo.imageType == VK_IMAGE_TYPE_2D && !isShared(gameInfo);
        }

        VkImageCreateInfo getImageInfo(const VkImageCreateInfo& gameInfo)
        {
            VkImageCreateInfo createInfo = gameInfo;
            if (needsCopies(gameInfo))
                createInfo.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            return createInfo;
        }

        VKAPI_ATTR VkResult VKAPI_CALL createImage(VkDevice                     device,
                                                   const VkImageCreateInfo*     pCreateInfo,
                                                   const VkAllocationCallbacks* pAllocator,
                                                   VkImage*                     pImage)
        {
            const VkImageCreateInfo createInfo = getImageInfo(*pCreateInfo);
            VkResult                result     = findDevice(device)->vkd.CreateImage(device, &createInfo, pAllocator, pImage);
            if (result == VK_SUCCESS)
                frameRecorder.objects.addImage(*pImage, createInfo);
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL destroyImage(VkDevice device, VkImage image, const VkAllocationCallbacks* pAllocator)
        {
            frameRecorder.objects.removeImage(image);
            findDevice(device)->vkd.DestroyImage(device, image, pAllocator);
        }

        // Games can ask this before they create the image
        template<auto Next>
        VKAPI_ATTR void VKAPI_CALL getImageMemoryRequirements(VkDevice                               device,
                                                              const VkDeviceImageMemoryRequirements* pInfo,
                                                              VkMemoryRequirements2*                 pRequirements)
        {
            const VkImageCreateInfo         createInfo = getImageInfo(*pInfo->pCreateInfo);
            VkDeviceImageMemoryRequirements info       = *pInfo;
            info.pCreateInfo                           = &createInfo;
            (findDevice(device)->vkd.*Next)(device, &info, pRequirements);
        }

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
            {
                renderPass.loadOps.push_back(createInfo.pAttachments[i].loadOp);
                renderPass.finalLayouts.push_back(createInfo.pAttachments[i].finalLayout);
            }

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

        // Games often don't need the depth and stencil anymore after a pass. We do: the depth finder copies it then, and a pass
        // that we split goes on with it.
        void keep(VkAttachmentStoreOp& storeOp)
        {
            if (storeOp == VK_ATTACHMENT_STORE_OP_DONT_CARE)
                storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        }

        bool resolvesDepth(const VkSubpassDescription&) { return false; }
        bool resolvesDepth(const VkSubpassDescription2& subpass)
        {
            const VkBaseInStructure* pNext = (const VkBaseInStructure*) subpass.pNext;
            while (pNext && pNext->sType != VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE)
                pNext = pNext->pNext;
            return pNext;
        }

        // A pass that continues in a later subpass has to go through the earlier ones again. If those resolve something, they'd
        // do it with what was drawn later.
        template<typename Subpass>
        bool canRepeat(const Subpass& subpass)
        {
            const auto* pResolves = subpass.pResolveAttachments;
            const auto  isUnused  = [](const auto& resolve) { return resolve.attachment == VK_ATTACHMENT_UNUSED; };
            return !resolvesDepth(subpass) && (!pResolves || std::all_of(pResolves, pResolves + subpass.colorAttachmentCount, isUnused));
        }

        // For continuing a pass after we ended it in the middle. Both render passes are compatible, so the game's framebuffers
        // and pipelines work with this one too. Null if something would be lost.
        template<auto Next, typename CreateInfo>
        VkRenderPass createContinuation(LogicalDevice* pLogicalDevice, CreateInfo createInfo)
        {
            std::vector attachments(createInfo.pAttachments, createInfo.pAttachments + createInfo.attachmentCount);
            const bool  isKept = std::all_of(attachments.begin(), attachments.end(), [](auto& attachment) { return continueAttachment(attachment); });
            const auto  isRepeatable = [](const auto& subpass) { return canRepeat(subpass); };
            const auto* pSubpasses   = createInfo.pSubpasses;
            if (!isKept || !std::all_of(pSubpasses, pSubpasses + createInfo.subpassCount - 1, isRepeatable))
                return VK_NULL_HANDLE;

            VkRenderPass continuation = VK_NULL_HANDLE;
            createInfo.pAttachments   = attachments.data();
            const VkResult result     = (pLogicalDevice->vkd.*Next)(pLogicalDevice->device, &createInfo, nullptr, &continuation);
            return result == VK_SUCCESS ? continuation : VK_NULL_HANDLE;
        }

        template<auto Next, typename CreateInfo>
        VKAPI_ATTR VkResult VKAPI_CALL createRenderPass(VkDevice                     device,
                                                        const CreateInfo*            pCreateInfo,
                                                        const VkAllocationCallbacks* pAllocator,
                                                        VkRenderPass*                pRenderPass)
        {
            std::vector attachments(pCreateInfo->pAttachments, pCreateInfo->pAttachments + pCreateInfo->attachmentCount);
            for (auto& attachment : attachments)
            {
                if (isDepthFormat(attachment.format))
                    keep(attachment.storeOp);
                if (isStencilFormat(attachment.format))
                    keep(attachment.stencilStoreOp);
            }
            CreateInfo createInfo   = *pCreateInfo;
            createInfo.pAttachments = attachments.data();

            LogicalDevice* pLogicalDevice = findDevice(device);
            VkResult       result         = (pLogicalDevice->vkd.*Next)(device, &createInfo, pAllocator, pRenderPass);
            if (result != VK_SUCCESS)
                return result;

            TrackedRenderPass renderPass = readRenderPass(createInfo);
            renderPass.continuation      = createContinuation<Next>(pLogicalDevice, createInfo);
            frameRecorder.objects.addRenderPass(*pRenderPass, std::move(renderPass));
            return result;
        }

        VKAPI_ATTR void VKAPI_CALL destroyRenderPass(VkDevice device, VkRenderPass renderPass, const VkAllocationCallbacks* pAllocator)
        {
            const VkRenderPass    continuation = frameRecorder.objects.removeRenderPass(renderPass);
            const DeviceDispatch& vkd          = findDevice(device)->vkd;
            vkd.DestroyRenderPass(device, continuation, nullptr);
            vkd.DestroyRenderPass(device, renderPass, pAllocator);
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
            tracked.drawState = {};
            tracked.hudCommands.begin(commandBuffer, tracked.pLogicalDevice, *pBeginInfo);
            tracked.depthCommands.begin(commandBuffer, tracked.pLogicalDevice, *pBeginInfo);
            return tracked.pLogicalDevice->vkd.BeginCommandBuffer(commandBuffer, pBeginInfo);
        }

        template<auto Record, typename... Args>
        void VKAPI_CALL recordCommand(VkCommandBuffer commandBuffer, Args... args)
        {
            Record(commandBuffer, args...);
        }

        // Next is the function of the next layer, Record tells the frame recorder about the call, and Track the HUD and depth finders
        template<auto Next, auto Record, auto Track, typename... Args>
        VKAPI_ATTR void VKAPI_CALL callCommand(VkCommandBuffer commandBuffer, Args... args)
        {
            if (frameRecorder.isRecording())
                callBeforeThreadExit<&recordCommand<Record, Args...>, void, VkCommandBuffer, Args...>(commandBuffer, args...);

            TrackedCommandBuffer& tracked = getTrackedCommandBuffer(commandBuffer);
            Track(tracked, args...);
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
            tracked.depthCommands.endPass();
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

        constexpr auto trackBeginRendering = [](TrackedCommandBuffer& tracked, const VkRenderingInfo* pInfo) {
            tracked.hudCommands.beginRendering(*pInfo);
            tracked.depthCommands.beginRendering(*pInfo);
        };

        VkSubpassContents getContents(VkSubpassContents contents) { return contents; }
        VkSubpassContents getContents(const VkSubpassBeginInfo* pInfo) { return pInfo->contents; }

        constexpr auto trackBeginRenderPass = [](TrackedCommandBuffer& tracked, const VkRenderPassBeginInfo* pBeginInfo, auto subpassInfo) {
            tracked.hudCommands.beginRenderPass(*pBeginInfo, getContents(subpassInfo));
            tracked.depthCommands.beginRenderPass(*pBeginInfo, getContents(subpassInfo));
        };

        constexpr auto trackNextSubpass = [](TrackedCommandBuffer& tracked, auto subpassInfo, auto...) {
            tracked.hudCommands.nextSubpass(getContents(subpassInfo));
            tracked.depthCommands.nextSubpass(getContents(subpassInfo));
        };

        constexpr auto trackExecuteCommands = [](TrackedCommandBuffer& tracked, uint32_t count, const VkCommandBuffer* pSecondaries) {
            for (uint32_t i = 0; i < count; i++)
            {
                const TrackedCommandBuffer& secondary = getTrackedCommandBuffer(pSecondaries[i]);
                tracked.hudCommands.executeCommands(secondary.hudCommands);
                tracked.depthCommands.executeCommands(secondary.depthCommands);
            }
        };

        constexpr auto trackBeginScope = [](TrackedCommandBuffer& tracked, auto...) {
            tracked.hudCommands.beginScope();
            tracked.depthCommands.beginScope();
        };

        constexpr auto trackEndScope = [](TrackedCommandBuffer& tracked, auto...) {
            tracked.hudCommands.endScope();
            tracked.depthCommands.endScope();
        };

        constexpr auto trackBindPipeline = [](TrackedCommandBuffer& tracked, VkPipelineBindPoint bindPoint, VkPipeline pipeline) {
            if (bindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS)
                tracked.drawState.bindPipeline(pipeline);
        };

        constexpr auto trackDepthTest = [](TrackedCommandBuffer& tracked, VkBool32 enabled) { tracked.drawState.setDepthTest(enabled); };

        constexpr auto trackDepthWrite = [](TrackedCommandBuffer& tracked, VkBool32 enabled) { tracked.drawState.setDepthWrite(enabled); };

        constexpr auto trackStencilTest = [](TrackedCommandBuffer& tracked, VkBool32 enabled) { tracked.drawState.setStencilTest(enabled); };

        constexpr auto trackStencilOp = [](TrackedCommandBuffer& tracked, auto... args) { tracked.drawState.setStencilOp(args...); };

        constexpr auto trackClearAttachments = [](TrackedCommandBuffer&    tracked,
                                                  uint32_t                 count,
                                                  const VkClearAttachment* pAttachments,
                                                  uint32_t                 rectCount,
                                                  const VkClearRect*       pRects) {
            tracked.hudCommands.clearAttachments(count, pAttachments);
            tracked.depthCommands.clearAttachments(count, pAttachments, rectCount, pRects);
        };

        void trackVertices(TrackedCommandBuffer& tracked, uint32_t vertices)
        {
            tracked.hudCommands.draw(tracked.drawState, vertices);
            tracked.depthCommands.draw(tracked.drawState, vertices);
        }

        constexpr auto trackDraw = [](TrackedCommandBuffer& tracked, uint32_t vertices, uint32_t instances, auto...) {
            trackVertices(tracked, vertices * instances);
        };

        constexpr auto trackDrawIndirect = [](TrackedCommandBuffer& tracked, auto...) { trackVertices(tracked, 0); };

        // Both structs have a different size
        constexpr auto trackDrawMulti =
            [](TrackedCommandBuffer& tracked, uint32_t count, const auto* pInfos, uint32_t instances, uint32_t, uint32_t stride, auto...) {
                using DrawInfo = std::remove_cvref_t<decltype(*pInfos)>;
                for (uint32_t i = 0; i < count; i++)
                    trackVertices(tracked, getVertexCount(*(const DrawInfo*) ((const char*) pInfos + i * stride)) * instances);
            };

        constexpr auto trackTransfer = [](TrackedCommandBuffer& tracked, VkImage, VkImageLayout, VkImage destination, auto...) {
            tracked.hudCommands.transfer(destination);
        };

        constexpr auto trackTransfer2 = [](TrackedCommandBuffer& tracked, const auto* pInfo) { tracked.hudCommands.transfer(pInfo->dstImage); };

        constexpr auto trackClearImage = [](TrackedCommandBuffer& tracked, VkImage image, auto...) { tracked.hudCommands.clearImage(image); };

        constexpr auto trackClearDepth = [](TrackedCommandBuffer&           tracked,
                                            VkImage                         image,
                                            VkImageLayout,
                                            const VkClearDepthStencilValue* pValue,
                                            uint32_t                        rangeCount,
                                            const VkImageSubresourceRange*  pRanges) {
            tracked.depthCommands.clearImage(image, *pValue, rangeCount, pRanges);
        };

        template<auto Next>
        VKAPI_ATTR void VKAPI_CALL beginRenderingCommand(VkCommandBuffer commandBuffer, const VkRenderingInfo* pInfo)
        {
            VkRenderingInfo           info = *pInfo;
            VkRenderingAttachmentInfo depth;
            VkRenderingAttachmentInfo stencil;
            if (pInfo->pDepthAttachment)
            {
                depth = *pInfo->pDepthAttachment;
                keep(depth.storeOp);
                info.pDepthAttachment = &depth;
            }
            if (pInfo->pStencilAttachment)
            {
                stencil = *pInfo->pStencilAttachment;
                keep(stencil.storeOp);
                info.pStencilAttachment = &stencil;
            }
            callCommand<Next, beginRendering, trackBeginRendering, const VkRenderingInfo*>(commandBuffer, &info);
        }

        std::unordered_map<std::string_view, PFN_vkVoidFunction> getHooks()
        {
#define OBJECT_HOOK(func, hook) {"vk" #func, getHook<&hook>()}
#define COMMAND_HOOK(func, record, track) {"vk" #func, getCommandHook<&DeviceDispatch::func, record, track>(&DeviceDispatch::func)}
#define DRAW_HOOK(func, record, track) {"vk" #func, getDrawHook<&DeviceDispatch::func, record, track>(&DeviceDispatch::func)}
#define REPEATED_DRAW_HOOK(func, record, track) {"vk" #func, getRepeatedDrawHook<&DeviceDispatch::func, record, track>(&DeviceDispatch::func)}
#define END_PASS_HOOK(func) {"vk" #func, getEndPassHook<&DeviceDispatch::func, endPass>(&DeviceDispatch::func)}
            return {
                OBJECT_HOOK(CreateImage, createImage),
                OBJECT_HOOK(DestroyImage, destroyImage),
                {"vkGetDeviceImageMemoryRequirements", getHook<&getImageMemoryRequirements<&DeviceDispatch::GetDeviceImageMemoryRequirements>>()},
                {"vkGetDeviceImageMemoryRequirementsKHR", getHook<&getImageMemoryRequirements<&DeviceDispatch::GetDeviceImageMemoryRequirementsKHR>>()},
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
                {"vkCmdBeginRendering", getHook<&beginRenderingCommand<&DeviceDispatch::CmdBeginRendering>>()},
                {"vkCmdBeginRenderingKHR", getHook<&beginRenderingCommand<&DeviceDispatch::CmdBeginRenderingKHR>>()},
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
                COMMAND_HOOK(CmdClearDepthStencilImage, clearImage, trackClearDepth),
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
