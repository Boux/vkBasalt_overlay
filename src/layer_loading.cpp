#include "layer_loading.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "logger.hpp"

namespace vkBasalt
{
    namespace
    {
        // The loader always loads the layers in there, even without ENABLE_VKBASALT_OVERLAY
        bool isInInstanceLayers()
        {
            const char* layers = std::getenv("VK_INSTANCE_LAYERS");
            return layers && std::strstr(layers, VKBASALT_NAME);
        }
    } // namespace

    bool canLoad()
    {
        // The game in gamescope loads the layer too, and the effects would run twice
        return std::string_view(program_invocation_short_name) != "gamescope";
    }

    bool canLoadCompat()
    {
        // This has to work in gamescope, because it removes ENABLE_VKBASALT before it starts the game
        if (std::getenv("DISABLE_VKBASALT") || isInInstanceLayers())
            return false;

        Logger::warn("ENABLE_VKBASALT also loads the original vkBasalt if it's there, like in GE-Proton. Use ENABLE_VKBASALT_OVERLAY instead");
        return true;
    }
} // namespace vkBasalt
