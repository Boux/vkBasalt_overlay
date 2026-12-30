#include "reshade_depth.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "reshade/spirv.hpp"

namespace vkBasalt
{
    namespace
    {
        constexpr size_t SPIRV_HEADER_WORDS = 5;

        struct Function
        {
            std::set<uint32_t> calledFunctions;
            std::set<uint32_t> usedVariables;
        };

        struct ShaderCode
        {
            std::map<uint32_t, Function>    functions;
            std::map<std::string, uint32_t> entryPoints;
        };

        ShaderCode readCode(const std::vector<uint32_t>& spirv)
        {
            ShaderCode code;
            uint32_t   currentFunction = 0;
            for (size_t i = SPIRV_HEADER_WORDS; i < spirv.size();)
            {
                const uint32_t* words     = &spirv[i];
                const uint32_t  wordCount = std::max(words[0] >> spv::WordCountShift, 1u);
                i += wordCount;
                switch (words[0] & spv::OpCodeMask)
                {
                    case spv::OpEntryPoint: code.entryPoints[reinterpret_cast<const char*>(words + 3)] = words[2]; break;
                    case spv::OpFunction: currentFunction = words[2]; break;
                    case spv::OpLoad: code.functions[currentFunction].usedVariables.insert(words[3]); break;
                    case spv::OpFunctionCall:
                        code.functions[currentFunction].calledFunctions.insert(words[3]);
                        code.functions[currentFunction].usedVariables.insert(words + 4, words + wordCount);
                        break;
                    default: break;
                }
            }
            return code;
        }

        std::set<uint32_t> findDepthSamplers(const reshadefx::module& module)
        {
            std::set<std::string> depthTextures;
            for (const auto& texture : module.textures)
                if (texture.semantic == "DEPTH")
                    depthTextures.insert(texture.unique_name);

            std::set<uint32_t> samplers;
            for (const auto& sampler : module.samplers)
                if (depthTextures.contains(sampler.texture_name))
                    samplers.insert(sampler.id);
            return samplers;
        }
    } // anonymous namespace

    bool readsDepth(const reshadefx::module& module, const reshadefx::technique_info& technique)
    {
        const std::set<uint32_t> depthSamplers = findDepthSamplers(module);
        if (depthSamplers.empty())
            return false;

        ShaderCode            code = readCode(module.spirv);
        std::vector<uint32_t> functions;
        for (const auto& pass : technique.passes)
        {
            functions.push_back(code.entryPoints[pass.vs_entry_point]);
            functions.push_back(code.entryPoints[pass.ps_entry_point]);
        }

        // SPIR-V doesn't allow recursion, but a function can be called from many places
        std::set<uint32_t> visited;
        while (!functions.empty())
        {
            const uint32_t id = functions.back();
            functions.pop_back();
            if (!visited.insert(id).second)
                continue;

            const Function& function = code.functions[id];
            functions.insert(functions.end(), function.calledFunctions.begin(), function.calledFunctions.end());
            for (uint32_t variable : function.usedVariables)
                if (depthSamplers.contains(variable))
                    return true;
        }
        return false;
    }

} // namespace vkBasalt
