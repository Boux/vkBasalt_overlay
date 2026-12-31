#ifndef DISCARD_SEARCH_HPP_INCLUDED
#define DISCARD_SEARCH_HPP_INCLUDED

#include <cstdint>
#include <vector>

namespace vkBasalt
{
    // If the entry point of this SPIR-V code can get to a discard.
    // ReShade's compiler keeps functions in the code that the entry point never calls, those don't count.
    bool canDiscard(const std::vector<uint32_t>& code);

} // namespace vkBasalt

#endif // DISCARD_SEARCH_HPP_INCLUDED
