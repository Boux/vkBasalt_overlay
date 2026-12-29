#pragma once

#define VKBASALT_NAME "VK_LAYER_VKBASALT_OVERLAY_post_processing"

namespace vkBasalt
{
    // Whether the loader should use the layer in this process, for each of the two files in config/meson.build
    bool canLoad();
    bool canLoadCompat();
} // namespace vkBasalt
