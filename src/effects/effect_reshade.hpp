#ifndef EFFECT_RESHADE_HPP_INCLUDED
#define EFFECT_RESHADE_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <memory>

#include "vulkan_include.hpp"

#include "effect.hpp"
#include "config.hpp"
#include "effect_config.hpp"
#include "effect_registry.hpp"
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
        void virtual useDepthImage(VkImageView depthImageView) override;
        virtual ~ReshadeEffect();

    private:
        ReshadeEffect() = default;

        struct Pass : reshadefx::effect::pass
        {
            bool startsTechnique = false;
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

        std::unordered_map<std::string, VkShaderModule> shaderModules;  // By entry point
        std::unordered_set<std::string>                 discardingShaders;

        std::vector<VkDescriptorSet> inputDescriptorSets;
        std::vector<VkDescriptorSet> outputDescriptorSets;
        std::vector<VkDescriptorSet> backBufferDescriptorSets;

        std::vector<std::vector<VkFramebuffer>> framebuffers;

        VkDescriptorSetLayout                 uniformDescriptorSetLayout      = VK_NULL_HANDLE;
        VkDescriptorSetLayout                 imageSamplerDescriptorSetLayout = VK_NULL_HANDLE;
        VkDescriptorPool                      descriptorPool                  = VK_NULL_HANDLE;
        std::vector<VkRenderPass>             renderPasses;
        std::vector<std::vector<std::string>> renderTargets;
        std::vector<VkRenderPassBeginInfo>    renderPassBeginInfos;
        VkPipelineLayout                      pipelineLayout = VK_NULL_HANDLE;
        std::vector<VkPipeline>               graphicsPipelines;
        std::vector<bool>                     switchSamplers;
        std::vector<bool>                     needsPicture;  // Passes on the screen that don't draw every pixel
        VkExtent2D                            imageExtent;
        std::vector<VkSampler>                samplers;
        EffectRegistry*                       pEffectRegistry;
        std::string                           effectName;
        std::string                           effectPath;  // Path to .fx file (may differ from effectName)
        std::vector<PreprocessorDefinition>   customPreprocessorDefs;  // User-defined macros
        reshadefx::effect::effect_module      module;
        std::vector<Pass>                     passes;  // Of all techniques that run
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

        CompiledShader compile() const;
        void          createShaderModule(const reshadefx::codegen& codegen, const std::string& entryPoint);
        std::vector<Pass> getPasses() const;
        bool          canSkipPixels(const Pass& pass) const;
        VkFormat      convertReshadeFormat(reshadefx::effect::texture_format texFormat);
        VkCompareOp   convertReshadeCompareOp(reshadefx::effect::stencil_func compareOp);
        VkStencilOp   convertReshadeStencilOp(reshadefx::effect::stencil_op stencilOp);
        VkBlendOp     convertReshadeBlendOp(reshadefx::effect::blend_op blendOp);
        VkBlendFactor convertReshadeBlendFactor(reshadefx::effect::blend_factor blendFactor);
    };
} // namespace vkBasalt

#endif // EFFECT_RESHADE_HPP_INCLUDED
