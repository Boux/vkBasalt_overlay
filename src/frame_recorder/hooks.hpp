#ifndef FRAME_RECORDER_HOOKS_HPP_INCLUDED
#define FRAME_RECORDER_HOOKS_HPP_INCLUDED

#include "vulkan_include.hpp"

namespace vkBasalt
{
    // Returns null if the frame recorder is off or doesn't need this function
    PFN_vkVoidFunction findFrameRecorderHook(const char* name);
} // namespace vkBasalt

#endif // FRAME_RECORDER_HOOKS_HPP_INCLUDED
