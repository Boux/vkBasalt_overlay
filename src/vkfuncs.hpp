
#define VK_INSTANCE_FUNCS \
    FORVKFUNC(DestroyInstance) \
    FORVKFUNC(EnumerateDeviceExtensionProperties) \
    FORVKFUNC(GetInstanceProcAddr) \
    FORVKFUNC(GetPhysicalDeviceFormatProperties) \
    FORVKFUNC(GetPhysicalDeviceMemoryProperties) \
    FORVKFUNC(GetPhysicalDeviceQueueFamilyProperties) \
    FORVKFUNC(GetPhysicalDeviceProperties)

#ifdef VK_KHR_device_address_commands
#define VK_DEVICE_ADDRESS_FUNCS \
    FORVKFUNC(CmdBeginConditionalRendering2EXT) \
    FORVKFUNC(CmdBeginTransformFeedback2EXT) \
    FORVKFUNC(CmdEndTransformFeedback2EXT) \
    FORVKFUNC(CmdDispatchIndirect2KHR) \
    FORVKFUNC(CmdDrawIndexedIndirect2KHR) \
    FORVKFUNC(CmdDrawIndexedIndirectCount2KHR) \
    FORVKFUNC(CmdDrawIndirect2KHR) \
    FORVKFUNC(CmdDrawIndirectCount2KHR)
#else
#define VK_DEVICE_ADDRESS_FUNCS
#endif

#ifdef VK_KHR_maintenance10
#define VK_MAINTENANCE10_FUNCS FORVKFUNC(CmdEndRendering2KHR)
#else
#define VK_MAINTENANCE10_FUNCS
#endif

#define VK_DEVICE_FUNCS \
    VK_DEVICE_ADDRESS_FUNCS \
    VK_MAINTENANCE10_FUNCS \
    FORVKFUNC(AllocateCommandBuffers) \
    FORVKFUNC(AllocateDescriptorSets) \
    FORVKFUNC(AllocateMemory) \
    FORVKFUNC(BeginCommandBuffer) \
    FORVKFUNC(BindBufferMemory) \
    FORVKFUNC(BindImageMemory) \
    FORVKFUNC(CmdBeginConditionalRenderingEXT) \
    FORVKFUNC(CmdBeginQuery) \
    FORVKFUNC(CmdBeginQueryIndexedEXT) \
    FORVKFUNC(CmdBeginRenderPass) \
    FORVKFUNC(CmdBeginRenderPass2) \
    FORVKFUNC(CmdBeginRenderPass2KHR) \
    FORVKFUNC(CmdBeginRendering) \
    FORVKFUNC(CmdBeginRenderingKHR) \
    FORVKFUNC(CmdBeginTransformFeedbackEXT) \
    FORVKFUNC(CmdBindDescriptorSets) \
    FORVKFUNC(CmdBindIndexBuffer) \
    FORVKFUNC(CmdBindPipeline) \
    FORVKFUNC(CmdBindVertexBuffers) \
    FORVKFUNC(CmdBlitImage) \
    FORVKFUNC(CmdBlitImage2) \
    FORVKFUNC(CmdBlitImage2KHR) \
    FORVKFUNC(CmdClearColorImage) \
    FORVKFUNC(CmdCopyBufferToImage) \
    FORVKFUNC(CmdCopyImage) \
    FORVKFUNC(CmdCopyImage2) \
    FORVKFUNC(CmdCopyImage2KHR) \
    FORVKFUNC(CmdCopyImageToBuffer) \
    FORVKFUNC(CmdDispatch) \
    FORVKFUNC(CmdDispatchBase) \
    FORVKFUNC(CmdDispatchIndirect) \
    FORVKFUNC(CmdDraw) \
    FORVKFUNC(CmdDrawIndexed) \
    FORVKFUNC(CmdDrawIndexedIndirect) \
    FORVKFUNC(CmdDrawIndexedIndirectCount) \
    FORVKFUNC(CmdDrawIndexedIndirectCountKHR) \
    FORVKFUNC(CmdDrawIndirect) \
    FORVKFUNC(CmdDrawIndirectCount) \
    FORVKFUNC(CmdDrawIndirectCountKHR) \
    FORVKFUNC(CmdDrawMeshTasksEXT) \
    FORVKFUNC(CmdDrawMeshTasksIndirectCountEXT) \
    FORVKFUNC(CmdDrawMeshTasksIndirectEXT) \
    FORVKFUNC(CmdDrawMultiEXT) \
    FORVKFUNC(CmdDrawMultiIndexedEXT) \
    FORVKFUNC(CmdEndConditionalRenderingEXT) \
    FORVKFUNC(CmdEndQuery) \
    FORVKFUNC(CmdEndQueryIndexedEXT) \
    FORVKFUNC(CmdEndRenderPass) \
    FORVKFUNC(CmdEndRenderPass2) \
    FORVKFUNC(CmdEndRenderPass2KHR) \
    FORVKFUNC(CmdEndRendering) \
    FORVKFUNC(CmdEndRenderingKHR) \
    FORVKFUNC(CmdEndTransformFeedbackEXT) \
    FORVKFUNC(CmdExecuteCommands) \
    FORVKFUNC(CmdNextSubpass) \
    FORVKFUNC(CmdNextSubpass2) \
    FORVKFUNC(CmdNextSubpass2KHR) \
    FORVKFUNC(CmdPipelineBarrier) \
    FORVKFUNC(CmdPushConstants) \
    FORVKFUNC(CmdResolveImage) \
    FORVKFUNC(CmdResolveImage2) \
    FORVKFUNC(CmdResolveImage2KHR) \
    FORVKFUNC(CmdSetDepthTestEnable) \
    FORVKFUNC(CmdSetDepthTestEnableEXT) \
    FORVKFUNC(CmdSetDepthWriteEnable) \
    FORVKFUNC(CmdSetDepthWriteEnableEXT) \
    FORVKFUNC(CmdSetScissor) \
    FORVKFUNC(CmdSetViewport) \
    FORVKFUNC(CreateBuffer) \
    FORVKFUNC(CreateCommandPool) \
    FORVKFUNC(CreateDescriptorPool) \
    FORVKFUNC(CreateDescriptorSetLayout) \
    FORVKFUNC(CreateFence) \
    FORVKFUNC(CreateFramebuffer) \
    FORVKFUNC(CreateGraphicsPipelines) \
    FORVKFUNC(CreateImage) \
    FORVKFUNC(CreateImageView) \
    FORVKFUNC(CreatePipelineLayout) \
    FORVKFUNC(CreateRenderPass) \
    FORVKFUNC(CreateRenderPass2) \
    FORVKFUNC(CreateRenderPass2KHR) \
    FORVKFUNC(CreateSampler) \
    FORVKFUNC(CreateSemaphore) \
    FORVKFUNC(CreateShaderModule) \
    FORVKFUNC(CreateSwapchainKHR) \
    FORVKFUNC(DestroyBuffer) \
    FORVKFUNC(DestroyCommandPool) \
    FORVKFUNC(DestroyDescriptorPool) \
    FORVKFUNC(DestroyDescriptorSetLayout) \
    FORVKFUNC(DestroyDevice) \
    FORVKFUNC(DestroyFence) \
    FORVKFUNC(DestroyFramebuffer) \
    FORVKFUNC(DestroyImage) \
    FORVKFUNC(DestroyImageView) \
    FORVKFUNC(DestroyPipeline) \
    FORVKFUNC(DestroyPipelineLayout) \
    FORVKFUNC(DestroyRenderPass) \
    FORVKFUNC(DestroySampler) \
    FORVKFUNC(DestroySemaphore) \
    FORVKFUNC(DestroyShaderModule) \
    FORVKFUNC(DestroySwapchainKHR) \
    FORVKFUNC(DeviceWaitIdle) \
    FORVKFUNC(EndCommandBuffer) \
    FORVKFUNC(FlushMappedMemoryRanges) \
    FORVKFUNC(FreeCommandBuffers) \
    FORVKFUNC(FreeDescriptorSets) \
    FORVKFUNC(FreeMemory) \
    FORVKFUNC(GetBufferMemoryRequirements) \
    FORVKFUNC(GetDeviceProcAddr) \
    FORVKFUNC(GetDeviceQueue) \
    FORVKFUNC(GetDeviceQueue2) \
    FORVKFUNC(GetImageMemoryRequirements) \
    FORVKFUNC(GetSwapchainImagesKHR) \
    FORVKFUNC(MapMemory) \
    FORVKFUNC(QueueBindSparse) \
    FORVKFUNC(QueuePresentKHR) \
    FORVKFUNC(QueueSubmit) \
    FORVKFUNC(QueueSubmit2) \
    FORVKFUNC(QueueSubmit2KHR) \
    FORVKFUNC(QueueWaitIdle) \
    FORVKFUNC(ResetCommandPool) \
    FORVKFUNC(ResetFences) \
    FORVKFUNC(UnmapMemory) \
    FORVKFUNC(UpdateDescriptorSets) \
    FORVKFUNC(WaitForFences)
