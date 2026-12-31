#include "discard_search.hpp"

#include <algorithm>
#include <iterator>
#include <unordered_map>

#include "reshade/spirv.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr size_t HEADER_SIZE = 5;

        struct Function
        {
            bool                  discards = false;
            std::vector<uint32_t> calls;
        };

        struct Module
        {
            uint32_t                               entryPoint = 0;
            std::unordered_map<uint32_t, Function> functions;
        };

        Module readModule(const std::vector<uint32_t>& code)
        {
            Module   module;
            uint32_t function = 0;
            for (size_t i = HEADER_SIZE; i < code.size(); i += code[i] >> spv::WordCountShift)
            {
                switch (code[i] & spv::OpCodeMask)
                {
                    case spv::OpEntryPoint: module.entryPoint = code[i + 2]; break;
                    case spv::OpFunction: function = code[i + 2]; break;
                    case spv::OpFunctionCall: module.functions[function].calls.push_back(code[i + 3]); break;
                    case spv::OpKill: module.functions[function].discards = true; break;
                    default: break;
                }
            }
            return module;
        }
    } // anonymous namespace

    bool canDiscard(const std::vector<uint32_t>& code)
    {
        Module                module    = readModule(code);
        std::vector<uint32_t> reachable = {module.entryPoint};
        for (size_t i = 0; i < reachable.size(); i++)
        {
            const Function& function = module.functions[reachable[i]];
            if (function.discards)
                return true;

            const auto isNew = [&reachable](uint32_t id) { return std::find(reachable.begin(), reachable.end(), id) == reachable.end(); };
            std::vector<uint32_t> newFunctions;
            std::copy_if(function.calls.begin(), function.calls.end(), std::back_inserter(newFunctions), isNew);
            reachable.insert(reachable.end(), newFunctions.begin(), newFunctions.end());
        }
        return false;
    }

} // namespace vkBasalt
