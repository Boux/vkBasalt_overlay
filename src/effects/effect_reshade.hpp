#ifndef EFFECT_RESHADE_HPP_INCLUDED
#define EFFECT_RESHADE_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include <memory>
#include <optional>

#include "vulkan_include.hpp"

#include "effect.hpp"
#include "config.hpp"
#include "effect_config.hpp"
#include "effect_registry.hpp"
#include "effects/passes/compute_pass.hpp"
#include "effects/passes/graphics_pass.hpp"
#include "reshade_uniforms.hpp"

#include "logical_device.hpp"

#include "reshade_parser.hpp"

namespace vkBasalt
{
    class ReshadeEffect : public Effect
    {
    public:
        ReshadeEffect(LogicalDevice*       pLogicalDevice,
                      VkFormat             format,
                      VkExtent2D           imageExtent,
                      std::vector<VkImage> inputImages,
                      std::vector<VkImage> outputImages,
                      EffectRegistry*      pEffectRegistry,
                      std::string          effectName,
                      std::string          effectPath = "",  // Optional: explicit path to .fx file
                      std::vector<PreprocessorDefinition> customDefs = {});  // Custom preprocessor definitions
        void virtual applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer) override;
        void virtual updateEffect() override;
        bool virtual stopTechniques() override;
        void virtual useDepthImage(VkImageView depthImageView) override;
        virtual ~ReshadeEffect();

    private:
        ReshadeEffect() = default;

        struct Pass : reshadefx::effect::pass
        {
            bool                          startsTechnique = false;
            int                           timeout         = 0;      // Of its technique, in milliseconds. 0 if it never stops
            bool                          needsPicture    = false;  // Draws to the screen, but not to every pixel
            bool                          isStopped       = false;
            std::unique_ptr<GraphicsPass> pGraphics;
            std::unique_ptr<ComputePass>  pCompute;  // Has either this or pGraphics

            bool drawsToScreen() const
            {
                return render_target_names[0].empty() && !usesCompute();
            }

            bool usesCompute() const
            {
                return !cs_entry_point.empty();
            }

            bool canStop() const
            {
                return timeout > 0 && !isStopped;
            }
        };

        LogicalDevice*           pLogicalDevice = nullptr;
        std::vector<VkImage>     inputImages;
        std::vector<VkImage>     outputImages;
        std::vector<VkImageView> inputImageViewsSRGB;
        std::vector<VkImageView> inputImageViewsUNORM;
        std::vector<VkImageView> outputImageViewsSRGB;
        std::vector<VkImageView> outputImageViewsUNORM;

        std::unordered_map<std::string, std::vector<VkImage>>     textureImages;
        std::unordered_map<std::string, std::vector<VkImageView>> textureImageViewsUNORM;
        std::unordered_map<std::string, std::vector<VkImageView>> textureImageViewsSRGB;
        std::unordered_map<std::string, std::vector<VkImageView>> renderImageViewsSRGB;
        std::unordered_map<std::string, std::vector<VkImageView>> renderImageViewsUNORM;

        std::unordered_map<std::string, VkFormat>   textureFormatsUNORM;
        std::unordered_map<std::string, VkFormat>   textureFormatsSRGB;
        std::unordered_map<std::string, uint32_t>   textureMipLevels;
        std::unordered_map<std::string, VkExtent3D> textureExtents;
        std::unordered_map<std::string, VkImageViewType> textureViewTypes;
        std::unordered_set<std::string>             storageTextures;  // Compute shaders can write to these
        std::vector<VkImageView>                    storageImageViews;

        std::unordered_map<std::string, VkShaderModule> shaderModules;  // By entry point
        std::unordered_set<std::string>                 discardingShaders;
        std::unordered_set<std::string>                 conditionalShaders;

        std::vector<VkDescriptorSet> inputDescriptorSets;
        std::vector<VkDescriptorSet> outputDescriptorSets;
        std::vector<VkDescriptorSet> backBufferDescriptorSets;
        VkDescriptorSet              storageDescriptorSet = VK_NULL_HANDLE;  // Null if the shader has no storages

        VkDescriptorSetLayout                 uniformDescriptorSetLayout      = VK_NULL_HANDLE;
        VkDescriptorSetLayout                 imageSamplerDescriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorSetLayout                 storageDescriptorSetLayout      = VK_NULL_HANDLE;
        VkDescriptorPool                      descriptorPool                  = VK_NULL_HANDLE;
        VkPipelineLayout                      pipelineLayout = VK_NULL_HANDLE;
        VkExtent2D                            imageExtent;
        std::vector<VkSampler>                samplers;
        EffectRegistry*                       pEffectRegistry;
        std::string                           effectName;
        std::string                           effectPath;  // Path to .fx file (may differ from effectName)
        std::vector<PreprocessorDefinition>   customPreprocessorDefs;  // User-defined macros
        reshadefx::effect::effect_module      module;
        std::vector<Pass>                     passes;  // Of all techniques that run
        bool                                  hasComputePasses = false;
        bool                                  hasTimeouts      = false;  // If any pass can still stop
        std::optional<std::chrono::steady_clock::time_point> firstFrame;  // Empty until the effect is shown
        std::vector<VkDeviceMemory>           textureMemory;

        VkFormat    inputOutputFormatUNORM;
        VkFormat    inputOutputFormatSRGB;
        VkFormat    stencilFormat;
        VkImage     stencilImage     = VK_NULL_HANDLE;
        VkImageView stencilImageView = VK_NULL_HANDLE;
        // how often the shader writes to the reshade back buffer
        // we need to flip the "backbuffer" after each write if there is a next one
        int                      outputWrites = 0;
        std::vector<VkImage>     backBufferImages;
        std::vector<VkImageView> backBufferImageViewsUNORM;
        std::vector<VkImageView> backBufferImageViewsSRGB;
        VkBuffer                 stagingBuffer       = VK_NULL_HANDLE;
        VkDeviceMemory           stagingBufferMemory = VK_NULL_HANDLE;
        uint32_t                 bufferSize          = 0;
        VkDescriptorSet          bufferDescriptorSet;

        std::vector<std::shared_ptr<ReshadeUniform>> uniforms;

        std::string getShaderPath() const;
        CompiledShader compile() const;
        void          createShaderModule(const reshadefx::codegen& codegen, const std::string& entryPoint);
        std::vector<Pass> getPasses() const;
        bool          canSkipPixels(const Pass& pass) const;
        std::vector<RenderTarget> getRenderTargets(const Pass& pass, bool toBackBuffer) const;
        VkImageLayout getTextureLayout(const std::string& name) const;
        std::vector<std::string> getWrittenTextures(const Pass& pass) const;
        void          createStorageDescriptorSet();
    };
} // namespace vkBasalt

#endif // EFFECT_RESHADE_HPP_INCLUDED
