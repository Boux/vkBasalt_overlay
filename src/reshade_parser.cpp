#include "reshade_parser.hpp"

#include <algorithm>
#include <filesystem>
#include <set>
#include <stdexcept>

#include "reshade/effect_parser.hpp"
#include "reshade/effect_preprocessor.hpp"

#include "logger.hpp"
#include "config_serializer.hpp"

namespace vkBasalt
{
    namespace
    {
        // Helper to find annotation by name
        template<typename T>
        auto findAnnotation(const T& annotations, const std::string& name)
        {
            return std::find_if(annotations.begin(), annotations.end(),
                [&name](const auto& a) { return a.name == name; });
        }

        // Helper to check if annotation exists
        template<typename T>
        bool hasAnnotation(const T& annotations, const std::string& name)
        {
            return findAnnotation(annotations, name) != annotations.end();
        }

        // Helper to get float value from annotation (handles int->float conversion)
        template<typename T>
        float getAnnotationFloat(const T& annotation)
        {
            return annotation.type.is_floating_point()
                ? annotation.value.as_float[0]
                : static_cast<float>(annotation.value.as_int[0]);
        }

        // Helper to get int value from annotation (handles float->int conversion)
        template<typename T>
        int getAnnotationInt(const T& annotation)
        {
            return annotation.type.is_integral()
                ? annotation.value.as_int[0]
                : static_cast<int>(annotation.value.as_float[0]);
        }

        // Parse null-separated string into vector
        std::vector<std::string> parseNullSeparatedString(const std::string& str)
        {
            std::vector<std::string> items;
            size_t start = 0;

            for (size_t i = 0; i <= str.size(); i++)
            {
                bool atEnd = (i == str.size() || str[i] == '\0');
                if (!atEnd)
                    continue;

                if (i > start)
                    items.push_back(str.substr(start, i - start));
                start = i + 1;
            }

            return items;
        }

        void applyFloatRange(FloatParam& p, const auto& annotations)
        {
            auto minIt = findAnnotation(annotations, "ui_min");
            auto maxIt = findAnnotation(annotations, "ui_max");

            if (minIt != annotations.end())
                p.minValue = getAnnotationFloat(*minIt);
            if (maxIt != annotations.end())
                p.maxValue = getAnnotationFloat(*maxIt);
        }

        void applyIntRange(IntParam& p, const auto& annotations)
        {
            auto minIt = findAnnotation(annotations, "ui_min");
            auto maxIt = findAnnotation(annotations, "ui_max");

            if (minIt != annotations.end())
                p.minValue = getAnnotationInt(*minIt);
            if (maxIt != annotations.end())
                p.maxValue = getAnnotationInt(*maxIt);
        }

        std::unique_ptr<EffectParam> convertSpecConstant(
            const reshadefx::effect::uniform& spec,
            const std::string& effectName,
            Config* pConfig)
        {
            // There are no controls for these, they keep the values from the shader
            if (spec.type.is_array() || spec.type.is_matrix() || (spec.type.is_boolean() && spec.type.rows > 1))
                return nullptr;

            // Label (common to all types)
            auto labelIt = findAnnotation(spec.annotations, "ui_label");
            std::string label = (labelIt != spec.annotations.end()) ? labelIt->value.string_data : spec.name;

            // Tooltip (common to all types)
            auto tooltipIt = findAnnotation(spec.annotations, "ui_tooltip");
            std::string tooltip = (tooltipIt != spec.annotations.end()) ? tooltipIt->value.string_data : "";

            // UI type (common to all types)
            auto typeIt = findAnnotation(spec.annotations, "ui_type");
            std::string uiType = (typeIt != spec.annotations.end()) ? typeIt->value.string_data : "";

            // Helper lambda to populate float vector parameters
            auto populateFloatVector = [&](FloatVecParam& p, uint32_t componentCount) {
                p.effectName = effectName;
                p.name = spec.name;
                p.label = label;
                p.tooltip = tooltip;
                p.uiType = uiType;
                p.componentCount = componentCount;

                auto minIt = findAnnotation(spec.annotations, "ui_min");
                auto maxIt = findAnnotation(spec.annotations, "ui_max");
                for (uint32_t c = 0; c < componentCount; c++)
                {
                    std::string suffix = "[" + std::to_string(c) + "]";
                    p.defaultValue[c] = spec.initializer_value.as_float[c];
                    p.value[c] = pConfig->getInstanceOption<float>(effectName, spec.name + suffix, p.defaultValue[c]);
                    if (minIt != spec.annotations.end())
                        p.minValue[c] = getAnnotationFloat(*minIt);
                    if (maxIt != spec.annotations.end())
                        p.maxValue[c] = getAnnotationFloat(*maxIt);
                }

                auto stepIt = findAnnotation(spec.annotations, "ui_step");
                if (stepIt != spec.annotations.end())
                    p.step = getAnnotationFloat(*stepIt);
            };

            // Helper lambda to populate int vector parameters
            auto populateIntVector = [&](IntVecParam& p, uint32_t componentCount) {
                p.effectName = effectName;
                p.name = spec.name;
                p.label = label;
                p.tooltip = tooltip;
                p.uiType = uiType;
                p.componentCount = componentCount;

                auto minIt = findAnnotation(spec.annotations, "ui_min");
                auto maxIt = findAnnotation(spec.annotations, "ui_max");
                for (uint32_t c = 0; c < componentCount; c++)
                {
                    std::string suffix = "[" + std::to_string(c) + "]";
                    p.defaultValue[c] = spec.initializer_value.as_int[c];
                    p.value[c] = pConfig->getInstanceOption<int32_t>(effectName, spec.name + suffix, p.defaultValue[c]);
                    if (minIt != spec.annotations.end())
                        p.minValue[c] = getAnnotationInt(*minIt);
                    if (maxIt != spec.annotations.end())
                        p.maxValue[c] = getAnnotationInt(*maxIt);
                }

                auto stepIt = findAnnotation(spec.annotations, "ui_step");
                if (stepIt != spec.annotations.end())
                    p.step = getAnnotationFloat(*stepIt);
            };

            // Helper lambda to populate uint vector parameters
            auto populateUintVector = [&](UintVecParam& p, uint32_t componentCount) {
                p.effectName = effectName;
                p.name = spec.name;
                p.label = label;
                p.tooltip = tooltip;
                p.uiType = uiType;
                p.componentCount = componentCount;

                auto minIt = findAnnotation(spec.annotations, "ui_min");
                auto maxIt = findAnnotation(spec.annotations, "ui_max");
                for (uint32_t c = 0; c < componentCount; c++)
                {
                    std::string suffix = "[" + std::to_string(c) + "]";
                    p.defaultValue[c] = spec.initializer_value.as_uint[c];
                    p.value[c] = pConfig->getInstanceOption<uint32_t>(effectName, spec.name + suffix, p.defaultValue[c]);
                    if (minIt != spec.annotations.end())
                        p.minValue[c] = static_cast<uint32_t>(getAnnotationInt(*minIt));
                    if (maxIt != spec.annotations.end())
                        p.maxValue[c] = static_cast<uint32_t>(getAnnotationInt(*maxIt));
                }

                auto stepIt = findAnnotation(spec.annotations, "ui_step");
                if (stepIt != spec.annotations.end())
                    p.step = getAnnotationFloat(*stepIt);
            };

            // Create appropriate subclass based on spec type
            if (spec.type.is_floating_point() && spec.type.rows >= 2 && spec.type.rows <= 4)
            {
                // float2/float3/float4 vector types
                auto p = std::make_unique<FloatVecParam>();
                populateFloatVector(*p, spec.type.rows);
                return p;
            }
            else if (spec.type.is_floating_point() && spec.type.rows == 1)
            {
                // scalar float
                auto p = std::make_unique<FloatParam>();
                p->effectName = effectName;
                p->name = spec.name;
                p->label = label;
                p->tooltip = tooltip;
                p->uiType = uiType;
                p->defaultValue = spec.initializer_value.as_float[0];
                p->value = pConfig->getInstanceOption<float>(effectName, spec.name, p->defaultValue);
                applyFloatRange(*p, spec.annotations);

                auto stepIt = findAnnotation(spec.annotations, "ui_step");
                if (stepIt != spec.annotations.end())
                    p->step = getAnnotationFloat(*stepIt);

                return p;
            }
            else if (spec.type.is_boolean())
            {
                auto p = std::make_unique<BoolParam>();
                p->effectName = effectName;
                p->name = spec.name;
                p->label = label;
                p->tooltip = tooltip;
                p->uiType = uiType;
                p->defaultValue = (spec.initializer_value.as_uint[0] != 0);
                p->value = pConfig->getInstanceOption<bool>(effectName, spec.name, p->defaultValue);
                return p;
            }
            else if (spec.type.is_integral() && spec.type.is_signed() && spec.type.rows >= 2 && spec.type.rows <= 4)
            {
                // int2/int3/int4 vector types
                auto p = std::make_unique<IntVecParam>();
                populateIntVector(*p, spec.type.rows);
                return p;
            }
            else if (spec.type.is_integral() && spec.type.is_signed() && spec.type.rows == 1)
            {
                // Scalar signed int
                auto p = std::make_unique<IntParam>();
                p->effectName = effectName;
                p->name = spec.name;
                p->label = label;
                p->tooltip = tooltip;
                p->uiType = uiType;
                p->defaultValue = spec.initializer_value.as_int[0];
                p->value = pConfig->getInstanceOption<int32_t>(effectName, spec.name, p->defaultValue);
                applyIntRange(*p, spec.annotations);

                auto stepIt = findAnnotation(spec.annotations, "ui_step");
                if (stepIt != spec.annotations.end())
                    p->step = getAnnotationFloat(*stepIt);

                auto itemsIt = findAnnotation(spec.annotations, "ui_items");
                if (itemsIt != spec.annotations.end())
                    p->items = parseNullSeparatedString(itemsIt->value.string_data);

                return p;
            }
            else if (spec.type.is_integral() && !spec.type.is_signed() && spec.type.rows >= 2 && spec.type.rows <= 4)
            {
                // uint2/uint3/uint4 vector types
                auto p = std::make_unique<UintVecParam>();
                populateUintVector(*p, spec.type.rows);
                return p;
            }
            else if (spec.type.is_integral() && !spec.type.is_signed() && spec.type.rows == 1)
            {
                // Scalar unsigned int
                auto p = std::make_unique<UintParam>();
                p->effectName = effectName;
                p->name = spec.name;
                p->label = label;
                p->tooltip = tooltip;
                p->uiType = uiType;
                p->defaultValue = spec.initializer_value.as_uint[0];
                p->value = pConfig->getInstanceOption<uint32_t>(effectName, spec.name, p->defaultValue);

                auto minIt = findAnnotation(spec.annotations, "ui_min");
                auto maxIt = findAnnotation(spec.annotations, "ui_max");
                if (minIt != spec.annotations.end())
                    p->minValue = static_cast<uint32_t>(getAnnotationInt(*minIt));
                if (maxIt != spec.annotations.end())
                    p->maxValue = static_cast<uint32_t>(getAnnotationInt(*maxIt));

                auto stepIt = findAnnotation(spec.annotations, "ui_step");
                if (stepIt != spec.annotations.end())
                    p->step = getAnnotationFloat(*stepIt);

                return p;
            }

            return nullptr;
        }

        bool shouldSkipSpecConstant(const reshadefx::effect::uniform& spec)
        {
            if (spec.name.empty())
                return true;
            if (hasAnnotation(spec.annotations, "source"))
                return true;
            return false;
        }

        // For everything that doesn't depend on the size of the game's window
        constexpr VkExtent2D ANY_EXTENT      = {1920, 1080};
        constexpr uint32_t   ANY_COLOR_DEPTH = 8;

        // ReShade adds these too, for shaders that were made for older versions
        const std::string RENAMED_FUNCTIONS = R"(
#define tex2Doffset(s, coords, offset) tex2D(s, coords, offset)
#define tex2Dlodoffset(s, coords, offset) tex2Dlod(s, coords, offset)
#define tex2Dgather(s, coords, channel) tex2Dgather##channel(s, coords)
#define tex2Dgatheroffset(s, coords, offset, channel) tex2Dgather##channel(s, coords, offset)
#define tex2Dgather0 tex2DgatherR
#define tex2Dgather1 tex2DgatherG
#define tex2Dgather2 tex2DgatherB
#define tex2Dgather3 tex2DgatherA
#define tex2DgatherRoffset(s, coords, offset) tex2DgatherR(s, coords, offset)
#define tex2DgatherGoffset(s, coords, offset) tex2DgatherG(s, coords, offset)
#define tex2DgatherBoffset(s, coords, offset) tex2DgatherB(s, coords, offset)
#define tex2DgatherAoffset(s, coords, offset) tex2DgatherA(s, coords, offset)
)";
    } // anonymous namespace

    // Adds the macros of ReShade, the user's preprocessor definitions and the shader folders
    static void setupPreprocessor(
        reshadefx::preprocessor& preprocessor,
        VkExtent2D imageExtent,
        uint32_t colorDepth,
        const std::vector<PreprocessorDefinition>& definitions)
    {
        // Has to be the version of src/reshade (6.9.1): shaders use newer functions if this number is higher
        preprocessor.add_macro_definition("__RESHADE__", "60901");
        preprocessor.add_macro_definition("__RESHADE_PERFORMANCE_MODE__", "1");
        preprocessor.add_macro_definition("__RENDERER__", "0x20000");
        // TODO add more macros

        preprocessor.add_macro_definition("BUFFER_WIDTH", std::to_string(imageExtent.width));
        preprocessor.add_macro_definition("BUFFER_HEIGHT", std::to_string(imageExtent.height));
        preprocessor.add_macro_definition("BUFFER_RCP_WIDTH", "(1.0 / BUFFER_WIDTH)");
        preprocessor.add_macro_definition("BUFFER_RCP_HEIGHT", "(1.0 / BUFFER_HEIGHT)");
        preprocessor.add_macro_definition("BUFFER_COLOR_DEPTH", std::to_string(colorDepth));
        preprocessor.add_macro_definition("BUFFER_COLOR_BIT_DEPTH", std::to_string(colorDepth));
        preprocessor.add_macro_definition("BUFFER_COLOR_FORMAT", colorDepth == 10 ? "24" : "28"); // RGB10A2 or RGBA8 in Direct3D
        preprocessor.add_macro_definition("BUFFER_COLOR_SPACE", "1"); // sRGB

        // An unchanged one can be an include guard, defining that would leave out the whole file
        for (const auto& definition : definitions)
            if (definition.value != definition.defaultValue)
                preprocessor.add_macro_definition(definition.name, definition.value);

        for (const auto& path : ConfigSerializer::loadShaderManagerConfig().discoveredShaderPaths)
            preprocessor.add_include_path(path);

        preprocessor.append_string(RENAMED_FUNCTIONS);
    }

    CompiledShader compileShader(const std::string& path, VkExtent2D imageExtent, uint32_t colorDepth, const std::vector<PreprocessorDefinition>& definitions)
    {
        reshadefx::preprocessor preprocessor;
        setupPreprocessor(preprocessor, imageExtent, colorDepth, definitions);
        if (!preprocessor.append_file(path))
            throw std::runtime_error("couldn't load " + path + "\n" + preprocessor.errors());

        reshadefx::parser parser;
        parser.set_codegen_spirv(true /* vulkan semantics */, true /* debug info */, true /* uniforms to spec constants */, false /* 16-bit types */, true /* flip vertex shader */);
        if (!parser.parse(preprocessor.output()))
            throw std::runtime_error("the shader doesn't compile\n" + parser.errors());

        return {std::unique_ptr<reshadefx::codegen>(parser.output_release()), preprocessor.errors() + parser.errors()};
    }

    static bool needsCompute(const reshadefx::effect::technique& technique)
    {
        return std::any_of(technique.passes.begin(), technique.passes.end(), [](const auto& pass) { return !pass.cs_entry_point.empty(); });
    }

    static bool drawsToScreen(const reshadefx::effect::technique& technique)
    {
        return std::any_of(technique.passes.begin(), technique.passes.end(), [](const auto& pass) { return pass.render_target_names[0].empty() && pass.cs_entry_point.empty(); });
    }

    std::vector<reshadefx::effect::technique> getSupportedTechniques(const reshadefx::effect::effect_module& module)
    {
        std::vector<reshadefx::effect::technique> techniques;
        std::remove_copy_if(module.techniques.begin(), module.techniques.end(), std::back_inserter(techniques), needsCompute);

        const bool needsMissingOnes = techniques.size() < module.techniques.size() && std::none_of(techniques.begin(), techniques.end(), drawsToScreen);
        if (needsMissingOnes)
            throw std::runtime_error("the shader needs compute shaders, which vkBasalt can't run yet");
        return techniques;
    }

    std::vector<std::unique_ptr<EffectParam>> parseReshadeEffect(
        const std::string& effectName,
        const std::string& effectPath,
        Config* pConfig,
        const std::vector<PreprocessorDefinition>& definitions)
    {
        std::vector<std::unique_ptr<EffectParam>> params;

        CompiledShader shader;
        try
        {
            shader = compileShader(effectPath, ANY_EXTENT, ANY_COLOR_DEPTH, definitions);
        }
        catch (const std::exception& e)
        {
            Logger::err("reshade_parser: " + effectName + ": " + e.what());
            return params;
        }

        const reshadefx::effect::effect_module& module = shader.codegen->module();
        for (const auto& spec : module.spec_constants)
        {
            if (shouldSkipSpecConstant(spec))
                continue;

            auto param = convertSpecConstant(spec, effectName, pConfig);
            if (param)
                params.push_back(std::move(param));
        }

        // Process uniforms (runtime-changeable values)
        for (const auto& uniform : module.uniforms)
        {
            if (shouldSkipSpecConstant(uniform))
                continue;

            auto param = convertSpecConstant(uniform, effectName, pConfig);
            if (param)
                params.push_back(std::move(param));
        }

        return params;
    }

    static bool readsDepth(const reshadefx::effect::effect_module& module, const reshadefx::effect::technique& technique)
    {
        const auto isDepth = [&module](const reshadefx::effect::texture_binding& binding) {
            const std::string& name    = module.samplers[binding.index].texture_name;
            const auto         texture = std::find_if(module.textures.begin(), module.textures.end(), [&name](const auto& texture) { return texture.unique_name == name; });
            return texture != module.textures.end() && texture->semantic == "DEPTH";
        };
        return std::any_of(technique.passes.begin(), technique.passes.end(), [&isDepth](const reshadefx::effect::pass& pass) {
            return std::any_of(pass.texture_bindings.begin(), pass.texture_bindings.end(), isDepth);
        });
    }

    static Technique readTechnique(const reshadefx::effect::effect_module& module, const reshadefx::effect::technique& info)
    {
        const auto getText = [&info](const char* annotation, const std::string& defaultText) {
            const auto found = findAnnotation(info.annotations, annotation);
            return found == info.annotations.end() ? defaultText : found->value.string_data;
        };

        return {.name          = info.name,
                .label         = getText("ui_label", info.name),
                .tooltip       = getText("ui_tooltip", ""),
                .drawsToScreen = drawsToScreen(info),
                .readsDepth    = readsDepth(module, info)};
    }

    ShaderTestResult testShaderCompilation(
        const std::string& effectName,
        const std::string& effectPath,
        const std::vector<PreprocessorDefinition>& definitions)
    {
        ShaderTestResult result;
        result.effectName = effectName;
        result.filePath = effectPath;

        try
        {
            const CompiledShader shader = compileShader(effectPath, ANY_EXTENT, ANY_COLOR_DEPTH, definitions);
            if (!shader.warnings.empty())
                result.errorMessage = "Warnings: " + shader.warnings;

            const reshadefx::effect::effect_module& module = shader.codegen->module();
            for (const auto& technique : getSupportedTechniques(module))
                result.techniques.push_back(readTechnique(module, technique));
            result.success = true;
        }
        catch (const std::exception& e)
        {
            result.success = false;
            result.errorMessage = e.what();
        }
        catch (...)
        {
            result.success = false;
            result.errorMessage = "Unknown exception during compilation";
        }

        return result;
    }

    // Built-in macros that should not be exposed to users
    static const std::set<std::string> builtInMacros = {
        "__RESHADE__",
        "__RESHADE_PERFORMANCE_MODE__",
        "__RENDERER__",
        "BUFFER_WIDTH",
        "BUFFER_HEIGHT",
        "BUFFER_RCP_WIDTH",
        "BUFFER_RCP_HEIGHT",
        "BUFFER_COLOR_DEPTH",
        "BUFFER_COLOR_BIT_DEPTH",
        "BUFFER_COLOR_SPACE",
        "BUFFER_COLOR_FORMAT",
        "__FILE__",
        "__LINE__",
        "__DATE__",
        "__TIME__",
        "__VENDOR__",
        "__APPLICATION__",
        "RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN",
        "RESHADE_DEPTH_INPUT_IS_REVERSED",
        "RESHADE_DEPTH_INPUT_IS_LOGARITHMIC",
        "RESHADE_DEPTH_INPUT_IS_MIRRORED",
        "RESHADE_DEPTH_INPUT_X_SCALE",
        "RESHADE_DEPTH_INPUT_Y_SCALE",
        "RESHADE_DEPTH_INPUT_X_OFFSET",
        "RESHADE_DEPTH_INPUT_Y_OFFSET",
        "RESHADE_DEPTH_INPUT_X_PIXEL_OFFSET",
        "RESHADE_DEPTH_INPUT_Y_PIXEL_OFFSET",
        "RESHADE_DEPTH_LINEARIZATION_FAR_PLANE",
        "RESHADE_DEPTH_MULTIPLIER",
        "RESHADE_MIX_STAGE_DEPTH_MAP",
    };

    std::vector<PreprocessorDefinition> extractPreprocessorDefinitions(
        const std::string& effectName,
        const std::string& effectPath)
    {
        std::vector<PreprocessorDefinition> defs;

        // Setup preprocessor
        reshadefx::preprocessor preprocessor;
        setupPreprocessor(preprocessor, ANY_EXTENT, ANY_COLOR_DEPTH, {});

        if (!preprocessor.append_file(effectPath))
        {
            Logger::err("extractPreprocessorDefinitions: failed to load shader: " + effectPath);
            return defs;
        }

        // Get all macros that were actually used in the shader
        auto usedMacros = preprocessor.used_macro_definitions();

        for (const auto& [name, value] : usedMacros)
        {
            // Skip built-in macros
            if (builtInMacros.count(name))
                continue;

            // Skip macros that start with underscore (internal/compiler)
            if (!name.empty() && name[0] == '_')
                continue;

            PreprocessorDefinition def;
            def.name = name;
            def.effectName = effectName;
            def.defaultValue = value.empty() ? "1" : value;
            def.value = def.defaultValue;
            defs.push_back(def);
        }

        if (!defs.empty())
        {
            Logger::debug("extractPreprocessorDefinitions: found " + std::to_string(defs.size()) +
                " user macros in " + effectName);
            for (const auto& def : defs)
                Logger::debug("  " + def.name + " = " + def.defaultValue);
        }

        return defs;
    }

} // namespace vkBasalt
