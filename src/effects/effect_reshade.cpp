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

#include <unistd.h>

#include "image_view.hpp"
#include "descriptor_set.hpp"
#include "buffer.hpp"
#include "graphics_pipeline.hpp"
#include "shader.hpp"
#include "sampler.hpp"
#include "image.hpp"
#include "format.hpp"
#include "lut_cube.hpp"
#include "effects/passes/reshade_conversions.hpp"
#include "effects/passes/stages.hpp"
#include "reshade/spirv.hpp"
#include "reshade_parser.hpp"
#include "shader_folders.hpp"
#include "skip_search.hpp"

#include "util.hpp"

#include "stb_image.h"
#include "stb_image_dds.h"
#include "stb_image_resize.h"

namespace vkBasalt
{
    namespace
    {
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

        std::string findTextureFile(const std::string& name, const std::string& shaderPath)
        {
            const std::vector<std::string> folders = getTextureFolders(shaderPath);
            for (const auto& texPath : folders)
            {
                const std::string path = texPath + "/" + name;
                if (access(path.c_str(), R_OK) == 0)
                    return path;
            }
            throw std::runtime_error("couldn't find texture " + name + " (searched "
                                     + std::to_string(folders.size()) + " directories)");
        }

        // Number of channels for the formats that .cube files can be loaded into, 0 for the others
        int getCubeChannels(reshadefx::effect::texture_format format)
        {
            switch (format)
            {
                case reshadefx::effect::texture_format::r32f: return 1;
                case reshadefx::effect::texture_format::rg32f: return 2;
                case reshadefx::effect::texture_format::rgba32f: return 4;
                default: return 0;
            }
        }

        std::string getSizeText(uint32_t width, uint32_t height, uint32_t depth)
        {
            return std::to_string(width) + "x" + std::to_string(height) + "x" + std::to_string(depth);
        }

        std::vector<stbi_uc> loadCubeFile(const reshadefx::effect::texture& texture, const std::string& name, const std::string& shaderPath)
        {
            const int channels = getCubeChannels(texture.format);
            if (channels == 0)
                throw std::runtime_error("texture " + name + " can't be loaded, only the formats R32F, RG32F and RGBA32F are supported for .cube files");

            const LutCube  lut(findTextureFile(name, shaderPath));
            const uint32_t size           = lut.size;
            const uint32_t heightAndDepth = lut.is3D ? size : 1;
            if (texture.depth != heightAndDepth || (lut.is3D && (texture.width != size || texture.height != size)))
                throw std::runtime_error(name + " has " + getSizeText(size, heightAndDepth, heightAndDepth) + " colors, but the shader needs "
                                         + getSizeText(texture.width, texture.height, texture.depth));

            // ReShade uses the domain for the colors in the file, although it's meant for the colors of the picture
            const size_t       colorCount = lut.colors.size() / 4;
            std::vector<float> values(colorCount * channels);
            for (size_t i = 0; i < values.size(); i++)
            {
                const size_t channel = i % channels;
                const float  value   = lut.colors[i / channels * 4 + channel];
                values[i]            = channel == 3 ? value : value * (lut.domainMax[channel] - lut.domainMin[channel]) + lut.domainMin[channel];
            }

            if (!lut.is3D && (texture.width != size || texture.height != 1))
            {
                std::vector<float> resizedValues(static_cast<size_t>(texture.width) * texture.height * channels);
                stbir_resize_float(values.data(), size, 1, 0, resizedValues.data(), texture.width, texture.height, 0, channels);
                values = resizedValues;
            }

            std::vector<stbi_uc> bytes(values.size() * sizeof(float));
            std::memcpy(bytes.data(), values.data(), bytes.size());
            return bytes;
        }

        // Loads an image file and converts it to the size and format of the texture
        std::vector<stbi_uc> loadTextureFile(const reshadefx::effect::texture& texture, const std::string& name, const std::string& shaderPath)
        {
            if (name.ends_with(".cube") || name.ends_with(".CUBE"))
                return loadCubeFile(texture, name, shaderPath);
            if (texture.depth > 1)
                throw std::runtime_error("texture " + name + " can't be loaded, only .cube files are supported for textures with three dimensions");

            const int channels = getFileChannels(texture.format);
            if (channels == 0)
                throw std::runtime_error("texture " + name + " can't be loaded, only the formats R8, RG8 and RGBA8 are supported for files");

            // With two channels stb_image returns grey and alpha instead of red and green
            const int loadedChannels = channels == 2 ? 4 : channels;

            FILE* file = fopen(findTextureFile(name, shaderPath).c_str(), "rb");
            if (!file)
                throw std::runtime_error("couldn't open texture " + name);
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

        // The textures that a pass draws to. There are none if it draws to the screen.
        std::vector<std::string> getTargetNames(const reshadefx::effect::pass& pass)
        {
            const auto& names = pass.render_target_names;
            return {std::begin(names), std::find(std::begin(names), std::end(names), "")};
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

        uint32_t getMaxImageSize(LogicalDevice* pLogicalDevice, VkImageType type)
        {
            VkPhysicalDeviceProperties properties;
            pLogicalDevice->vki.GetPhysicalDeviceProperties(pLogicalDevice->physicalDevice, &properties);
            switch (type)
            {
                case VK_IMAGE_TYPE_1D: return properties.limits.maxImageDimension1D;
                case VK_IMAGE_TYPE_3D: return properties.limits.maxImageDimension3D;
                default: return properties.limits.maxImageDimension2D;
            }
        }

        // They're the first instructions after the header, each with two words
        bool hasCapability(const std::vector<uint32_t>& code, spv::Capability capability)
        {
            constexpr uint32_t CAPABILITY_INSTRUCTION = 2 << spv::WordCountShift | spv::OpCapability;
            for (size_t i = 5; i + 1 < code.size() && code[i] == CAPABILITY_INSTRUCTION; i += 2)
                if (code[i + 1] == capability)
                    return true;
            return false;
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
        hasComputePasses            = std::any_of(passes.begin(), passes.end(), [](const Pass& pass) { return pass.usesCompute(); });
        hasTimeouts                 = std::any_of(passes.begin(), passes.end(), [](const Pass& pass) { return pass.canStop(); });
        if (hasComputePasses && !pLogicalDevice->supportsCompute)
            throw std::runtime_error("the graphics card can't run the compute shaders of this effect");
        for (const auto& pass : passes)
        {
            createShaderModule(*shader.codegen, pass.vs_entry_point);
            createShaderModule(*shader.codegen, pass.ps_entry_point);
            createShaderModule(*shader.codegen, pass.cs_entry_point);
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
            const VkImageType     imageType = convertReshadeImageType(module.textures[i].type);
            const VkImageViewType viewType  = convertReshadeImageViewType(module.textures[i].type);
            if (imageType != VK_IMAGE_TYPE_2D && !module.textures[i].semantic.empty())
                throw std::runtime_error("the picture and the depth of the game need a texture with two dimensions");

            const uint32_t longestSide = std::max({module.textures[i].width, module.textures[i].height, static_cast<uint32_t>(module.textures[i].depth)});
            if (longestSide > getMaxImageSize(pLogicalDevice, imageType))
                throw std::runtime_error(module.textures[i].unique_name + " is too large for the graphics card");

            // Shaders can ask for more levels than the size allows, which vkCreateImage doesn't accept
            const uint16_t maxLevels = static_cast<uint16_t>(std::log2(longestSide) + 1);
            module.textures[i].levels = std::min(module.textures[i].levels, maxLevels);

            textureMipLevels[module.textures[i].unique_name] = module.textures[i].levels;
            textureExtents[module.textures[i].unique_name]   = {module.textures[i].width, module.textures[i].height, module.textures[i].depth};
            textureViewTypes[module.textures[i].unique_name] = viewType;
            if (module.textures[i].storage_access && !module.textures[i].semantic.empty())
                throw std::runtime_error("a compute shader writes to the picture or the depth of the game, which ReShade doesn't allow");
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
            const bool isStorage = module.textures[i].storage_access;
            if (isStorage)
                storageTextures.insert(module.textures[i].unique_name);

            // Compute shaders can't write to sRGB formats, so ReShade doesn't use sRGB for these textures at all
            const VkFormat          unormFormat  = convertToUNORM(convertReshadeFormat(module.textures[i].format));
            const VkFormat          srgbFormat   = isStorage ? unormFormat : convertToSRGB(unormFormat);
            const VkImageUsageFlags storageUsage = isStorage ? VK_IMAGE_USAGE_STORAGE_BIT : 0;
            const VkImageLayout     layout       = getTextureLayout(module.textures[i].unique_name);
            if (isStorage && getSupportedFormat(pLogicalDevice, {unormFormat}, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) == VK_FORMAT_UNDEFINED)
                throw std::runtime_error("the graphics card can't use the format of " + module.textures[i].unique_name + " in compute shaders");

            // Passes can only draw to textures with two dimensions
            const VkImageUsageFlags targetUsage = imageType == VK_IMAGE_TYPE_2D ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0;

            VkExtent3D textureExtent = textureExtents[module.textures[i].unique_name];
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
                                                           VK_IMAGE_USAGE_SAMPLED_BIT | targetUsage | VK_IMAGE_USAGE_TRANSFER_DST_BIT
                                                               | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | storageUsage,
                                                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                                           textureMemory.back(),
                                                           module.textures[i].levels,
                                                           imageType);

                textureImages[module.textures[i].unique_name] = images;
                std::vector<VkImageView> imageViewsUNORM =
                    std::vector<VkImageView>(inputImages.size(),
                                             createImageViews(pLogicalDevice,
                                                              unormFormat,
                                                              images,
                                                              viewType,
                                                              VK_IMAGE_ASPECT_COLOR_BIT,
                                                              module.textures[i].levels)[0]);

                std::vector<VkImageView> imageViewsSRGB =
                    std::vector<VkImageView>(inputImages.size(),
                                             createImageViews(pLogicalDevice,
                                                              srgbFormat,
                                                              images,
                                                              viewType,
                                                              VK_IMAGE_ASPECT_COLOR_BIT,
                                                              module.textures[i].levels)[0]);

                textureImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                textureImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;

                if (module.textures[i].levels > 1)
                {

                    renderImageViewsUNORM[module.textures[i].unique_name] = std::vector<VkImageView>(
                        inputImages.size(),
                        createImageViews(pLogicalDevice, unormFormat, images, viewType)[0]);

                    renderImageViewsSRGB[module.textures[i].unique_name] = std::vector<VkImageView>(
                        inputImages.size(),
                        createImageViews(pLogicalDevice, srgbFormat, images, viewType)[0]);
                }
                else
                {
                    renderImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                    renderImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;
                }

                textureFormatsUNORM[module.textures[i].unique_name] = unormFormat;
                textureFormatsSRGB[module.textures[i].unique_name]  = srgbFormat;
                clearNewImages(pLogicalDevice, images, module.textures[i].levels, layout);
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
                                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | storageUsage,
                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                 textureMemory.back(),
                                 module.textures[i].levels,
                                 imageType);

                textureImages[module.textures[i].unique_name] = images;

                std::vector<VkImageView> imageViews = createImageViews(pLogicalDevice,
                                                                       unormFormat,
                                                                       images,
                                                                       viewType,
                                                                       VK_IMAGE_ASPECT_COLOR_BIT,
                                                                       module.textures[i].levels);

                std::vector<VkImageView> imageViewsUNORM = std::vector<VkImageView>(inputImages.size(), imageViews[0]);

                imageViews = createImageViews(pLogicalDevice,
                                              srgbFormat,
                                              images,
                                              viewType,
                                              VK_IMAGE_ASPECT_COLOR_BIT,
                                              module.textures[i].levels);

                std::vector<VkImageView> imageViewsSRGB = std::vector<VkImageView>(inputImages.size(), imageViews[0]);

                textureImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                textureImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;

                renderImageViewsUNORM[module.textures[i].unique_name] = imageViewsUNORM;
                renderImageViewsSRGB[module.textures[i].unique_name]  = imageViewsSRGB;

                textureFormatsUNORM[module.textures[i].unique_name] = unormFormat;
                textureFormatsSRGB[module.textures[i].unique_name]  = srgbFormat;

                std::vector<stbi_uc> pixels = loadTextureFile(module.textures[i], source->value.string_data, getShaderPath());
                uploadToImage(pLogicalDevice, images[0], textureExtent, pixels.size(), pixels.data(), module.textures[i].levels, layout);
            }
        }

        std::vector<VkImageLayout> samplerLayouts;
        for (size_t i = 0; i < module.samplers.size(); i++)
        {
            reshadefx::effect::sampler info = module.samplers[i];
            samplerLayouts.push_back(getTextureLayout(info.texture_name));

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

        const bool                        hasStorages = hasComputePasses && !module.storages.empty();
        std::vector<VkDescriptorPoolSize> poolSizes   = {bufferPoolSize};
        if (!module.samplers.empty())
            poolSizes.push_back(imagePoolSize);
        if (hasStorages)
            poolSizes.push_back({VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, static_cast<uint32_t>(module.storages.size())});

        descriptorPool = createDescriptorPool(pLogicalDevice, poolSizes);
        Logger::debug("created descriptorPool");

        std::vector<VkDescriptorSetLayout> descriptorSetLayouts = {uniformDescriptorSetLayout, imageSamplerDescriptorSetLayout};
        if (hasStorages)
        {
            createStorageDescriptorSet();
            descriptorSetLayouts.push_back(storageDescriptorSetLayout);
        }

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
            return allocateAndWriteImageSamplerDescriptorSets(
                pLogicalDevice, descriptorPool, imageSamplerDescriptorSetLayout, samplers, imageViews, samplerLayouts);
        };
        inputDescriptorSets = createDescriptorSets(inputImageViewsSRGB, inputImageViewsUNORM);

        // count the back buffer writes
        for (auto& pass : passes)
        {
            if (pass.drawsToScreen())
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
        const RenderTarget         stencil            = {.format = stencilFormat,
                                                         .views  = std::vector<VkImageView>(inputImages.size(), stencilImageView),
                                                         .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

        bool needsClearedStencil = true;
        for (bool toBackBuffer = outputWrites % 2 == 0; Pass& pass : passes)
        {
            needsClearedStencil |= pass.startsTechnique;
            if (pass.usesCompute())
            {
                std::vector<VkImage> writtenImages;
                for (const std::string& name : getWrittenTextures(pass))
                    writtenImages.push_back(textureImages.at(name)[0]);
                const ComputePassInfo info = {pass, writtenImages, shaderModules.at(pass.cs_entry_point), specializationInfo, pipelineLayout};
                pass.pCompute              = std::make_unique<ComputePass>(pLogicalDevice, info);
                continue;
            }

            const VkExtent2D extent = {pass.viewport_width ? pass.viewport_width : imageExtent.width,
                                       pass.viewport_height ? pass.viewport_height : imageExtent.height};

            const bool hasStencil = extent.width == imageExtent.width && extent.height == imageExtent.height;

            const GraphicsPassInfo info = {.pass           = pass,
                                           .extent         = extent,
                                           .targets        = getRenderTargets(pass, toBackBuffer),
                                           .stencil        = hasStencil ? std::optional(stencil) : std::nullopt,
                                           .clearsStencil  = needsClearedStencil,
                                           .vertexShader   = shaderModules.at(pass.vs_entry_point),
                                           .pixelShader    = pass.ps_entry_point.empty() ? VK_NULL_HANDLE : shaderModules.at(pass.ps_entry_point),
                                           .constants      = specializationInfo,
                                           .pipelineLayout = pipelineLayout};
            pass.pGraphics              = std::make_unique<GraphicsPass>(pLogicalDevice, info);
            pass.needsPicture           = pass.drawsToScreen() && !pass.clear_render_targets && canSkipPixels(pass);

            needsClearedStencil &= !hasStencil;
            toBackBuffer ^= pass.drawsToScreen();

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

    bool ReshadeEffect::stopTechniques()
    {
        if (!hasTimeouts)
            return false;

        const auto now = std::chrono::steady_clock::now();
        if (!firstFrame)
            firstFrame = now;

        const int64_t milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now - *firstFrame).count();
        bool          hasStopped   = false;
        for (Pass& pass : passes)
        {
            if (!pass.canStop() || milliseconds < pass.timeout)
                continue;

            pass.isStopped = true;
            // The images that the other passes take turns with stay the same, so this one still has to hand over the picture
            pass.needsPicture = pass.drawsToScreen();
            hasStopped        = true;
        }
        hasTimeouts = std::any_of(passes.begin(), passes.end(), [](const Pass& pass) { return pass.canStop(); });
        return hasStopped;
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

        std::vector<VkPipelineBindPoint> bindPoints = {VK_PIPELINE_BIND_POINT_GRAPHICS};
        if (hasComputePasses)
            bindPoints.push_back(VK_PIPELINE_BIND_POINT_COMPUTE);
        const auto bind = [&](uint32_t set, const VkDescriptorSet& descriptorSet) {
            for (VkPipelineBindPoint bindPoint : bindPoints)
                pLogicalDevice->vkd.CmdBindDescriptorSets(commandBuffer, bindPoint, pipelineLayout, set, 1, &descriptorSet, 0, nullptr);
        };

        // There are no descriptor sets if the shader doesn't sample anything
        auto bindSamplers = [&](const std::vector<VkDescriptorSet>& descriptorSets) {
            if (!descriptorSets.empty())
                bind(1, descriptorSets[imageIndex]);
        };
        bindSamplers(inputDescriptorSets);
        Logger::debug("after binding image sampler");

        if (bufferSize)
            bind(0, bufferDescriptorSet);
        if (storageDescriptorSet)
            bind(2, storageDescriptorSet);

        VkImage picture        = inputImages[imageIndex];
        bool    backBufferNext = outputWrites % 2 == 0;
        for (const Pass& pass : passes)
        {
            const std::vector<VkImage>& nextPictures = backBufferNext ? backBufferImages : outputImages;
            if (pass.needsPicture)
                copyImage(pLogicalDevice, commandBuffer, picture, nextPictures[imageIndex], imageExtent, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

            if (pass.usesCompute() && !pass.isStopped)
                pass.pCompute->record(commandBuffer);
            if (!pass.usesCompute() && !pass.isStopped)
                pass.pGraphics->record(commandBuffer, imageIndex);

            if (pass.drawsToScreen())
            {
                bindSamplers(backBufferNext ? backBufferDescriptorSets : outputDescriptorSets);
                picture        = nextPictures[imageIndex];
                backBufferNext = !backBufferNext;
            }

            if (!pass.generate_mipmaps || pass.isStopped)
                continue;
            for (const std::string& name : getWrittenTextures(pass))
                generateMipMaps(
                    pLogicalDevice, commandBuffer, textureImages[name][0], textureExtents[name], textureMipLevels[name], getTextureLayout(name));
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
        passes.clear();

        if (bufferSize)
        {
            pLogicalDevice->vkd.FreeMemory(pLogicalDevice->device, stagingBufferMemory, nullptr);
            pLogicalDevice->vkd.DestroyBuffer(pLogicalDevice->device, stagingBuffer, nullptr);
        }

        pLogicalDevice->vkd.DestroyPipelineLayout(pLogicalDevice->device, pipelineLayout, nullptr);

        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, imageSamplerDescriptorSetLayout, nullptr);
        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, uniformDescriptorSetLayout, nullptr);
        pLogicalDevice->vkd.DestroyDescriptorSetLayout(pLogicalDevice->device, storageDescriptorSetLayout, nullptr);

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
        for (VkImageView imageView : storageImageViews)
            pLogicalDevice->vkd.DestroyImageView(pLogicalDevice->device, imageView, nullptr);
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

    std::string ReshadeEffect::getShaderPath() const
    {
        std::string shaderPath = effectPath;
        if (shaderPath.empty())
            shaderPath = pEffectRegistry->getEffectFilePath(effectName);
        if (shaderPath.empty())
            shaderPath = findShaderFile(effectName + ".fx");
        if (shaderPath.empty())
            throw std::runtime_error("couldn't find the shader file");
        return shaderPath;
    }

    CompiledShader ReshadeEffect::compile() const
    {
        for (const auto& def : customPreprocessorDefs)
            Logger::debug("  custom macro: " + def.name + " = " + def.value);

        const uint32_t colorDepth = inputOutputFormatUNORM == VK_FORMAT_A2R10G10B10_UNORM_PACK32 ? 10 : 8;
        CompiledShader shader     = compileShader(getShaderPath(), imageExtent, colorDepth, customPreprocessorDefs);
        if (!shader.warnings.empty())
            Logger::warn(shader.warnings);
        if (shader.codegen->module().techniques.empty())
            throw std::runtime_error("the shader has no technique");
        return shader;
    }

    void ReshadeEffect::createShaderModule(const reshadefx::codegen& codegen, const std::string& entryPoint)
    {
        // Passes have either a compute shader or the others, and don't need a pixel shader if they only change the stencil buffer
        if (entryPoint.empty() || shaderModules.contains(entryPoint))
            return;

        std::string code, text, errors;
        if (!codegen.assemble_code_for_entry_point(entryPoint, code, text, errors))
            throw std::runtime_error("couldn't get the code of " + entryPoint + "\n" + errors);

        std::vector<uint32_t> words(code.size() / sizeof(uint32_t));
        std::memcpy(words.data(), code.data(), code.size());

        if (hasComputePasses && !pLogicalDevice->supportsStorageWithoutFormat && hasCapability(words, spv::CapabilityStorageImageReadWithoutFormat))
            throw std::runtime_error("the graphics card can't run the compute shaders of this effect");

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
        if (hasCondition(words))
            conditionalShaders.insert(entryPoint);
    }

    bool ReshadeEffect::canSkipPixels(const Pass& pass) const
    {
        constexpr uint8_t ALL_CHANNELS = 0xF;

        const bool drawsTriangle = pass.num_vertices == 3 && pass.topology == reshadefx::effect::primitive_topology::triangle_list;
        const bool usesStencil   = pass.stencil_enable && pass.stencil_comparison_func != reshadefx::effect::stencil_func::always;
        return !drawsTriangle || usesStencil || pass.blend_enable[0] || pass.render_target_write_mask[0] != ALL_CHANNELS
               || pass.ps_entry_point.empty() || discardingShaders.contains(pass.ps_entry_point) || conditionalShaders.contains(pass.vs_entry_point);
    }

    std::vector<ReshadeEffect::Pass> ReshadeEffect::getPasses() const
    {
        const std::vector<reshadefx::effect::technique>& techniques = module.techniques;

        const auto* techniquesParam = dynamic_cast<const TechniquesParam*>(pEffectRegistry->getParameter(effectName, TechniquesParam::NAME));
        const auto  names           = techniquesParam ? techniquesParam->value : std::vector<std::string>{techniques[0].name};

        std::vector<Pass> runningPasses;
        for (const auto& name : names)
        {
            const auto technique = std::find_if(techniques.begin(), techniques.end(), [&name](const auto& technique) { return technique.name == name; });
            if (technique == techniques.end())
                continue;
            const int timeout = getTimeout(*technique);
            for (size_t i = 0; i < technique->passes.size(); i++)
                runningPasses.push_back({technique->passes[i], i == 0, timeout});
        }
        return runningPasses;
    }

    std::vector<RenderTarget> ReshadeEffect::getRenderTargets(const Pass& pass, bool toBackBuffer) const
    {
        constexpr VkImageLayout screenLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        if (pass.drawsToScreen() && pass.srgb_write_enable)
            return {{inputOutputFormatSRGB, toBackBuffer ? backBufferImageViewsSRGB : outputImageViewsSRGB, screenLayout}};
        if (pass.drawsToScreen())
            return {{inputOutputFormatUNORM, toBackBuffer ? backBufferImageViewsUNORM : outputImageViewsUNORM, screenLayout}};

        const auto& formats = pass.srgb_write_enable ? textureFormatsSRGB : textureFormatsUNORM;
        const auto& views   = pass.srgb_write_enable ? renderImageViewsSRGB : renderImageViewsUNORM;

        std::vector<RenderTarget> targets;
        for (const std::string& name : getTargetNames(pass))
            targets.push_back({formats.at(name), views.at(name), getTextureLayout(name)});
        return targets;
    }

    // Changing the layout around each compute pass would cost another wait
    VkImageLayout ReshadeEffect::getTextureLayout(const std::string& name) const
    {
        return storageTextures.contains(name) ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    std::vector<std::string> ReshadeEffect::getWrittenTextures(const Pass& pass) const
    {
        if (!pass.usesCompute())
            return getTargetNames(pass);

        std::set<std::string> names;
        for (const auto& binding : pass.storage_bindings)
            names.insert(module.storages[binding.index].texture_name);
        return {names.begin(), names.end()};
    }

    void ReshadeEffect::createStorageDescriptorSet()
    {
        for (const auto& storage : module.storages)
        {
            if (storage.level >= textureMipLevels.at(storage.texture_name))
                throw std::runtime_error("a compute shader writes to a mip level of " + storage.texture_name + " that doesn't exist");

            const VkFormat              format   = textureFormatsUNORM.at(storage.texture_name);
            const std::vector<VkImage>& images   = textureImages.at(storage.texture_name);
            const VkImageViewType       viewType = textureViewTypes.at(storage.texture_name);
            storageImageViews.push_back(createImageViews(pLogicalDevice, format, images, viewType, VK_IMAGE_ASPECT_COLOR_BIT, 1, storage.level)[0]);
        }
        storageDescriptorSetLayout = createStorageImageDescriptorSetLayout(pLogicalDevice, storageImageViews.size());
        storageDescriptorSet       = writeStorageImageDescriptorSet(pLogicalDevice, descriptorPool, storageDescriptorSetLayout, storageImageViews);
    }
} // namespace vkBasalt
