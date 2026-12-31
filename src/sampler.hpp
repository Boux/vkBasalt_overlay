#ifndef SAMPLER_HPP_INCLUDED
#define SAMPLER_HPP_INCLUDED
#include <vector>
#include <fstream>
#include <string>
#include <iostream>
#include <vector>
#include <memory>

#include "vulkan_include.hpp"

#include "logical_device.hpp"

#include "reshade/effect_module.hpp"
namespace vkBasalt
{
    VkSampler createSampler(LogicalDevice* pLogicalDevice);

    VkSampler createReshadeSampler(LogicalDevice* pLogicalDevice, const reshadefx::effect::sampler& samplerInfo);

    VkSamplerAddressMode convertReshadeAddressMode(const reshadefx::effect::texture_address_mode& addressMode);

    void
    convertReshadeFilter(const reshadefx::effect::filter_mode& textureFilter, VkFilter& minFilter, VkFilter& magFilter, VkSamplerMipmapMode& mipmapMode);
} // namespace vkBasalt

#endif // SAMPLER_HPP_INCLUDED
