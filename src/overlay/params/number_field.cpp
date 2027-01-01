#include "number_field.hpp"

#include "field_editor.hpp"
#include "../gamepad_navigation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace vkBasalt
{
    namespace
    {
        constexpr float PRECISE_SPEED    = 0.1f;
        constexpr int   DEFAULT_DECIMALS = 3;

        bool isPrecise = false;

        // The parameter only gets the number when typing is finished, auto-apply would load half-typed ones
        template<typename T>
        struct TypedNumber
        {
            ImGuiID id    = 0;
            int     frame = 0;
            T       value = 0;
        };

        template<typename T>
        constexpr ImGuiDataType getDataType()
        {
            if (std::is_floating_point_v<T>)
                return ImGuiDataType_Float;
            return std::is_signed_v<T> ? ImGuiDataType_S32 : ImGuiDataType_U32;
        }

        template<typename T>
        T roundToStep(T value, float step)
        {
            if (step <= 0.0f)
                return value;
            if constexpr (std::is_floating_point_v<T>)
                return std::round(value / step) * step;

            const T wholeStep = static_cast<T>(step);
            return wholeStep > 0 ? value / wholeStep * wholeStep : value;
        }

        // ImGui changes a number by a part of its range then, which can be less than a step
        template<typename T>
        T moveByStep(T previous, T value, T minValue, T maxValue, float step)
        {
            if (step <= 0.0f || value == previous)
                return value;
            const double change   = std::max(std::abs(double(value) - double(previous)), double(step));
            const double newValue = value > previous ? previous + change : previous - change;
            const double lowest   = std::min(minValue, maxValue);
            const double highest  = std::max(minValue, maxValue);
            return roundToStep(static_cast<T>(std::clamp(newValue, lowest, highest)), step);
        }

        // Small ranges need more decimals, a slider from 0 to 0.01 would only have 10 positions
        int getDecimals(float minValue, float maxValue)
        {
            const float missingDecimals = -std::log10(std::abs(maxValue - minValue));
            return DEFAULT_DECIMALS + static_cast<int>(std::lround(std::clamp(missingDecimals, 0.0f, 3.0f)));
        }

        bool fitsInDecimals(float value, int decimals)
        {
            const double scale = std::pow(10.0, decimals);
            return static_cast<float>(std::round(value * scale) / scale) == value;
        }

        // ImGui rounds a slider that's being dragged to the decimals of its format
        std::string getFormat(float value, float minValue, float maxValue, bool isDragged)
        {
            const int decimals = getDecimals(minValue, maxValue) + (isDragged && isPrecise ? 1 : 0);
            if (!isDragged && !fitsInDecimals(value, decimals))
                return "%.6g";
            return "%." + std::to_string(decimals) + "f";
        }

        template<typename T>
        std::string getFormat(T, T, T, bool)
        {
            return std::is_signed_v<T> ? "%d" : "%u";
        }

        // Keeps the distance between the mouse and the slider's grab, otherwise the grab jumps to the mouse
        template<typename T>
        void keepGrabOffset(const T& value, const T& minValue, const T& maxValue, const char* format)
        {
            const ImRect slider(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            T            unchanged = value;
            ImRect       grab;
            ImGui::SliderBehavior(slider, 0, getDataType<T>(), &unchanged, &minValue, &maxValue, format, ImGuiSliderFlags_None, &grab);
            ImGui::GetCurrentContext()->SliderGrabClickOffset = ImGui::GetIO().MousePos.x - grab.GetCenter().x;
        }

        template<typename T>
        void renderSlider(T& value, const T& minValue, const T& maxValue, float step)
        {
            const bool        isDragged   = ImGui::GetActiveID() == ImGui::GetID("##number");
            const bool        startsExact = isPrecise && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            const std::string format      = getFormat(value, minValue, maxValue, isDragged);
            const int         flags       = startsExact ? int(ImGuiSliderFlags_ReadOnly) : 0;

            const bool        isGamepad   = isGamepadOnItem(ImGui::GetID("##number"));
            const T           previous    = value;

            if (ImGui::SliderScalar("##number", getDataType<T>(), &value, &minValue, &maxValue, format.c_str(), flags) && !isPrecise)
                value = isGamepad ? moveByStep(previous, value, minValue, maxValue, step) : roundToStep(value, step);
            if (startsExact && ImGui::IsItemActivated())
                keepGrabOffset(value, minValue, maxValue, format.c_str());
        }

        template<typename T>
        bool hasRange(T minValue, T maxValue)
        {
            return maxValue < std::numeric_limits<T>::max() && (std::is_unsigned_v<T> || minValue > std::numeric_limits<T>::lowest());
        }

        // Large numbers change faster, 0.01 per pixel would take forever for a width of 1920
        template<typename T>
        float getDragSpeed(T value, float step, bool isGamepad)
        {
            const float slowestWhole = isGamepad ? 1.0f : 0.1f; // One press should change something
            const float slowest      = std::is_floating_point_v<T> ? 0.01f : slowestWhole;
            const float magnitude    = std::floor(std::log10(std::max(std::abs(static_cast<float>(value)), 1.0f)));
            const float speed        = std::max({std::pow(10.0f, magnitude - 2.0f), slowest, step});
            return isPrecise ? speed * PRECISE_SPEED : speed;
        }

        // For numbers without a range, a slider needs both ends
        template<typename T>
        void renderDrag(T& value, const T& minValue, const T& maxValue, float step)
        {
            const ImGuiID     id        = ImGui::GetID("##number");
            const std::string format    = getFormat(value, minValue, maxValue, ImGui::GetActiveID() == id);
            const bool        isGamepad = isGamepadOnItem(id);

            // ImGui would start typing after a double-click, but that resets the number
            const bool isReset = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !ImGui::TempInputIsActive(id);
            const int  flags   = (isGamepad ? 0 : int(ImGuiSliderFlags_NoSpeedTweaks)) | (isReset ? int(ImGuiSliderFlags_NoInput) : 0);
            if (ImGui::DragScalar("##number", getDataType<T>(), &value, getDragSpeed(value, step, isGamepad), &minValue, &maxValue, format.c_str(), flags) && !isPrecise)
                value = roundToStep(value, step);
        }

        template<typename T>
        void renderControl(T& value, const T& minValue, const T& maxValue, float step)
        {
            if (hasRange(minValue, maxValue))
                return renderSlider(value, minValue, maxValue, step);
            renderDrag(value, minValue, maxValue, step);
        }

        // The right click is handled in the next frame, like a tab into the slider
        void openTextField()
        {
            ImGuiContext& context        = *ImGui::GetCurrentContext();
            context.NavNextActivateId    = ImGui::GetItemID();
            context.NavNextActivateFlags = ImGuiActivateFlags_PreferInput;
        }

        // Whole numbers are often loop counts. A typo that's far out of the range could freeze the GPU.
        template<typename T>
        T limitTypedNumber(T value, T minValue, T maxValue)
        {
            if (std::is_floating_point_v<T> || minValue > maxValue)
                return value;
            return std::clamp(value, minValue, maxValue);
        }

        template<typename T>
        bool renderNumber(T& value, const T& minValue, const T& maxValue, float step)
        {
            static TypedNumber<T> typed;

            const ImGuiID id       = ImGui::GetID("##number");
            const int     frame    = ImGui::GetFrameCount();
            const bool    wasTyped = typed.id == id && typed.frame == frame - 1;
            const T       previous = value;
            if (ImGui::TempInputIsActive(id))
            {
                typed = {id, frame, wasTyped ? typed.value : value};
                renderControl(typed.value, minValue, maxValue, 0.0f);
                return false;
            }

            if (wasTyped)
                value = limitTypedNumber(typed.value, minValue, maxValue);
            renderControl(value, minValue, maxValue, step);
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                openTextField();
            return value != previous;
        }
    } // anonymous namespace

    void updateSliderPrecision()
    {
        const ImGuiIO& io = ImGui::GetIO();

        // Stays on until the mouse button is released, otherwise the slider would round the value when Shift is released first
        isPrecise = io.KeyShift || (isPrecise && io.MouseDown[ImGuiMouseButton_Left]);
        if (io.KeyShift)
            ImGui::GetCurrentContext()->SliderGrabClickOffset += io.MouseDelta.x * (1.0f - PRECISE_SPEED);
    }

    template<typename T>
    bool renderNumberField(EffectParam& param, T* values, const T* minValues, const T* maxValues, uint32_t count, float step)
    {
        const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
        bool        changed = false;

        ImGui::BeginGroup();
        ImGui::PushID(param.label.c_str());
        ImGui::PushMultiItemsWidths(count, ImGui::CalcItemWidth());
        for (uint32_t i = 0; i < count; i++)
        {
            ImGui::PushID(i);
            if (i > 0)
                ImGui::SameLine(0.0f, spacing);
            changed |= renderNumber(values[i], minValues[i], maxValues[i], step);
            ImGui::PopID();
            ImGui::PopItemWidth();
        }
        const bool isTyping = ImGui::GetActiveID() && ImGui::TempInputIsActive(ImGui::GetActiveID());
        ImGui::PopID();
        ImGui::SameLine(0.0f, spacing);
        ImGui::TextEx(param.label.c_str(), ImGui::FindRenderedTextEnd(param.label.c_str()));
        ImGui::EndGroup();

        return (!isTyping && resetOnDoubleClick(param)) || changed;
    }

    template bool renderNumberField<float>(EffectParam&, float*, const float*, const float*, uint32_t, float);
    template bool renderNumberField<int>(EffectParam&, int*, const int*, const int*, uint32_t, float);
    template bool renderNumberField<uint32_t>(EffectParam&, uint32_t*, const uint32_t*, const uint32_t*, uint32_t, float);
} // namespace vkBasalt
