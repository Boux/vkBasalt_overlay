#include "effect_reshade.hpp"

#include <cstring>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <bit>
#include <cassert>
#include <memory>
#include <stdexcept>

#include <set>
#include <algorithm>
#include <filesystem>

#include "image_view.hpp"
#include "descriptor_set.hpp"
#include "buffer.hpp"
#include "renderpass.hpp"
#include "graphics_pipeline.hpp"
#include "framebuffer.hpp"
#include "shader.hpp"
#include "sampler.hpp"
#include "image.hpp"
#include "format.hpp"
#include "config_serializer.hpp"
#include "discard_search.hpp"
#include "reshade_parser.hpp"
#include "shader_folders.hpp"

#include "util.hpp"

#include "stb_image.h"
#include "stb_image_dds.h"
#include "stb_image_resize.h"

namespace vkBasalt
{
    namespace
    {
        constexpr VkPipelineStageFlags samplingStages   = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        constexpr VkPipelineStageFlags stencilStages    = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        constexpr VkPipelineStageFlags attachmentStages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | stencilStages;

        constexpr VkAccessFlags attachmentWrites = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        constexpr VkAccessFlags attachmentAccess =
            attachmentWrites | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;

        // Number of channels for the formats that image files can be loaded into, 0 for the others
        int getFileChannels(reshadefx::effect::texture_format format)
        {
            switch (format)
            {
                case reshadefx::effect::texture_format::r8: return 1;
                case reshadefx::effect::texture_format::rg8: return 2;
                case reshadefx::effect::texture_format::rgba8: return 4;
                default: return 0;
            }
        }

        FILE* openTextureFile(const std::string& name)
        {
            ShaderManagerConfig shaderMgrConfig = ConfigSerializer::loadShaderManagerConfig();
            for (const auto& texPath : shaderMgrConfig.discoveredTexturePaths)
            {
                if (FILE* file = fopen((texPath + "/" + name).c_str(), "rb"))
                    return file;
            }
            throw std::runtime_error("couldn't find texture " + name + " (searched "
                                     + std::to_string(shaderMgrConfig.discoveredTexturePaths.size()) + " directories)");
        }

        // Loads an image file and converts it to the size and format of the texture
        std::vector<stbi_uc> loadTextureFile(const reshadefx::effect::texture& texture, const std::string& name)
        {
            const int channels = getFileChannels(texture.format);
            if (channels == 0)
                throw std::runtime_error("texture " + name + " can't be loaded, only the formats R8, RG8 and RGBA8 are supported for files");

            // With two channels stb_image returns grey and alpha instead of red and green
            const int loadedChannels = channels == 2 ? 4 : channels;

            FILE* file = openTextureFile(name);
            int   width, height, fileChannels;
            auto  loadFunc = stbi_dds_test_file(file) ? stbi_dds_load_from_file : stbi_load_from_file;

            std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(loadFunc(file, &width, &height, &fileChannels, loadedChannels), stbi_image_free);
            fclose(file);
            if (!pixels)
                throw std::runtime_error("couldn't read texture " + name + ", the file is damaged or has an unsupported format");

            const size_t pixelCount = static_cast<size_t>(width) * height;
            for (size_t i = 0; channels == 2 && i < pixelCount; i++)
            {
                pixels.get()[i * 2]     = pixels.get()[i * 4];
                pixels.get()[i * 2 + 1] = pixels.get()[i * 4 + 1];
            }

            if (static_cast<uint32_t>(width) == texture.width && static_cast<uint32_t>(height) == texture.height)
                return std::vector<stbi_uc>(pixels.get(), pixels.get() + pixelCount * channels);

            std::vector<stbi_uc> resizedPixels(static_cast<size_t>(texture.width) * texture.height * channels);
            stbir_resize_uint8(pixels.get(), width, height, 0, resizedPixels.data(), texture.width, texture.height, 0, channels);
            return resizedPixels;
        }

        template<typename T>
        std::vector<uint32_t> getComponents(const T& vectorParam)
        {
            std::vector<uint32_t> components(vectorParam.componentCount);
            std::memcpy(components.data(), vectorParam.value, components.size() * sizeof(uint32_t));
            return components;
        }

        // As the 32-bit numbers that Vulkan wants for constants, no matter which type they have
        std::vector<uint32_t> getNumbers(const EffectParam* param)
        {
            if (const auto* p = dynamic_cast<const FloatParam*>(param))
                return {std::bit_cast<uint32_t>(p->value)};
            if (const auto* p = dynamic_cast<const IntParam*>(param))
                return {std::bit_cast<uint32_t>(p->value)};
            if (const auto* p = dynamic_cast<const UintParam*>(param))
                return {p->value};
            if (const auto* p = dynamic_cast<const BoolParam*>(param))
                return {p->value ? VK_TRUE : VK_FALSE};
            if (const auto* p = dynamic_cast<const FloatVecParam*>(param))
                return getComponents(*p);
            if (const auto* p = dynamic_cast<const IntVecParam*>(param))
                return getComponents(*p);
            if (const auto* p = dynamic_cast<const UintVecParam*>(param))
                return getComponents(*p);
            return {};
        }

        struct Constants
        {
            std::vector<VkSpecializationMapEntry> entries;
            std::vector<uint32_t>                 values;
        };

        // The parameters' values. Each component of a vector is a constant with its own id.
        Constants getConstants(const reshadefx::effect::effect_module& module, const std::string& effectName, EffectRegistry* pEffectRegistry)
        {
            Constants constants;
            uint32_t  nextId = 0;
            for (const auto& constant : module.spec_constants)
            {
                const uint32_t firstId = nextId;
                nextId += constant.type.components();

                // Without a value in the registry, it keeps the one from the shader
                const std::vector<uint32_t> numbers = getNumbers(pEffectRegistry->getParameter(effectName, constant.name));
                if (numbers.size() != constant.type.components())
                    continue;

                for (uint32_t i = 0; i < numbers.size(); i++)
                {
                    constants.entries.push_back({firstId + i, static_cast<uint32_t>(constants.values.size() * sizeof(uint32_t)), sizeof(uint32_t)});
                    constants.values.push_back(numbers[i]);
                }
            }
            return constants;
        }

        // Only arrays have an initial value, the other uniforms with one are specialization constants
        void writeInitialValue(const reshadefx::effect::uniform& uniform, uint8_t* bufferData)
        {
            const std::vector<reshadefx::constant>& elements = uniform.initializer_value.array_data;
            const uint32_t rows    = uniform.type.is_matrix() ? uniform.type.rows : 1;
            const uint32_t columns = uniform.type.is_matrix() ? uniform.type.cols : uniform.type.rows;
            for (size_t row = 0; row < elements.size() * rows; row++)
                std::memcpy(bufferData + uniform.offset + row * 16, elements[row / rows].as_uint + row % rows * columns, columns * sizeof(uint32_t));
        }
    } // anonymous namespace

    // Delegates to the default constructor so that the destructor still cleans up if this one throws
    ReshadeEffect::ReshadeEffect(LogicalDevice*       pLogicalDevice,
                                 VkFormat             format,
                                 VkExtent2D           imageExtent,
                                 std::vector<VkImage> inputImages,
                                 std::vector<VkImage> outputImages,
                                 EffectRegistry*      pEffectRegistry,
                                 std::string          effectName,
                                 std::string          effectPath,
                                 std::vector<PreprocessorDefinition> customDefs)
        : ReshadeEffect()
    {
        Logger::debug("in creating ReshadeEffect");

        this->pLogicalDevice        = pLogicalDevice;
        this->imageExtent           = imageExtent;
        this->inputImages           = inputImages;
        this->outputImages          = outputImages;
        this->pEffectRegistry       = pEffectRegistry;
        this->effectName            = effectName;
        this->effectPath            = effectPath;
        this->customPreprocessorDefs = customDefs;
        inputOutputFormatUNORM = convertToUNORM(format);
        inputOutputFormatSRGB  = convertToSRGB(format);

        inputImageViewsSRGB  = createImageViews(pLogicalDevice, inputOutputFormatSRGB, inputImages);
        inputImageViewsUNORM = createImageViews(pLogicalDevice, inputOutputFormatUNORM, inputImages);
        Logger::debug("created input ImageViews");
        outputImageViewsSRGB  = createImageViews(pLogicalDevice, inputOutputFormatSRGB, outputImages);
        outputImageViewsUNORM = createImageViews(pLogicalDevice, inputOutputFormatUNORM, outputImages);
        Logger::debug("created ImageViews");

        const CompiledShader shader = compile();
        module                      = shader.codegen->module();
        passes                      = getPasses();
        for (const auto& pass : passes)
        {
            createShaderModule(*shader.codegen, pass.vs_entry_point);
            createShaderModule(*shader.codegen, pass.ps_entry_point);
        }

        enumerateReshadeUniforms(module);

        uniforms = createReshadeUniforms(module);

        bufferSize = module.total_uniform_size;
        if (bufferSize)
        {
            createBuffer(pLogicalDevice,
                         bufferSize,
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                         stagingBuffer,
                         stagingBufferMemory);

            // Uniforms without a known source are never updated, ReShade leaves them at zero
            void*    data;
            VkResult result = pLogicalDevice->vkd.MapMemory(pLogicalDevice->device, stagingBufferMemory, 0, bufferSize, 0, &data);
            throwIfFailed(result, "map the uniform buffer");
            std::memset(data, 0, bufferSize);
            for (const auto& uniform : module.uniforms)
                writeInitialValue(uniform, static_cast<uint8_t*>(data));
            pLogicalDevice->vkd.UnmapMemory(pLogicalDevice->device, stagingBufferMemory);
        }

        stencilFormat = getStencilFormat(pLogicalDevice);
        Logger::debug("Stencil Format: " + std::to_string(stencilFormat));
        textureMemory.push_back(VK_NULL_HANDLE);
        stencilImage = createImages(pLogicalDevice,
                                    1,
                                    {imageExtent.width, imageExtent.height, 1},
                                    stencilFormat,
                                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                    textureMemory.back())[0];

        stencilImageView = createImageViews(
            pLogicalDevice, stencilFormat, {stencilImage}, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)[0];

        std::vector<std::vector<VkImageView>> imageViewVector;

        for (size_t i = 0; i < module.textures.size(); i++)
        {
            // TODO: the images and views are always 2D
            if (module.textures[i].type != reshadefx::effect::texture_type::texture_2d)
                throw std::runtime_error("the shader has a texture with one or three dimensions, which vkBasalt can't use yet");

            // Shaders can ask for more levels than the size allows, which vkCreateImage doesn't accept
            const uint16_t maxLevels = static_cast<uint16_t>(std::log2(std::max(module.textures[i].width, module.textures[i].height)) + 1);
            module.textures[i].levels = std::min(module.textures[i].levels, maxLevels);

            textureMipLevels[module.textures[i].unique_name] = module.textures[i].levels;
            textureExtents[module.textures[i].unique_name]   = {module.textures[i].width, module.textures[i].height, 1};
            if (module.textures[i].semantic == "COLOR")
            {
                textureImageViewsUNORM[module.textures[i].unique_name] = inputImageViewsUNORM;
                renderImageViewsUNORM[module.textures[i].unique_name]  = inputImageViewsUNORM;

                textureImageViewsSRGB[module.textures[i].unique_name] = inputImageViewsSRGB;
                renderImageViewsSRGB[module.textures[i].unique_name]  = inputImageViewsSRGB;

                textureFormatsUNORM[module.textures[i].unique_name] = inputOutputFormatUNORM;
                textureFormatsSRGB[module.textures[i].unique_name]  = inputOutputFormatSRGB;
                continue;
            }
            if (module.textures[i].semantic == "DEPTH")
            {
                textureImageViewsUNORM[module.textures[i].unique_name] = inputImageViewsUNORM;
                renderImageViewsUNORM[module.textures[i].unique_name]  = inputImageViewsUNORM;

                textureImageViewsSRGB[module.textures[i].unique_name] = inputImageViewsSRGB;
                renderImageViewsSRGB[module.textures[i].unique_name]  = inputImageViewsSRGB;

                textureFormatsUNORM[module.textures[i].unique_name] = inputOutputFormatUNORM;
                textureFormatsSRGB[module.textures[i].unique_name]  = inputOutputFormatSRGB;
                continue;
            }
            VkExtent3D textureExtent = {module.textures[i].width, module.textures[i].height, 1};
            // TODO handle mip map levels correctly
            // TODO handle pooled textures better
            if (const auto source = std::find_if(
                    module.textures[i].annotations.begin(), module.textures[i].annotations.end(), [](const auto& a) { return a.name == "source"; });
                source == module.textures[i].annotations.end())
            {
                textureMemory.push_back(VK_NULL_HANDLE);
                std::vector<VkImage> images = createImages(pLogicalDevice,
                                                           1,
                                                           textureExtent,
                                                           convertReshadeFormat(module.textures[i].format),
                                                           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                                                               | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                                           textureMemory.back(),
                                                           module.textures[i].levels);

                textureImages[module.textures[i].unique_name] = images;
                std::vector<VkImageView> imageViewsUNORM =
                    std::vector<VkImageView>(inputImages.size(),
                                             createImageViews(pLogicalDevice,
                                                              convertToUNORM(convertReshadeFormat(module.textures[i].format)),
                                                              images,
                                                              VK_IMAGE_VIEW_TYPE_2D,
                                                              VK_IMAGE_ASPECT_COLOR_BIT,
                                                              module.textures[i].levels)[0]);

                std::vector<VkImageView> imageViewsSRGB =
                    std::vector<VkImageView>(inputImages.size(),
                                             createImageViews(pLogicalDevice,
                                                              convertToSRGB(convertReshadeFormat(module.textures[i].format)),
                                                              images,
                                                              VK_IMAGE_VIEW_TYPE_2D,
                                                              VK_IMAGE_ASPECT_COLOR_BIT,
                                                              module.textures[i].levels)[0]);

                textureImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                textureImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;

                if (module.textures[i].levels > 1)
                {

                    renderImageViewsUNORM[module.textures[i].unique_name] = std::vector<VkImageView>(
                        inputImages.size(),
                        createImageViews(pLogicalDevice, convertToUNORM(convertReshadeFormat(module.textures[i].format)), images)[0]);

                    renderImageViewsSRGB[module.textures[i].unique_name] = std::vector<VkImageView>(
                        inputImages.size(),
                        createImageViews(pLogicalDevice, convertToSRGB(convertReshadeFormat(module.textures[i].format)), images)[0]);
                }
                else
                {
                    renderImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                    renderImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;
                }

                textureFormatsUNORM[module.textures[i].unique_name] = convertToUNORM(convertReshadeFormat(module.textures[i].format));
                textureFormatsSRGB[module.textures[i].unique_name]  = convertToSRGB(convertReshadeFormat(module.textures[i].format));
                changeImageLayout(pLogicalDevice, images, module.textures[i].levels);
                continue;
            }
            else
            {
                textureMemory.push_back(VK_NULL_HANDLE);
                std::vector<VkImage> images =
                    createImages(pLogicalDevice,
                                 1,
                                 textureExtent,
                                 convertReshadeFormat(module.textures[i].format), // TODO search for format and save it
                                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                 textureMemory.back(),
                                 module.textures[i].levels);

                textureImages[module.textures[i].unique_name] = images;

                std::vector<VkImageView> imageViews = createImageViews(pLogicalDevice,
                                                                       convertToUNORM(convertReshadeFormat(module.textures[i].format)),
                                                                       images,
                                                                       VK_IMAGE_VIEW_TYPE_2D,
                                                                       VK_IMAGE_ASPECT_COLOR_BIT,
                                                                       module.textures[i].levels);

                std::vector<VkImageView> imageViewsUNORM = std::vector<VkImageView>(inputImages.size(), imageViews[0]);

                imageViews = createImageViews(pLogicalDevice,
                                              convertToSRGB(convertReshadeFormat(module.textures[i].format)),
                                              images,
                                              VK_IMAGE_VIEW_TYPE_2D,
                                              VK_IMAGE_ASPECT_COLOR_BIT,
                                              module.textures[i].levels);

                std::vector<VkImageView> imageViewsSRGB = std::vector<VkImageView>(inputImages.size(), imageViews[0]);

                textureImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                textureImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;

                renderImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                renderImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;

                textureFormatsUNORM[module.textures[i].unique_name] = convertToUNORM(convertReshadeFormat(module.textures[i].format));
                textureFormatsSRGB[module.textures[i].unique_name]  = convertToSRGB(convertReshadeFormat(module.textures[i].format));

                std::vector<stbi_uc> pixels = loadTextureFile(module.textures[i], source->value.string_data);
                uploadToImage(pLogicalDevice, images[0], textureExtent, pixels.size(), pixels.data(), module.textures[i].levels);
            }
        }

        for (size_t i = 0; i < module.samplers.size(); i++)
        {
            reshadefx::effect::sampler info = module.samplers[i];

            VkSampler sampler = createReshadeSampler(pLogicalDevice, info);

            samplers.push_back(sampler);

            imageViewVector.push_back(info.srgb ? textureImageViewsSRGB[info.texture_name] : textureImageViewsUNORM[info.texture_name]);
        }

        imageSamplerDescriptorSetLayout = createImageSamplerDescriptorSetLayout(pLogicalDevice, module.samplers.size());
        uniformDescriptorSetLayout      = createUniformBufferDescriptorSetLayout(pLogicalDevice);
        Logger::debug("created descriptorSetLayouts");

        VkDescriptorPoolSize imagePoolSize;
        imagePoolSize.type            = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        imagePoolSize.descriptorCount = inputImages.size() * module.samplers.size() * 3;

        VkDescriptorPoolSize bufferPoolSize;
        bufferPoolSize.type            = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bufferPoolSize.descriptorCount = 3;

        std::vector<VkDescriptorPoolSize> poolSizes = {bufferPoolSize};
        if (!module.samplers.empty())
            poolSizes.push_back(imagePoolSize);

        descriptorPool = createDescriptorPool(pLogicalDevice, poolSizes);
        Logger::debug("created descriptorPool");

        std::vector<VkDescriptorSetLayout> descriptorSetLayouts = {uniformDescriptorSetLayout, imageSamplerDescriptorSetLayout};

        pipelineLayout = createGraphicsPipelineLayout(pLogicalDevice, descriptorSetLayouts);

        Logger::debug("created Pipeline layout");

        Logger::debug("output writes: " + std::to_string(outputWrites));
        if (bufferSize)
        {
            bufferDescriptorSet = writeBufferDescriptorSet(pLogicalDevice, descriptorPool, uniformDescriptorSetLayout, stagingBuffer);
        }

        const auto createDescriptorSets = [&](const std::vector<VkImageView>& pictureViewsSRGB, const std::vector<VkImageView>& pictureViewsUNORM) {
            std::vector<std::vector<VkImageView>> imageViews = imageViewVector;
            std::replace(imageViews.begin(), imageViews.end(), inputImageViewsSRGB, pictureViewsSRGB);
            std::replace(imageViews.begin(), imageViews.end(), inputImageViewsUNORM, pictureViewsUNORM);
            return allocateAndWriteImageSamplerDescriptorSets(pLogicalDevice, descriptorPool, imageSamplerDescriptorSetLayout, samplers, imageViews);
        };
        inputDescriptorSets = createDescriptorSets(inputImageViewsSRGB, inputImageViewsUNORM);

        // count the back buffer writes
        for (auto& pass : passes)
        {
            if (pass.render_target_names[0] == "")
            {
                // Only passes with a render target have a viewport
                if (pass.viewport_width)
                    throw std::runtime_error("a pass sets RenderTarget1 or higher without RenderTarget0");
                outputWrites++;
            }
        }

        if (outputWrites == 0)
            throw std::runtime_error("the shader never draws to the screen");

        // if there is only one outputWrite, we can directly write to outputImages
        if (outputWrites > 1)
        {
            textureMemory.push_back(VK_NULL_HANDLE);
            backBufferImages = createImages(pLogicalDevice,
                                            inputImages.size(),
                                            {imageExtent.width, imageExtent.height, 1},
                                            format, // TODO search for format and save it
                                            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                                                | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                            textureMemory.back());

            backBufferImageViewsSRGB  = createImageViews(pLogicalDevice, inputOutputFormatSRGB, backBufferImages);
            backBufferImageViewsUNORM = createImageViews(pLogicalDevice, inputOutputFormatUNORM, backBufferImages);

            backBufferDescriptorSets = createDescriptorSets(backBufferImageViewsSRGB, backBufferImageViewsUNORM);
        }
        outputDescriptorSets = createDescriptorSets(outputImageViewsSRGB, outputImageViewsUNORM);

        Logger::debug("after writing ImageSamplerDescriptorSets");

        const Constants            constants          = getConstants(module, effectName, pEffectRegistry);
        const VkSpecializationInfo specializationInfo = {.mapEntryCount = static_cast<uint32_t>(constants.entries.size()),
                                                         .pMapEntries   = constants.entries.data(),
                                                         .dataSize      = constants.values.size() * sizeof(uint32_t),
                                                         .pData         = constants.values.data()};

        bool firstTimeStencilAccess = true; // Used to clear the sttencil attachment on the first time

        for (bool outputToBackBuffer = outputWrites % 2 == 0; auto& pass : passes)
        {
            firstTimeStencilAccess |= pass.startsTechnique;

            std::vector<VkAttachmentReference>               attachmentReferences;
            std::vector<VkAttachmentDescription>             attachmentDescriptions;
            std::vector<VkPipelineColorBlendAttachmentState> attachmentBlendStates;
            std::vector<std::vector<VkImageView>>            attachmentImageViews;
            std::vector<std::string>                         currentRenderTargets;

            for (int i = 0; i < 8; i++)
            {
                std::string target = pass.render_target_names[i];
                Logger::debug("render target:" + target);

                VkAttachmentDescription attachmentDescription;
                attachmentDescription.flags   = 0;
                attachmentDescription.format  = pass.srgb_write_enable ? textureFormatsSRGB[target] : textureFormatsUNORM[target];
                attachmentDescription.samples = VK_SAMPLE_COUNT_1_BIT;
                attachmentDescription.loadOp  = pass.clear_render_targets ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;

                attachmentDescription.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
                attachmentDescription.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                attachmentDescription.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                attachmentDescription.initialLayout  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                attachmentDescription.finalLayout    = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

                if (target == "" && i == 0)
                {
                    attachmentDescription.format = pass.srgb_write_enable ? inputOutputFormatSRGB : inputOutputFormatUNORM;
                }
                else if (target == "")
                {
                    break;
                }

                attachmentDescriptions.push_back(attachmentDescription);

                VkAttachmentReference attachmentReference;
                attachmentReference.attachment = i;
                attachmentReference.layout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

                attachmentReferences.push_back(attachmentReference);

                VkPipelineColorBlendAttachmentState colorBlendAttachment;
                colorBlendAttachment.blendEnable         = pass.blend_enable[i];
                colorBlendAttachment.srcColorBlendFactor = convertReshadeBlendFactor(pass.source_color_blend_factor[i]);
                colorBlendAttachment.dstColorBlendFactor = convertReshadeBlendFactor(pass.dest_color_blend_factor[i]);
                colorBlendAttachment.colorBlendOp        = convertReshadeBlendOp(pass.color_blend_op[i]);
                colorBlendAttachment.srcAlphaBlendFactor = convertReshadeBlendFactor(pass.source_alpha_blend_factor[i]);
                colorBlendAttachment.dstAlphaBlendFactor = convertReshadeBlendFactor(pass.dest_alpha_blend_factor[i]);
                colorBlendAttachment.alphaBlendOp        = convertReshadeBlendOp(pass.alpha_blend_op[i]);
                colorBlendAttachment.colorWriteMask      = pass.render_target_write_mask[i];

                attachmentBlendStates.push_back(colorBlendAttachment);

                attachmentImageViews.push_back(pass.srgb_write_enable ? renderImageViewsSRGB[target] : renderImageViewsUNORM[target]);
                if (target != "" && pass.generate_mipmaps)
                {
                    currentRenderTargets.push_back(target);
                }
            }

            renderTargets.push_back(currentRenderTargets);

            VkRect2D scissor;
            scissor.offset        = {0, 0};
            scissor.extent.width  = pass.viewport_width ? pass.viewport_width : imageExtent.width;
            scissor.extent.height = pass.viewport_height ? pass.viewport_height : imageExtent.height;

            Logger::debug(std::to_string(scissor.extent.width) + " x " + std::to_string(scissor.extent.height));

            VkViewport viewport;
            viewport.x        = 0.0f;
            viewport.y        = 0.0f;
            viewport.width    = static_cast<float>(scissor.extent.width);
            viewport.height   = static_cast<float>(scissor.extent.height);
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;

            uint32_t depthAttachmentCount = 0;

            if (scissor.extent.width == imageExtent.width && scissor.extent.height == imageExtent.height)
            {
                depthAttachmentCount = 1;

                attachmentImageViews.push_back(std::vector<VkImageView>(inputImages.size(), stencilImageView));

                VkAttachmentReference attachmentReference;
                attachmentReference.attachment = attachmentReferences.size();
                attachmentReference.layout     = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

                attachmentReferences.push_back(attachmentReference);

                VkAttachmentDescription attachmentDescription;
                attachmentDescription.flags          = 0;
                attachmentDescription.format         = stencilFormat;
                attachmentDescription.samples        = VK_SAMPLE_COUNT_1_BIT;
                attachmentDescription.loadOp         = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                attachmentDescription.storeOp        = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                attachmentDescription.stencilLoadOp  = firstTimeStencilAccess ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
                attachmentDescription.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
                attachmentDescription.initialLayout  = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
                attachmentDescription.finalLayout    = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

                firstTimeStencilAccess = false;

                attachmentDescriptions.push_back(attachmentDescription);
            }

            // renderpass

            VkSubpassDescription subpassDescription;
            subpassDescription.flags                   = 0;
            subpassDescription.pipelineBindPoint       = VK_PIPELINE_BIND_POINT_GRAPHICS;
            subpassDescription.inputAttachmentCount    = 0;
            subpassDescription.pInputAttachments       = nullptr;
            subpassDescription.colorAttachmentCount    = attachmentReferences.size() - depthAttachmentCount;
            subpassDescription.pColorAttachments       = attachmentReferences.data();
            subpassDescription.pResolveAttachments     = nullptr;
            subpassDescription.pDepthStencilAttachment = depthAttachmentCount ? &attachmentReferences.back() : nullptr;
            subpassDescription.preserveAttachmentCount = 0;
            subpassDescription.pPreserveAttachments    = nullptr;

            // Before this pass: wait for passes that sampled our render targets or drew to them
            VkSubpassDependency subpassDependencies[2] = {};
            subpassDependencies[0].srcSubpass          = VK_SUBPASS_EXTERNAL;
            subpassDependencies[0].dstSubpass          = 0;
            subpassDependencies[0].srcStageMask        = samplingStages | attachmentStages;
            subpassDependencies[0].dstStageMask        = attachmentStages;
            subpassDependencies[0].srcAccessMask       = attachmentWrites;
            subpassDependencies[0].dstAccessMask       = attachmentAccess;

            // After this pass: later passes can sample our render targets or draw to them again
            subpassDependencies[1].srcSubpass    = 0;
            subpassDependencies[1].dstSubpass    = VK_SUBPASS_EXTERNAL;
            subpassDependencies[1].srcStageMask  = attachmentStages;
            subpassDependencies[1].dstStageMask  = samplingStages | attachmentStages;
            subpassDependencies[1].srcAccessMask = attachmentWrites;
            subpassDependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | attachmentAccess;

            VkRenderPassCreateInfo renderPassCreateInfo;
            renderPassCreateInfo.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
            renderPassCreateInfo.pNext           = nullptr;
            renderPassCreateInfo.flags           = 0;
            renderPassCreateInfo.attachmentCount = attachmentDescriptions.size();
            renderPassCreateInfo.pAttachments    = attachmentDescriptions.data();
            renderPassCreateInfo.subpassCount    = 1;
            renderPassCreateInfo.pSubpasses      = &subpassDescription;
            renderPassCreateInfo.dependencyCount = 2;
            renderPassCreateInfo.pDependencies   = subpassDependencies;

            VkRenderPass renderPass;
            VkResult     result = pLogicalDevice->vkd.CreateRenderPass(pLogicalDevice->device, &renderPassCreateInfo, nullptr, &renderPass);
            throwIfFailed(result, "create a render pass");
            renderPasses.push_back(renderPass);

            VkRenderPassBeginInfo renderPassBeginInfo;
            renderPassBeginInfo.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            renderPassBeginInfo.pNext           = nullptr;
            renderPassBeginInfo.renderPass      = renderPass;
            renderPassBeginInfo.framebuffer     = VK_NULL_HANDLE; // changed at apply time
            renderPassBeginInfo.renderArea      = scissor;
            renderPassBeginInfo.clearValueCount = attachmentDescriptions.size();
            static const VkClearValue clearValues[9] = {}; // static because applyEffect still uses the pointer
            renderPassBeginInfo.pClearValues    = clearValues;

            renderPassBeginInfos.push_back(renderPassBeginInfo);

            // framebuffers

            if (pass.render_target_names[0] == "")
            {
                std::vector<VkImageView> backBufferImageViews = pass.srgb_write_enable ? backBufferImageViewsSRGB : backBufferImageViewsUNORM;
                std::vector<VkImageView> outputImageViews     = pass.srgb_write_enable ? outputImageViewsSRGB : outputImageViewsUNORM;
                framebuffers.push_back(createFramebuffers(
                    pLogicalDevice,
                    renderPass,
                    imageExtent,
                    {outputToBackBuffer ? backBufferImageViews : outputImageViews, std::vector<VkImageView>(inputImages.size(), stencilImageView)}));
                outputToBackBuffer = !outputToBackBuffer;
                switchSamplers.push_back(true);
                needsPicture.push_back(!pass.clear_render_targets && canSkipPixels(pass));
            }
            else
            {
                framebuffers.push_back(createFramebuffers(pLogicalDevice, renderPass, scissor.extent, attachmentImageViews));
                switchSamplers.push_back(false);
                needsPicture.push_back(false);
            }

            // pipeline

            VkPipelineShaderStageCreateInfo shaderStageCreateInfoVert;
            shaderStageCreateInfoVert.sType               = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            shaderStageCreateInfoVert.pNext               = nullptr;
            shaderStageCreateInfoVert.flags               = 0;
            shaderStageCreateInfoVert.stage               = VK_SHADER_STAGE_VERTEX_BIT;
            shaderStageCreateInfoVert.module              = shaderModules.at(pass.vs_entry_point);
            shaderStageCreateInfoVert.pName               = pass.vs_entry_point.c_str();
            shaderStageCreateInfoVert.pSpecializationInfo = &specializationInfo;

            VkPipelineShaderStageCreateInfo shaderStageCreateInfoFrag;
            shaderStageCreateInfoFrag.sType               = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            shaderStageCreateInfoFrag.pNext               = nullptr;
            shaderStageCreateInfoFrag.flags               = 0;
            shaderStageCreateInfoFrag.stage               = VK_SHADER_STAGE_FRAGMENT_BIT;
            shaderStageCreateInfoFrag.module              = pass.ps_entry_point.empty() ? VK_NULL_HANDLE : shaderModules.at(pass.ps_entry_point);
            shaderStageCreateInfoFrag.pName               = pass.ps_entry_point.c_str();
            shaderStageCreateInfoFrag.pSpecializationInfo = &specializationInfo;

            VkPipelineShaderStageCreateInfo shaderStages[] = {shaderStageCreateInfoVert, shaderStageCreateInfoFrag};

            VkPipelineVertexInputStateCreateInfo vertexInputCreateInfo;
            vertexInputCreateInfo.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
            vertexInputCreateInfo.pNext                           = nullptr;
            vertexInputCreateInfo.flags                           = 0;
            vertexInputCreateInfo.vertexBindingDescriptionCount   = 0;
            vertexInputCreateInfo.pVertexBindingDescriptions      = nullptr;
            vertexInputCreateInfo.vertexAttributeDescriptionCount = 0;
            vertexInputCreateInfo.pVertexAttributeDescriptions    = nullptr;

            VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

            switch (pass.topology)
            {
                case reshadefx::effect::primitive_topology::point_list: topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST; break;
                case reshadefx::effect::primitive_topology::line_list: topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; break;
                case reshadefx::effect::primitive_topology::line_strip: topology = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP; break;
                case reshadefx::effect::primitive_topology::triangle_list: topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
                case reshadefx::effect::primitive_topology::triangle_strip: topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; break;
                default: Logger::err("unsupported primitiv type" + convertToString((uint8_t) pass.topology)); break;
            }

            VkPipelineInputAssemblyStateCreateInfo inputAssemblyCreateInfo;
            inputAssemblyCreateInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
            inputAssemblyCreateInfo.pNext                  = nullptr;
            inputAssemblyCreateInfo.flags                  = 0;
            inputAssemblyCreateInfo.topology               = topology;
            inputAssemblyCreateInfo.primitiveRestartEnable = VK_FALSE;

            VkPipelineViewportStateCreateInfo viewportStateCreateInfo;
            viewportStateCreateInfo.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
            viewportStateCreateInfo.pNext         = nullptr;
            viewportStateCreateInfo.flags         = 0;
            viewportStateCreateInfo.viewportCount = 1;
            viewportStateCreateInfo.pViewports    = &viewport;
            viewportStateCreateInfo.scissorCount  = 1;
            viewportStateCreateInfo.pScissors     = &scissor;

            VkPipelineRasterizationStateCreateInfo rasterizationCreateInfo;
            rasterizationCreateInfo.sType                   = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
            rasterizationCreateInfo.pNext                   = nullptr;
            rasterizationCreateInfo.flags                   = 0;
            rasterizationCreateInfo.depthClampEnable        = VK_FALSE;
            rasterizationCreateInfo.rasterizerDiscardEnable = VK_FALSE;
            rasterizationCreateInfo.polygonMode             = VK_POLYGON_MODE_FILL;
            rasterizationCreateInfo.cullMode                = VK_CULL_MODE_NONE;
            rasterizationCreateInfo.frontFace               = VK_FRONT_FACE_COUNTER_CLOCKWISE;
            rasterizationCreateInfo.depthBiasEnable         = VK_FALSE;
            rasterizationCreateInfo.depthBiasConstantFactor = 0.0f;
            rasterizationCreateInfo.depthBiasClamp          = 0.0f;
            rasterizationCreateInfo.depthBiasSlopeFactor    = 0.0f;
            rasterizationCreateInfo.lineWidth               = 1.0f;

            VkPipelineMultisampleStateCreateInfo multisampleCreateInfo;
            multisampleCreateInfo.sType                 = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
            multisampleCreateInfo.pNext                 = nullptr;
            multisampleCreateInfo.flags                 = 0;
            multisampleCreateInfo.rasterizationSamples  = VK_SAMPLE_COUNT_1_BIT;
            multisampleCreateInfo.sampleShadingEnable   = VK_FALSE;
            multisampleCreateInfo.minSampleShading      = 1.0f;
            multisampleCreateInfo.pSampleMask           = nullptr;
            multisampleCreateInfo.alphaToCoverageEnable = VK_FALSE;
            multisampleCreateInfo.alphaToOneEnable      = VK_FALSE;

            VkPipelineColorBlendStateCreateInfo colorBlendCreateInfo;
            colorBlendCreateInfo.sType             = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
            colorBlendCreateInfo.pNext             = nullptr;
            colorBlendCreateInfo.flags             = 0;
            colorBlendCreateInfo.logicOpEnable     = VK_FALSE;
            colorBlendCreateInfo.logicOp           = VK_LOGIC_OP_NO_OP;
            colorBlendCreateInfo.attachmentCount   = attachmentBlendStates.size();
            colorBlendCreateInfo.pAttachments      = attachmentBlendStates.data();
            colorBlendCreateInfo.blendConstants[0] = 0.0f;
            colorBlendCreateInfo.blendConstants[1] = 0.0f;
            colorBlendCreateInfo.blendConstants[2] = 0.0f;
            colorBlendCreateInfo.blendConstants[3] = 0.0f;

            VkPipelineDynamicStateCreateInfo dynamicStateCreateInfo;
            dynamicStateCreateInfo.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
            dynamicStateCreateInfo.pNext             = nullptr;
            dynamicStateCreateInfo.flags             = 0;
            dynamicStateCreateInfo.dynamicStateCount = 0;
            dynamicStateCreateInfo.pDynamicStates    = nullptr;

            VkPipelineDepthStencilStateCreateInfo depthStencilStateCreateInfo = {};

            depthStencilStateCreateInfo.sType                 = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
            depthStencilStateCreateInfo.pNext                 = nullptr;
            depthStencilStateCreateInfo.depthTestEnable       = VK_FALSE;
            depthStencilStateCreateInfo.depthWriteEnable      = VK_FALSE;
            depthStencilStateCreateInfo.depthCompareOp        = VK_COMPARE_OP_ALWAYS;
            depthStencilStateCreateInfo.depthBoundsTestEnable = VK_FALSE;
            depthStencilStateCreateInfo.stencilTestEnable     = pass.stencil_enable;
            depthStencilStateCreateInfo.front.failOp          = convertReshadeStencilOp(pass.stencil_fail_op);
            depthStencilStateCreateInfo.front.passOp          = convertReshadeStencilOp(pass.stencil_pass_op);
            depthStencilStateCreateInfo.front.depthFailOp     = convertReshadeStencilOp(pass.stencil_depth_fail_op);
            depthStencilStateCreateInfo.front.compareOp       = convertReshadeCompareOp(pass.stencil_comparison_func);
            depthStencilStateCreateInfo.front.compareMask     = pass.stencil_read_mask;
            depthStencilStateCreateInfo.front.writeMask       = pass.stencil_write_mask;
            depthStencilStateCreateInfo.front.reference       = pass.stencil_reference_value;
            depthStencilStateCreateInfo.back                  = depthStencilStateCreateInfo.front;
            depthStencilStateCreateInfo.minDepthBounds        = 0.0f;
            depthStencilStateCreateInfo.maxDepthBounds        = 1.0f;

            VkGraphicsPipelineCreateInfo pipelineCreateInfo;
            pipelineCreateInfo.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
            pipelineCreateInfo.pNext               = nullptr;
            pipelineCreateInfo.flags               = 0;
            pipelineCreateInfo.stageCount          = pass.ps_entry_point.empty() ? 1 : 2;
            pipelineCreateInfo.pStages             = shaderStages;
            pipelineCreateInfo.pVertexInputState   = &vertexInputCreateInfo;
            pipelineCreateInfo.pInputAssemblyState = &inputAssemblyCreateInfo;
            pipelineCreateInfo.pTessellationState  = nullptr;
            pipelineCreateInfo.pViewportState      = &viewportStateCreateInfo;
            pipelineCreateInfo.pRasterizationState = &rasterizationCreateInfo;
            pipelineCreateInfo.pMultisampleState   = &multisampleCreateInfo;
            pipelineCreateInfo.pDepthStencilState  = &depthStencilStateCreateInfo;
            pipelineCreateInfo.pColorBlendState    = &colorBlendCreateInfo;
            pipelineCreateInfo.pDynamicState       = &dynamicStateCreateInfo;
            pipelineCreateInfo.layout              = pipelineLayout;
            pipelineCreateInfo.renderPass          = renderPass;
            pipelineCreateInfo.subpass             = 0;
            pipelineCreateInfo.basePipelineHandle  = VK_NULL_HANDLE;
            pipelineCreateInfo.basePipelineIndex   = -1;

            VkPipeline pipeline;
            result = pLogicalDevice->vkd.CreateGraphicsPipelines(pLogicalDevice->device, VK_NULL_HANDLE, 1, &pipelineCreateInfo, nullptr, &pipeline);
            throwIfFailed(result, "create the pipeline for " + pass.ps_entry_point);

            graphicsPipelines.push_back(pipeline);

            Logger::debug("vertex   entry: " + pass.vs_entry_point);
            Logger::debug("fragment entry: " + pass.ps_entry_point);
        }
        Logger::debug("finished creating Reshade effect");
    }

    void ReshadeEffect::updateEffect()
    {
        if (bufferSize)
        {
            void*    data;
            VkResult result = pLogicalDevice->vkd.MapMemory(pLogicalDevice->device, stagingBufferMemory, 0, bufferSize, 0, &data);
            ASSERT_VULKAN(result);
            if (result != VK_SUCCESS)
                return;
            for (auto& uniform : uniforms)
            {
                uniform->update(data);
            }
            pLogicalDevice->vkd.UnmapMemory(pLogicalDevice->device, stagingBufferMemory);
        }
    }

    void ReshadeEffect::useDepthImage(VkImageView depthImageView)
    {
        std::vector<std::string> depthTextureNames;

        for (auto& texture : module.textures)
        {
            if (texture.semantic == "DEPTH")
            {
                depthTextureNames.push_back(texture.unique_name);
            }
        }

        for (size_t i = 0; i < module.samplers.size(); i++)
        {
            reshadefx::effect::sampler info = module.samplers[i];
            for (auto& name : depthTextureNames)
            {
                if (info.texture_name == name)
                {
                    for (uint32_t j = 0; j < inputImages.size(); j++)
                    {
                        VkDescriptorImageInfo imageInfo;
                        imageInfo.sampler = samplers[i];
                        // Use a input image if there is no depth image to prevent a crash
                        imageInfo.imageView   = depthImageView ? depthImageView : inputImageViewsUNORM[j];
                        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

                        VkWriteDescriptorSet writeDescriptorSet = {};

                        writeDescriptorSet.sType            = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                        writeDescriptorSet.pNext            = nullptr;
                        writeDescriptorSet.dstSet           = inputDescriptorSets[j];
                        writeDescriptorSet.dstBinding       = i;
                        writeDescriptorSet.dstArrayElement  = 0;
                        writeDescriptorSet.descriptorCount  = 1;
                        writeDescriptorSet.descriptorType   = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                        writeDescriptorSet.pImageInfo       = &imageInfo;
                        writeDescriptorSet.pBufferInfo      = nullptr;
                        writeDescriptorSet.pTexelBufferView = nullptr;

                        pLogicalDevice->vkd.UpdateDescriptorSets(pLogicalDevice->device, 1, &writeDescriptorSet, 0, nullptr);
                        if (outputWrites > 1)
                        {
                            writeDescriptorSet.dstSet = backBufferDescriptorSets[j];
                            pLogicalDevice->vkd.UpdateDescriptorSets(pLogicalDevice->device, 1, &writeDescriptorSet, 0, nullptr);
                        }
                        writeDescriptorSet.dstSet = outputDescriptorSets[j];
                        pLogicalDevice->vkd.UpdateDescriptorSets(pLogicalDevice->device, 1, &writeDescriptorSet, 0, nullptr);
                    }
                    break;
                }
            }
        }
    }
    void ReshadeEffect::applyEffect(uint32_t imageIndex, VkCommandBuffer commandBuffer)
    {
        Logger::debug("applying ReshadeEffect to command buffer" + convertToString(commandBuffer));
        // Used to make the Image accessable by the shader
        VkImageMemoryBarrier memoryBarrier;
        memoryBarrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        memoryBarrier.pNext               = nullptr;
        memoryBarrier.srcAccessMask       = VK_ACCESS_MEMORY_WRITE_BIT;
        memoryBarrier.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
        memoryBarrier.oldLayout           = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        memoryBarrier.newLayout           = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        memoryBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        memoryBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        memoryBarrier.image               = inputImages[imageIndex];

        memoryBarrier.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        memoryBarrier.subresourceRange.baseMipLevel   = 0;
        memoryBarrier.subresourceRange.levelCount     = 1;
        memoryBarrier.subresourceRange.baseArrayLayer = 0;
        memoryBarrier.subresourceRange.layerCount     = 1;

        // Reverses the first Barrier
        VkImageMemoryBarrier secondBarrier;
        secondBarrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        secondBarrier.pNext               = nullptr;
        secondBarrier.srcAccessMask       = VK_ACCESS_SHADER_READ_BIT;
        secondBarrier.dstAccessMask       = 0;
        secondBarrier.oldLayout           = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        secondBarrier.newLayout           = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        secondBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        secondBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        secondBarrier.image               = inputImages[imageIndex];

        secondBarrier.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        secondBarrier.subresourceRange.baseMipLevel   = 0;
        secondBarrier.subresourceRange.levelCount     = 1;
        secondBarrier.subresourceRange.baseArrayLayer = 0;
        secondBarrier.subresourceRange.layerCount     = 1;

        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, samplingStages, 0, 0, nullptr, 0, nullptr, 1, &memoryBarrier);
        memoryBarrier.image     = outputImages[imageIndex];
        memoryBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        memoryBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        pLogicalDevice->vkd.CmdPipelineBarrier(
            commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, samplingStages, 0, 0, nullptr, 0, nullptr, 1, &memoryBarrier);
        if (outputWrites > 1)
        {
            memoryBarrier.image = backBufferImages[imageIndex];
            pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                                   VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                                   samplingStages,
                                                   0,
                                                   0,
                                                   nullptr,
                                                   0,
                                                   nullptr,
                                                   1,
                                                   &memoryBarrier);
        }

        // stencil image, the previous frame uses the same one
        memoryBarrier.image                       = stencilImage;
        memoryBarrier.srcAccessMask               = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        memoryBarrier.dstAccessMask               = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        memoryBarrier.oldLayout                   = VK_IMAGE_LAYOUT_UNDEFINED;
        memoryBarrier.newLayout                   = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        memoryBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT | VK_IMAGE_ASPECT_DEPTH_BIT;

        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               stencilStages,
                                               stencilStages,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               1,
                                               &memoryBarrier);

        Logger::debug("after the first pipeline barrier");

        // There are no descriptor sets if the shader doesn't sample anything
        auto bindSamplers = [&](const std::vector<VkDescriptorSet>& descriptorSets) {
            if (descriptorSets.empty())
                return;
            pLogicalDevice->vkd.CmdBindDescriptorSets(
                commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 1, 1, &(descriptorSets[imageIndex]), 0, nullptr);
        };
        bindSamplers(inputDescriptorSets);
        Logger::debug("after binding image sampler");

        if (bufferSize)
        {
            pLogicalDevice->vkd.CmdBindDescriptorSets(
                commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &bufferDescriptorSet, 0, nullptr);
            Logger::debug("after binding uniform buffer");
        }

        VkImage picture        = inputImages[imageIndex];
        bool    backBufferNext = outputWrites % 2 == 0;
        for (size_t i = 0; i < graphicsPipelines.size(); i++)
        {
            const std::vector<VkImage>& nextPictures = backBufferNext ? backBufferImages : outputImages;
            if (needsPicture[i])
                copyImage(pLogicalDevice, commandBuffer, picture, nextPictures[imageIndex], imageExtent, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

            renderPassBeginInfos[i].framebuffer = framebuffers[i][imageIndex];

            Logger::debug("before beginn renderpass");
            pLogicalDevice->vkd.CmdBeginRenderPass(commandBuffer, &renderPassBeginInfos[i], VK_SUBPASS_CONTENTS_INLINE);
            Logger::debug("after beginn renderpass");

            pLogicalDevice->vkd.CmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipelines[i]);
            Logger::debug("after bind pipeliene");

            pLogicalDevice->vkd.CmdDraw(commandBuffer, passes[i].num_vertices, 1, 0, 0);
            Logger::debug("after draw");

            pLogicalDevice->vkd.CmdEndRenderPass(commandBuffer);
            Logger::debug("after end renderpass");

            if (switchSamplers[i])
            {
                bindSamplers(backBufferNext ? backBufferDescriptorSets : outputDescriptorSets);
                picture        = nextPictures[imageIndex];
                backBufferNext = !backBufferNext;
            }

            for (auto& renderTarget : renderTargets[i])
            {
                generateMipMaps(
                    pLogicalDevice, commandBuffer, textureImages[renderTarget][0], textureExtents[renderTarget], textureMipLevels[renderTarget]);
            }
        }
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               samplingStages | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                               VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               1,
                                               &secondBarrier);
        secondBarrier.image         = outputImages[imageIndex];
        secondBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        pLogicalDevice->vkd.CmdPipelineBarrier(commandBuffer,
                                               samplingStages | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                               VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                               0,
                                               0,
                                               nullptr,
                                               0,
                                               nullptr,
                                               1,
                                               &secondBarrier);
        Logger::debug("after the second pipeline barrier");
    }

    ReshadeEffect::~ReshadeEffect()
    {
        Logger::debug("destroying ReshadeEffect" + convertToString(this));
        for (auto& pipeline : graphicsPipelines)
        {
            pLogicalDevice->vkd.DestroyPipeline(pLogicalDevice->device, pipeline, nullptr);
        }

        if (bufferSize)
        {
            pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, stagingBufferMemory, nullptr);
            pLogicalDevice->vkd.DestroyBuffer(pLogicalDevice->device, stagingBuffer, nullptr);
        }

        pLogicalDevice->vkd.DestroyPipelineLayout(pLogicalDevice->device, pipelineLayout, nullptr);
        for (auto& renderPass : renderPasses)
        {
            pLogicalDevice->vkd.DestroyRenderPass(pLogicalDevice->device, renderPass, nullptr);
        }

        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, imageSamplerDescriptorSetLayout, nullptr);
        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, uniformDescriptorSetLayout, nullptr);

        for (const auto& [entryPoint, shaderModule] : shaderModules)
            pLogicalDevice->vkd.DestroyShaderModule(pLogicalDevice->device, shaderModule, nullptr);

        pLogicalDevice->vkd.DestroyDescriptorPool(pLogicalDevice->device, descriptorPool, nullptr);
        for (auto& imageView : outputImageViewsSRGB)
        {
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, imageView, nullptr);
        }
        for (auto& imageView : outputImageViewsUNORM)
        {
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, imageView, nullptr);
        }

        for (auto& imageView : backBufferImageViewsSRGB)
        {
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, imageView, nullptr);
        }
        for (auto& imageView : backBufferImageViewsUNORM)
        {
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, imageView, nullptr);
        }

        for (auto& fbs : framebuffers)
        {
            for (auto& fb : fbs)
            {
                pLogicalDevice->vkd.DestroyFramebuffer(pLogicalDevice->device, fb, nullptr);
            }
        }

        // The input views are also in the maps below, but only if the shader samples the screen
        std::set<VkImageView> imageViewSet(inputImageViewsSRGB.begin(), inputImageViewsSRGB.end());
        imageViewSet.insert(inputImageViewsUNORM.begin(), inputImageViewsUNORM.end());

        for (auto& it : textureImageViewsSRGB)
        {
            for (auto imageView : it.second)
            {
                imageViewSet.insert(imageView);
            }
        }
        for (auto& it : textureImageViewsUNORM)
        {
            for (auto imageView : it.second)
            {
                imageViewSet.insert(imageView);
            }
        }

        for (auto& it : renderImageViewsSRGB)
        {
            for (auto imageView : it.second)
            {
                imageViewSet.insert(imageView);
            }
        }
        for (auto& it : renderImageViewsUNORM)
        {
            for (auto imageView : it.second)
            {
                imageViewSet.insert(imageView);
            }
        }

        for (auto imageView : imageViewSet)
        {
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, imageView, nullptr);
        }
        pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, stencilImageView, nullptr);

        for (auto& it : textureImages)
        {
            for (auto image : it.second)
            {
                pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, image, nullptr);
            }
        }

        for (auto& image : backBufferImages)
        {
            pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, image, nullptr);
        }

        pLogicalDevice->vkd.DestroyImage(pLogicalDevice->device, stencilImage, nullptr);

        for (auto& sampler : samplers)
        {
            pLogicalDevice->vkd.DestroySampler(pLogicalDevice->device, sampler, nullptr);
        }

        for (auto& memory : textureMemory)
        {
            pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, memory, nullptr);
        }
    }

    CompiledShader ReshadeEffect::compile() const
    {
        for (const auto& def : customPreprocessorDefs)
            Logger::debug("  custom macro: " + def.name + " = " + def.value);

        std::string shaderPath = effectPath;
        if (shaderPath.empty())
            shaderPath = pEffectRegistry->getEffectFilePath(effectName);
        if (shaderPath.empty())
            shaderPath = findShaderFile(effectName + ".fx");
        if (shaderPath.empty())
            throw std::runtime_error("couldn't find the shader file");

        const uint32_t colorDepth = inputOutputFormatUNORM == VK_FORMAT_A2R10G10B10_UNORM_PACK32 ? 10 : 8;
        CompiledShader shader     = compileShader(shaderPath, imageExtent, colorDepth, customPreprocessorDefs);
        if (!shader.warnings.empty())
            Logger::warn(shader.warnings);
        if (shader.codegen->module().techniques.empty())
            throw std::runtime_error("the shader has no technique");
        return shader;
    }

    void ReshadeEffect::createShaderModule(const reshadefx::codegen& codegen, const std::string& entryPoint)
    {
        // A pass that only changes the stencil buffer doesn't need a pixel shader
        if (entryPoint.empty() || shaderModules.contains(entryPoint))
            return;

        std::string code, text, errors;
        if (!codegen.assemble_code_for_entry_point(entryPoint, code, text, errors))
            throw std::runtime_error("couldn't get the code of " + entryPoint + "\n" + errors);

        std::vector<uint32_t> words(code.size() / sizeof(uint32_t));
        std::memcpy(words.data(), code.data(), code.size());

        VkShaderModuleCreateInfo shaderCreateInfo = {};
        shaderCreateInfo.sType                    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        shaderCreateInfo.codeSize                 = code.size();
        shaderCreateInfo.pCode                    = words.data();

        VkShaderModule shaderModule;
        VkResult       result = pLogicalDevice->vkd.CreateShaderModule(pLogicalDevice->device, &shaderCreateInfo, nullptr, &shaderModule);
        throwIfFailed(result, "create the shader module for " + entryPoint);
        shaderModules[entryPoint] = shaderModule;
        if (canDiscard(words))
            discardingShaders.insert(entryPoint);
    }

    bool ReshadeEffect::canSkipPixels(const Pass& pass) const
    {
        constexpr uint8_t ALL_CHANNELS = 0xF;

        const bool drawsTriangle = pass.num_vertices == 3 && pass.topology == reshadefx::effect::primitive_topology::triangle_list;
        const bool usesStencil   = pass.stencil_enable && pass.stencil_comparison_func != reshadefx::effect::stencil_func::always;
        return !drawsTriangle || usesStencil || pass.blend_enable[0] || pass.render_target_write_mask[0] != ALL_CHANNELS
               || pass.ps_entry_point.empty() || discardingShaders.contains(pass.ps_entry_point);
    }

    std::vector<ReshadeEffect::Pass> ReshadeEffect::getPasses() const
    {
        const std::vector<reshadefx::effect::technique> techniques = getSupportedTechniques(module);

        const auto* techniquesParam = dynamic_cast<const TechniquesParam*>(pEffectRegistry->getParameter(effectName, TechniquesParam::NAME));
        const auto  names           = techniquesParam ? techniquesParam->value : std::vector<std::string>{techniques[0].name};

        std::vector<Pass> runningPasses;
        for (const auto& name : names)
        {
            const auto technique = std::find_if(techniques.begin(), techniques.end(), [&name](const auto& technique) { return technique.name == name; });
            if (technique == techniques.end())
                continue;
            for (size_t i = 0; i < technique->passes.size(); i++)
                runningPasses.push_back({technique->passes[i], i == 0});
        }
        return runningPasses;
    }

    VkFormat ReshadeEffect::convertReshadeFormat(reshadefx::effect::texture_format texFormat)
    {
        switch (texFormat)
        {
            case reshadefx::effect::texture_format::r8: return VK_FORMAT_R8_UNORM;
            case reshadefx::effect::texture_format::r16: return VK_FORMAT_R16_UNORM;
            case reshadefx::effect::texture_format::r16f: return VK_FORMAT_R16_SFLOAT;
            case reshadefx::effect::texture_format::r32i: return VK_FORMAT_R32_SINT;
            case reshadefx::effect::texture_format::r32u: return VK_FORMAT_R32_UINT;
            case reshadefx::effect::texture_format::r32f: return VK_FORMAT_R32_SFLOAT;
            case reshadefx::effect::texture_format::rg8: return VK_FORMAT_R8G8_UNORM;
            case reshadefx::effect::texture_format::rg16: return VK_FORMAT_R16G16_UNORM;
            case reshadefx::effect::texture_format::rg16f: return VK_FORMAT_R16G16_SFLOAT;
            case reshadefx::effect::texture_format::rg32f: return VK_FORMAT_R32G32_SFLOAT;
            case reshadefx::effect::texture_format::rgba8: return VK_FORMAT_R8G8B8A8_UNORM;
            case reshadefx::effect::texture_format::rgba16: return VK_FORMAT_R16G16B16A16_UNORM;
            case reshadefx::effect::texture_format::rgba16f: return VK_FORMAT_R16G16B16A16_SFLOAT;
            case reshadefx::effect::texture_format::rgba32i: return VK_FORMAT_R32G32B32A32_SINT;
            case reshadefx::effect::texture_format::rgba32u: return VK_FORMAT_R32G32B32A32_UINT;
            case reshadefx::effect::texture_format::rgba32f: return VK_FORMAT_R32G32B32A32_SFLOAT;
            case reshadefx::effect::texture_format::rgb10a2: return VK_FORMAT_A2R10G10B10_UNORM_PACK32;
            case reshadefx::effect::texture_format::rg11b10f: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            default: throw std::runtime_error("the shader uses an unknown texture format");
        }
    }

    VkCompareOp ReshadeEffect::convertReshadeCompareOp(reshadefx::effect::stencil_func compareOp)
    {
        switch (compareOp)
        {
            case reshadefx::effect::stencil_func::never: return VK_COMPARE_OP_NEVER;
            case reshadefx::effect::stencil_func::less: return VK_COMPARE_OP_LESS;
            case reshadefx::effect::stencil_func::equal: return VK_COMPARE_OP_EQUAL;
            case reshadefx::effect::stencil_func::less_equal: return VK_COMPARE_OP_LESS_OR_EQUAL;
            case reshadefx::effect::stencil_func::greater: return VK_COMPARE_OP_GREATER;
            case reshadefx::effect::stencil_func::not_equal: return VK_COMPARE_OP_NOT_EQUAL;
            case reshadefx::effect::stencil_func::greater_equal: return VK_COMPARE_OP_GREATER_OR_EQUAL;
            case reshadefx::effect::stencil_func::always: return VK_COMPARE_OP_ALWAYS;
            default: return VK_COMPARE_OP_ALWAYS;
        }
    }

    VkStencilOp ReshadeEffect::convertReshadeStencilOp(reshadefx::effect::stencil_op stencilOp)
    {
        switch (stencilOp)
        {
            case reshadefx::effect::stencil_op::zero: return VK_STENCIL_OP_ZERO;
            case reshadefx::effect::stencil_op::keep: return VK_STENCIL_OP_KEEP;
            case reshadefx::effect::stencil_op::replace: return VK_STENCIL_OP_REPLACE;
            case reshadefx::effect::stencil_op::increment_saturate: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
            case reshadefx::effect::stencil_op::decrement_saturate: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
            case reshadefx::effect::stencil_op::invert: return VK_STENCIL_OP_INVERT;
            case reshadefx::effect::stencil_op::increment: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
            case reshadefx::effect::stencil_op::decrement: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
            default: return VK_STENCIL_OP_KEEP;
        }
    }

    VkBlendOp ReshadeEffect::convertReshadeBlendOp(reshadefx::effect::blend_op blendOp)
    {
        switch (blendOp)
        {
            case reshadefx::effect::blend_op::add: return VK_BLEND_OP_ADD;
            case reshadefx::effect::blend_op::subtract: return VK_BLEND_OP_SUBTRACT;
            case reshadefx::effect::blend_op::reverse_subtract: return VK_BLEND_OP_REVERSE_SUBTRACT;
            case reshadefx::effect::blend_op::min: return VK_BLEND_OP_MIN;
            case reshadefx::effect::blend_op::max: return VK_BLEND_OP_MAX;
            default: return VK_BLEND_OP_ADD;
        }
    }

    VkBlendFactor ReshadeEffect::convertReshadeBlendFactor(reshadefx::effect::blend_factor blendFactor)
    {
        switch (blendFactor)
        {
            case reshadefx::effect::blend_factor::zero: return VK_BLEND_FACTOR_ZERO;
            case reshadefx::effect::blend_factor::one: return VK_BLEND_FACTOR_ONE;
            case reshadefx::effect::blend_factor::source_color: return VK_BLEND_FACTOR_SRC_COLOR;
            case reshadefx::effect::blend_factor::source_alpha: return VK_BLEND_FACTOR_SRC_ALPHA;
            case reshadefx::effect::blend_factor::one_minus_source_color: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
            case reshadefx::effect::blend_factor::one_minus_source_alpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            case reshadefx::effect::blend_factor::dest_alpha: return VK_BLEND_FACTOR_DST_ALPHA;
            case reshadefx::effect::blend_factor::one_minus_dest_alpha: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
            case reshadefx::effect::blend_factor::dest_color: return VK_BLEND_FACTOR_DST_COLOR;
            case reshadefx::effect::blend_factor::one_minus_dest_color: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
            default: return VK_BLEND_FACTOR_ZERO;
        }
    }
} // namespace vkBasalt
