#ifndef SKIP_SEARCH_HPP_INCLUDED
#define SKIP_SEARCH_HPP_INCLUDED

#include <cstdint>
#include <vector>

namespace vkBasalt
{
    // Both look at the entry point of SPIR-V code. ReShade's compiler keeps functions in the code that the entry point never calls,
    // those don't count.

    // If a pixel shader can get to a discard
    bool canDiscard(const std::vector<uint32_t>& code);

    // If a vertex shader has a condition. Some shaders use one to move their triangle away, so that the pass draws nothing.
    bool hasCondition(const std::vector<uint32_t>& code);

} // namespace vkBasalt

#endif // SKIP_SEARCH_HPP_INCLUDED
