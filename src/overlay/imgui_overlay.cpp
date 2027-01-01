#include "imgui_overlay.hpp"
#include "effects/effect_registry.hpp"
#include "settings_manager.hpp"
#include "game_window.hpp"
#include "logger.hpp"
#include "mouse_input.hpp"
#include "keyboard_input.hpp"
#include "input_blocker.hpp"
#include "wayland_connection.hpp"
#include "config_serializer.hpp"
#include "queue.hpp"
#include "params/number_field.hpp"

#include <algorithm>
#include <clocale>
#include <cmath>
#include <fstream>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "imgui/backends/imgui_impl_vulkan.h"

namespace vkBasalt
{
    constexpr double SAVED_MESSAGE_SECONDS = 2.0;

    // Dummy function for Vulkan functions not in vkBasalt's dispatch
    static void dummyVulkanFunc() {}

    // The device that ImGui's Vulkan function pointers currently belong to
    static LogicalDevice* pBackendDevice = nullptr;

    // The loader only sets the dispatch pointer of command buffers that the game allocates, a layer has to set its own
    static VKAPI_ATTR VkResult VKAPI_CALL backendAllocateCommandBuffers(VkDevice                           device,
                                                                        const VkCommandBufferAllocateInfo* pAllocateInfo,
                                                                        VkCommandBuffer*                   pCommandBuffers)
    {
        VkResult result = pBackendDevice->vkd.AllocateCommandBuffers(device, pAllocateInfo, pCommandBuffers);
        if (result != VK_SUCCESS)
            return result;

        for (uint32_t i = 0; i < pAllocateInfo->commandBufferCount; i++)
            initializeDispatchTable(pCommandBuffers[i], device);
        return result;
    }

    static VKAPI_ATTR VkResult VKAPI_CALL backendQueueSubmit(VkQueue queue, uint32_t submitCount, const VkSubmitInfo* pSubmits, VkFence fence)
    {
        auto lock = lockQueue(pBackendDevice, queue);
        return pBackendDevice->vkd.QueueSubmit(queue, submitCount, pSubmits, fence);
    }

    static VKAPI_ATTR VkResult VKAPI_CALL backendQueueWaitIdle(VkQueue)
    {
        waitForQueue(pBackendDevice);
        return VK_SUCCESS;
    }

    // Function loader using vkBasalt's dispatch tables
    static PFN_vkVoidFunction imguiVulkanLoaderDummy(const char* function_name, void* user_data)
    {
        LogicalDevice* device = static_cast<LogicalDevice*>(user_data);

        #define CHECK_BACKEND_FUNC(name) if (strcmp(function_name, "vk" #name) == 0) return (PFN_vkVoidFunction)backend##name
        CHECK_BACKEND_FUNC(AllocateCommandBuffers);
        CHECK_BACKEND_FUNC(QueueSubmit);
        CHECK_BACKEND_FUNC(QueueWaitIdle);
        #undef CHECK_BACKEND_FUNC

        // Device functions from vkBasalt's dispatch table
        #define CHECK_FUNC(name) if (strcmp(function_name, "vk" #name) == 0) return (PFN_vkVoidFunction)device->vkd.name

        CHECK_FUNC(AllocateDescriptorSets);
        CHECK_FUNC(AllocateMemory);
        CHECK_FUNC(BeginCommandBuffer);
        CHECK_FUNC(BindBufferMemory);
        CHECK_FUNC(BindImageMemory);
        CHECK_FUNC(CmdBeginRenderPass);
        CHECK_FUNC(CmdBindDescriptorSets);
        CHECK_FUNC(CmdBindIndexBuffer);
        CHECK_FUNC(CmdBindPipeline);
        CHECK_FUNC(CmdBindVertexBuffers);
        CHECK_FUNC(CmdCopyBufferToImage);
        CHECK_FUNC(CmdDrawIndexed);
        CHECK_FUNC(CmdEndRenderPass);
        CHECK_FUNC(CmdPipelineBarrier);
        CHECK_FUNC(CmdPushConstants);
        CHECK_FUNC(CmdSetScissor);
        CHECK_FUNC(CmdSetViewport);
        CHECK_FUNC(CreateBuffer);
        CHECK_FUNC(CreateCommandPool);
        CHECK_FUNC(CreateDescriptorPool);
        CHECK_FUNC(CreateDescriptorSetLayout);
        CHECK_FUNC(CreateFence);
        CHECK_FUNC(CreateFramebuffer);
        CHECK_FUNC(CreateGraphicsPipelines);
        CHECK_FUNC(CreateImage);
        CHECK_FUNC(CreateImageView);
        CHECK_FUNC(CreatePipelineLayout);
        CHECK_FUNC(CreateRenderPass);
        CHECK_FUNC(CreateSampler);
        CHECK_FUNC(CreateSemaphore);
        CHECK_FUNC(CreateShaderModule);
        CHECK_FUNC(CreateSwapchainKHR);
        CHECK_FUNC(DestroyBuffer);
        CHECK_FUNC(DestroyCommandPool);
        CHECK_FUNC(DestroyDescriptorPool);
        CHECK_FUNC(DestroyDescriptorSetLayout);
        CHECK_FUNC(DestroyFence);
        CHECK_FUNC(DestroyFramebuffer);
        CHECK_FUNC(DestroyImage);
        CHECK_FUNC(DestroyImageView);
        CHECK_FUNC(DestroyPipeline);
        CHECK_FUNC(DestroyPipelineLayout);
        CHECK_FUNC(DestroyRenderPass);
        CHECK_FUNC(DestroySampler);
        CHECK_FUNC(DestroySemaphore);
        CHECK_FUNC(DestroyShaderModule);
        CHECK_FUNC(DestroySwapchainKHR);
        CHECK_FUNC(EndCommandBuffer);
        CHECK_FUNC(FlushMappedMemoryRanges);
        CHECK_FUNC(FreeCommandBuffers);
        CHECK_FUNC(FreeDescriptorSets);
        CHECK_FUNC(FreeMemory);
        CHECK_FUNC(GetBufferMemoryRequirements);
        CHECK_FUNC(GetDeviceQueue);
        CHECK_FUNC(GetImageMemoryRequirements);
        CHECK_FUNC(GetSwapchainImagesKHR);
        CHECK_FUNC(MapMemory);
        CHECK_FUNC(ResetCommandPool);
        CHECK_FUNC(ResetFences);
        CHECK_FUNC(UnmapMemory);
        CHECK_FUNC(UpdateDescriptorSets);
        CHECK_FUNC(WaitForFences);

        #undef CHECK_FUNC

        // Instance functions from vkBasalt's dispatch
        #define CHECK_IFUNC(name) if (strcmp(function_name, "vk" #name) == 0) return (PFN_vkVoidFunction)device->vki.name
        CHECK_IFUNC(GetPhysicalDeviceMemoryProperties);
        CHECK_IFUNC(GetPhysicalDeviceProperties);
        CHECK_IFUNC(GetPhysicalDeviceQueueFamilyProperties);
        #undef CHECK_IFUNC

        // Return dummy for all remaining functions - don't use GetInstanceProcAddr
        // (GetInstanceProcAddr causes rendering issues)
        return (PFN_vkVoidFunction)dummyVulkanFunc;
    }

    static bool loadBackendFunctions(LogicalDevice* pLogicalDevice)
    {
        pBackendDevice = pLogicalDevice;
        return ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_3, imguiVulkanLoaderDummy, pLogicalDevice);
    }

    ImGuiOverlay::ImGuiOverlay(LogicalDevice* device, VkFormat swapchainFormat, OverlayPersistentState* persistentState)
        : pLogicalDevice(device), pPersistentState(persistentState)
    {
        IMGUI_CHECKVERSION();
        imguiContext = ImGui::CreateContext();
        ImGui::SetCurrentContext(imguiContext);  // CreateContext keeps the previous context current if there is one
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;  // Enable docking

        std::string iniPath = ConfigSerializer::getBaseConfigDir() + "/imgui.ini";

        // Load ini file and check if it has docking data
        std::ifstream iniFile(iniPath);
        std::string iniContent((std::istreambuf_iterator<char>(iniFile)),
                                std::istreambuf_iterator<char>());

        if (!iniContent.empty())
            ImGui::LoadIniSettingsFromDisk(iniPath.c_str());

        // Only skip default layout if ini has actual docking data
        if (iniContent.find("[Docking]") != std::string::npos)
            dockLayoutInitialized = true;

        ImGui::StyleColorsDark();

        // Make it semi-transparent
        ImGuiStyle& style = ImGui::GetStyle();
        style.Alpha = 0.9f;
        style.WindowRounding = 5.0f;

        initVulkanBackend(swapchainFormat);

        // Restore UI preferences from persistent state
        if (pPersistentState)
            visible = pPersistentState->visible;
        if (visible)
            setInputActive(true);

        initialized = true;
        Logger::info("ImGui overlay initialized");
    }

    ImGuiOverlay::~ImGuiOverlay()
    {
        if (!initialized) return;

        if (visible)
            setInputActive(false);

        saveLayout();
        waitForQueue(pLogicalDevice);

        if (backendInitialized)
            ImGui_ImplVulkan_Shutdown();
        ImGui::DestroyContext();

        for (auto& frame : frames)
        {
            pLogicalDevice->vkd.DestroyFramebuffer(pLogicalDevice->device, frame.framebuffer, nullptr);
            pLogicalDevice->vkd.DestroyFence(pLogicalDevice->device, frame.fence, nullptr);
        }
        if (commandPool != VK_NULL_HANDLE)
            pLogicalDevice->vkd.DestroyCommandPool(pLogicalDevice->device, commandPool, nullptr);
        if (renderPass != VK_NULL_HANDLE)
            pLogicalDevice->vkd.DestroyRenderPass(pLogicalDevice->device, renderPass, nullptr);
        if (descriptorPool != VK_NULL_HANDLE)
            pLogicalDevice->vkd.DestroyDescriptorPool(pLogicalDevice->device, descriptorPool, nullptr);

        Logger::info("ImGui overlay destroyed");
    }

    void ImGuiOverlay::toggle()
    {
        visible = !visible;
        setInputActive(visible);
        saveToPersistentState();

        // Games can exit without destroying the overlay, so don't rely on the destructor for this
        if (!visible)
            saveLayout();
    }

    void ImGuiOverlay::setInputActive(bool active)
    {
        if (!active)
            unblockInput();
        setMouseEventsEnabled(active);
        setKeyboardEventsEnabled(active);
    }

    void ImGuiOverlay::saveLayout()
    {
        makeCurrent();
        std::string iniPath = ConfigSerializer::getBaseConfigDir() + "/imgui.ini";
        ImGui::SaveIniSettingsToDisk(iniPath.c_str());
    }

    void ImGuiOverlay::saveToPersistentState()
    {
        if (!pPersistentState)
            return;

        // Only save UI preferences - effect state is in the registry, settings in settingsManager
        pPersistentState->visible = visible;
    }

    void ImGuiOverlay::updateState(OverlayState newState)
    {
        state = std::move(newState);

        if (!pEffectRegistry)
            return;

        // Registry is already initialized from config at swapchain creation
        // Just ensure any newly added effects are in the registry
        const auto& selectedEffects = pEffectRegistry->getSelectedEffects();
        for (const auto& effectName : selectedEffects)
        {
            if (!pEffectRegistry->hasEffect(effectName))
                pEffectRegistry->ensureEffect(effectName);
        }
        // No editableParams merging needed - Registry IS the source of truth
    }

    std::vector<std::unique_ptr<EffectParam>> ImGuiOverlay::getModifiedParams()
    {
        if (!pEffectRegistry)
            return {};
        return pEffectRegistry->getAllParameters();
    }

    const std::vector<std::string>& ImGuiOverlay::getSelectedEffects() const
    {
        static std::vector<std::string> empty;
        return pEffectRegistry ? pEffectRegistry->getSelectedEffects() : empty;
    }

    void ImGuiOverlay::saveCurrentConfig()
    {
        if (!pEffectRegistry)
            return;

        const auto& selectedEffects = pEffectRegistry->getSelectedEffects();

        // Collect parameters that differ from defaults using polymorphic interface
        std::vector<ConfigParam> params;
        for (const auto& effectName : selectedEffects)
        {
            // Without its shader, the config file is the only place that knows the values of an effect
            const auto effectParams = pEffectRegistry->getParametersForEffect(effectName);
            if (effectParams.empty() && pEffectRegistry->hasEffectFailed(effectName))
                for (const auto& [name, value] : pEffectRegistry->getConfig()->getEffectLines(effectName, '.'))
                    params.push_back({effectName, name, value});

            for (auto* p : effectParams)
            {
                // The base config can set other values for built-in effects, so their defaults are saved too
                if (!p->hasChanged() && !pEffectRegistry->isEffectBuiltIn(effectName))
                    continue;

                // Use polymorphic serialize method - may return multiple values (e.g., Float2 returns .x and .y)
                auto serialized = p->serialize();
                for (const auto& [suffix, value] : serialized)
                {
                    ConfigParam cp;
                    cp.effectName = p->effectName;
                    // For multi-component params, suffix contains ".x", ".y", etc.
                    // For single-component params, suffix is empty
                    cp.paramName = suffix.empty() ? p->name : suffix;
                    cp.value = value;
                    params.push_back(cp);
                }
            }
        }

        // Collect disabled effects (from registry)
        std::vector<std::string> disabledEffects;
        for (const auto& effect : selectedEffects)
        {
            if (!pEffectRegistry->isEffectEnabled(effect))
                disabledEffects.push_back(effect);
        }

        // Collect effect paths/types for serialization
        std::map<std::string, std::string> effectPaths;
        std::vector<PreprocessorDefinition> allDefs;
        for (const auto& effectName : selectedEffects)
        {
            if (pEffectRegistry->isEffectBuiltIn(effectName))
            {
                std::string effectType = pEffectRegistry->getEffectType(effectName);
                if (!effectType.empty())
                    effectPaths[effectName] = effectType;
            }
            else
            {
                std::string path = pEffectRegistry->getEffectFilePath(effectName);
                if (path.empty())
                    path = pEffectRegistry->getConfig()->getOption<std::string>(effectName);
                if (!path.empty())
                    effectPaths[effectName] = path;

                const auto& defs = pEffectRegistry->getPreprocessorDefs(effectName);
                for (const auto& def : defs)
                    allDefs.push_back(def);
                if (defs.empty() && pEffectRegistry->hasEffectFailed(effectName))
                    for (const auto& [name, value] : pEffectRegistry->getConfig()->getEffectLines(effectName, '@'))
                        allDefs.push_back({name, value, value, effectName});
            }
        }

        saveFailed = !ConfigSerializer::saveConfig(
            saveConfigName, selectedEffects, disabledEffects, pEffectRegistry->isHudMasked(), pEffectRegistry->showsEffectsBehindHud(),
            pEffectRegistry->adjustsToColorCorrection(), params, effectPaths, allDefs);
        showSavedUntil = saveFailed ? 0.0 : ImGui::GetTime() + SAVED_MESSAGE_SECONDS;
        if (saveFailed)
            return;

        // Otherwise our own write looks like an edited config file, which replaces the values in the registry
        pEffectRegistry->getConfig()->reload();
    }

    void ImGuiOverlay::setSelectedEffects(const std::vector<std::string>& effects,
                                          const std::vector<std::string>& disabledEffects)
    {
        if (!pEffectRegistry)
            return;

        pEffectRegistry->setSelectedEffects(effects);

        // Build set of disabled effects for quick lookup
        std::set<std::string> disabledSet(disabledEffects.begin(), disabledEffects.end());

        // Set enabled states in registry: disabled if in disabledEffects, enabled otherwise
        for (const auto& effectName : effects)
        {
            bool enabled = (disabledSet.find(effectName) == disabledSet.end());
            pEffectRegistry->setEffectEnabled(effectName, enabled);
        }
    }

    // ImGui's current context and its Vulkan function pointers are global, but there is one overlay per device
    void ImGuiOverlay::makeCurrent()
    {
        if (ImGui::GetCurrentContext() == imguiContext)
            return;

        ImGui::SetCurrentContext(imguiContext);
        loadBackendFunctions(pLogicalDevice);
    }

    void ImGuiOverlay::createRenderPass(VkFormat format)
    {
        VkAttachmentDescription attachment = {};
        attachment.format = format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef = {};
        colorRef.attachment = 0;
        colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkSubpassDescription subpass = {};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkSubpassDependency dependency = {};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.srcAccessMask = 0;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo renderPassInfo = {};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        renderPassInfo.attachmentCount = 1;
        renderPassInfo.pAttachments = &attachment;
        renderPassInfo.subpassCount = 1;
        renderPassInfo.pSubpasses = &subpass;
        renderPassInfo.dependencyCount = 1;
        renderPassInfo.pDependencies = &dependency;

        pLogicalDevice->vkd.CreateRenderPass(pLogicalDevice->device, &renderPassInfo, nullptr, &renderPass);
        swapchainFormat = format;
    }

    void ImGuiOverlay::updateSwapchainFormat(VkFormat format)
    {
        if (format == swapchainFormat)
            return;

        Logger::debug("overlay format changed from " + std::to_string(swapchainFormat) + " to " + std::to_string(format));
        waitForQueue(pLogicalDevice);
        pLogicalDevice->vkd.DestroyRenderPass(pLogicalDevice->device, renderPass, nullptr);
        createRenderPass(format);

        ImGui_ImplVulkan_PipelineInfo pipelineInfo = {};
        pipelineInfo.RenderPass = renderPass;
        ImGui_ImplVulkan_CreateMainPipeline(&pipelineInfo);
    }

    void ImGuiOverlay::initVulkanBackend(VkFormat swapchainFormat)
    {
        // Load Vulkan functions for ImGui using vkBasalt's dispatch tables
        bool loaded = loadBackendFunctions(pLogicalDevice);
        if (!loaded)
        {
            Logger::err("Failed to load Vulkan functions for ImGui");
            return;
        }
        Logger::debug("ImGui Vulkan functions loaded");

        // Create descriptor pool for ImGui
        VkDescriptorPoolSize poolSizes[] = {
            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 100 }
        };

        VkDescriptorPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        poolInfo.maxSets = 100;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = poolSizes;

        pLogicalDevice->vkd.CreateDescriptorPool(pLogicalDevice->device, &poolInfo, nullptr, &descriptorPool);

        createRenderPass(swapchainFormat);

        // Initialize ImGui Vulkan backend
        ImGui_ImplVulkan_InitInfo initInfo = {};
        initInfo.ApiVersion = VK_API_VERSION_1_3;
        initInfo.Instance = pLogicalDevice->instance;
        initInfo.PhysicalDevice = pLogicalDevice->physicalDevice;
        initInfo.Device = pLogicalDevice->device;
        initInfo.QueueFamily = pLogicalDevice->queueFamilyIndex;
        initInfo.Queue = pLogicalDevice->queue;
        initInfo.DescriptorPool = descriptorPool;
        initInfo.MinImageCount = 2;
        initInfo.ImageCount = FRAMES_IN_FLIGHT;
        initInfo.PipelineInfoMain.RenderPass = renderPass;

        ImGui_ImplVulkan_Init(&initInfo);
        backendInitialized = true;

        // Create command pool
        VkCommandPoolCreateInfo poolCreateInfo = {};
        poolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolCreateInfo.queueFamilyIndex = pLogicalDevice->queueFamilyIndex;
        pLogicalDevice->vkd.CreateCommandPool(pLogicalDevice->device, &poolCreateInfo, nullptr, &commandPool);

        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;

        for (auto& frame : frames)
        {
            VkResult result = backendAllocateCommandBuffers(pLogicalDevice->device, &allocInfo, &frame.commandBuffer);
            ASSERT_VULKAN(result);
            result = pLogicalDevice->vkd.CreateFence(pLogicalDevice->device, &fenceInfo, nullptr, &frame.fence);
            ASSERT_VULKAN(result);
        }

        Logger::debug("ImGui Vulkan backend initialized");
    }

    // Returns false if the GPU can't finish the frame that last used this slot (e.g. device lost)
    bool ImGuiOverlay::waitForFrame(FrameData& frame)
    {
        if (!frame.submitted)
            return true;

        VkResult result = pLogicalDevice->vkd.WaitForFences(pLogicalDevice->device, 1, &frame.fence, VK_TRUE, UINT64_MAX);
        ASSERT_VULKAN(result);
        if (result != VK_SUCCESS)
            return false;

        pLogicalDevice->vkd.ResetFences(pLogicalDevice->device, 1, &frame.fence);
        frame.submitted = false;
        return true;
    }

    VkResult ImGuiOverlay::submitFrame(const VkSubmitInfo& submitInfo)
    {
        FrameData& frame = frames[frameIndex];
        VkResult result = submitToQueue(pLogicalDevice, submitInfo, frame.fence);
        frame.submitted = result == VK_SUCCESS;
        return result;
    }

    VkCommandBuffer ImGuiOverlay::recordFrame(VkImageView imageView, VkFormat format, uint32_t width, uint32_t height, const GameWindow& gameWindow)
    {
        if (!backendInitialized || !visible)
            return VK_NULL_HANDLE;

        makeCurrent();
        updateSwapchainFormat(format);

        frameIndex = (frameIndex + 1) % FRAMES_IN_FLIGHT;
        FrameData& frame = frames[frameIndex];
        if (!waitForFrame(frame))
            return VK_NULL_HANDLE;

        // Create framebuffer for this image view
        pLogicalDevice->vkd.DestroyFramebuffer(pLogicalDevice->device, frame.framebuffer, nullptr);
        frame.framebuffer = VK_NULL_HANDLE;
        VkFramebufferCreateInfo fbInfo = {};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = renderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &imageView;
        fbInfo.width = width;
        fbInfo.height = height;
        fbInfo.layers = 1;
        VkResult result = pLogicalDevice->vkd.CreateFramebuffer(pLogicalDevice->device, &fbInfo, nullptr, &frame.framebuffer);
        ASSERT_VULKAN(result);
        if (result != VK_SUCCESS)
            return VK_NULL_HANDLE;

        // Begin command buffer
        VkCommandBuffer cmd = frame.commandBuffer;
        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        pLogicalDevice->vkd.BeginCommandBuffer(cmd, &beginInfo);

        // Set display size and mouse input BEFORE NewFrame
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2((float)width, (float)height);

        // Read the events even if the game isn't focused, otherwise they pile up until it is
        const bool     usesWayland   = usesWaylandInput(gameWindow);
        const uint32_t focusedWindow = getFocusedX11Window(gameWindow);
        const bool     isFocused     = usesWayland ? isGameFocused(gameWindow) : focusedWindow != 0;
        blockInput(focusedWindow, io.WantTextInput || listeningForKey);
        MouseState mouse = usesWayland ? gameWindow.wayland->getMouseState(width, height) : getMouseState(focusedWindow);
        KeyboardState keyboard = getKeyboardState(gameWindow);
        if (!isFocused)
        {
            mouse = MouseState();
            keyboard = KeyboardState();
        }

        // Mouse input for interactivity
        io.MousePos = mouse.hasPosition ? ImVec2((float)mouse.x, (float)mouse.y) : ImVec2(-FLT_MAX, -FLT_MAX);
        io.MouseDown[0] = mouse.leftButton;
        io.MouseDown[1] = mouse.rightButton;
        io.MouseDown[2] = mouse.middleButton;
        io.MouseWheel = mouse.scrollDelta;
        io.MouseDrawCursor = true;  // Draw software cursor (games often hide the OS cursor)

        // Keyboard input for text fields
        // Keys are one-shot events, so we send press and release in same frame
        io.AddInputCharactersUTF8(keyboard.typedChars.c_str());
        if (keyboard.backspace) { io.AddKeyEvent(ImGuiKey_Backspace, true); io.AddKeyEvent(ImGuiKey_Backspace, false); }
        if (keyboard.del) { io.AddKeyEvent(ImGuiKey_Delete, true); io.AddKeyEvent(ImGuiKey_Delete, false); }
        if (keyboard.enter) { io.AddKeyEvent(ImGuiKey_Enter, true); io.AddKeyEvent(ImGuiKey_Enter, false); }
        if (keyboard.escape) { io.AddKeyEvent(ImGuiKey_Escape, true); io.AddKeyEvent(ImGuiKey_Escape, false); }
        if (keyboard.left) { io.AddKeyEvent(ImGuiKey_LeftArrow, true); io.AddKeyEvent(ImGuiKey_LeftArrow, false); }
        if (keyboard.right) { io.AddKeyEvent(ImGuiKey_RightArrow, true); io.AddKeyEvent(ImGuiKey_RightArrow, false); }
        if (keyboard.home) { io.AddKeyEvent(ImGuiKey_Home, true); io.AddKeyEvent(ImGuiKey_Home, false); }
        if (keyboard.end) { io.AddKeyEvent(ImGuiKey_End, true); io.AddKeyEvent(ImGuiKey_End, false); }

        io.AddKeyEvent(ImGuiMod_Shift, keyboard.shift);
        io.AddKeyEvent(ImGuiMod_Ctrl, keyboard.ctrl);

        // Wine uses the decimal point of the user's language
        ImGui::GetPlatformIO().Platform_LocaleDecimalPoint = *localeconv()->decimal_point;

        // ImGui frame
        ImGui_ImplVulkan_NewFrame();
        ImGui::NewFrame();
        updateSliderPrecision();

        // Create background dockspace (allows windows to dock with each other)
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        ImGuiWindowFlags dockspaceWindowFlags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;

        ImGui::Begin("DockSpaceWindow", nullptr, dockspaceWindowFlags);
        ImGui::PopStyleVar(3);

        ImGuiID dockspace_id = ImGui::GetID("VkBasaltDockSpace");
        ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);

        // Set up default dock layout on first run - floating tabbed window
        if (!dockLayoutInitialized)
        {
            dockLayoutInitialized = true;

            // Create a floating dock node for our windows
            ImGuiID floatingNode = ImGui::DockBuilderAddNode(0, ImGuiDockNodeFlags_None);
            ImGui::DockBuilderSetNodePos(floatingNode, ImVec2(50, 50));
            ImGui::DockBuilderSetNodeSize(floatingNode, ImVec2(400, 500));

            // Dock all windows into this floating node (they become tabs)
            // Last one docked becomes the active tab
            ImGui::DockBuilderDockWindow("Diagnostics", floatingNode);
            ImGui::DockBuilderDockWindow("Settings", floatingNode);
            ImGui::DockBuilderDockWindow("Shaders", floatingNode);
            ImGui::DockBuilderDockWindow("Effects", floatingNode);

            ImGui::DockBuilderFinish(floatingNode);
        }

        updateClipboard(gameWindow, keyboard.paste);
        renderPastedPresetPopup();
        renderPatchNotesPopup();

        ImGui::End();  // DockSpaceWindow

        // Each panel is a separate dockable window (can be dragged out as tabs)
        if (ImGui::Begin("Effects"))
        {
            // Coming back from another tab
            if (ImGui::IsWindowAppearing())
                showMainView();

            if (inSelectionMode)
                renderAddEffectsView();
            else if (inConfigManageMode)
                renderConfigManagerView();
            else
                renderMainView(keyboard);
        }
        ImGui::End();

        if (ImGui::Begin("Shaders"))
            renderShaderManagerView();
        ImGui::End();

        if (ImGui::Begin("Settings"))
            renderSettingsView(keyboard);
        ImGui::End();

        if (ImGui::Begin("Diagnostics"))
            renderDiagnosticsView();
        ImGui::End();

        // Debug window (separate, controlled by setting)
        renderDebugWindow();

        updateShaderDownloads();

        // Global auto-apply check (runs regardless of which tab is active)
        if (settingsManager.getAutoApply() && paramsDirty)
        {
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastChangeTime).count();
            if (elapsed >= settingsManager.getAutoApplyDelay())
            {
                applyRequested = true;
                paramsDirty = false;
            }
        }

        // Focus Effects window on first frame of the session
        static bool firstFrame = true;
        if (firstFrame)
        {
            ImGui::SetWindowFocus("Effects");
            firstFrame = false;
        }

        ImGui::Render();

        // Begin render pass
        VkRenderPassBeginInfo rpBegin = {};
        rpBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpBegin.renderPass = renderPass;
        rpBegin.framebuffer = frame.framebuffer;
        rpBegin.renderArea.extent.width = width;
        rpBegin.renderArea.extent.height = height;

        pLogicalDevice->vkd.CmdBeginRenderPass(cmd, &rpBegin, VK_SUBPASS_CONTENTS_INLINE);
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
        pLogicalDevice->vkd.CmdEndRenderPass(cmd);

        pLogicalDevice->vkd.EndCommandBuffer(cmd);

        return cmd;
    }

} // namespace vkBasalt
