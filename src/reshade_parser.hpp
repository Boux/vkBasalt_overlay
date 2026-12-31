#ifndef RESHADE_PARSER_HPP_INCLUDED
#define RESHADE_PARSER_HPP_INCLUDED

#include <string>
#include <vector>
#include <memory>

#include "effects/effect_config.hpp"
#include "effects/params/effect_param.hpp"
#include "config.hpp"
#include "vulkan_include.hpp"
#include "reshade/effect_codegen.hpp"

namespace vkBasalt
{
    // Result of testing a shader for compilation errors
    struct ShaderTestResult
    {
        std::string effectName;     // Effect name (filename without extension)
        std::string filePath;       // Full path to .fx file
        bool success = false;       // True if shader compiled without errors
        std::string errorMessage;   // Error message if failed
        std::vector<Technique> techniques;
    };

    struct CompiledShader
    {
        std::unique_ptr<reshadefx::codegen> codegen;
        std::string                         warnings;
    };

    // Throws if the shader has a mistake
    CompiledShader compileShader(const std::string& path, VkExtent2D imageExtent, uint32_t colorDepth, const std::vector<PreprocessorDefinition>& definitions);

    // Without the ones that need compute shaders. Throws if none of the others draws to the screen.
    std::vector<reshadefx::effect::technique> getSupportedTechniques(const reshadefx::effect::effect_module& module);

    // Parse a ReShade .fx file and extract its parameters without creating Vulkan resources.
    // effectName: display name for the effect (used in EffectParam.effectName)
    // effectPath: full path to the .fx file
    // pConfig: config for getting includePath and current param values
    // definitions: some shaders have more parameters if these are changed
    std::vector<std::unique_ptr<EffectParam>> parseReshadeEffect(
        const std::string& effectName,
        const std::string& effectPath,
        Config* pConfig,
        const std::vector<PreprocessorDefinition>& definitions = {});

    // Test a ReShade .fx shader for compilation errors without creating Vulkan resources.
    // Returns a ShaderTestResult with success status and any error messages.
    ShaderTestResult testShaderCompilation(
        const std::string& effectName,
        const std::string& effectPath,
        const std::vector<PreprocessorDefinition>& definitions = {});

    // Extract user-configurable preprocessor definitions from a ReShade shader.
    // These are macros used via #ifndef/#ifdef that aren't built-in (like __RESHADE__).
    // Returns empty vector for built-in effects or if no user macros are found.
    std::vector<PreprocessorDefinition> extractPreprocessorDefinitions(
        const std::string& effectName,
        const std::string& effectPath);

} // namespace vkBasalt

#endif // RESHADE_PARSER_HPP_INCLUDED
