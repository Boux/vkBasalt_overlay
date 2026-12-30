#include "imgui_overlay.hpp"
#include "depth_finder/depth_finder.hpp"
#include "frame_recorder/frame_recorder.hpp"
#include "hud_finder/hud_finder.hpp"
#include "logical_device.hpp"

#include "imgui/imgui.h"

namespace vkBasalt
{
    static void renderFrameEvent(const FrameEvent& event)
    {
        const RecordedPass* pPass = std::get_if<RecordedPass>(&event);
        if (!pPass || pPass->draws.empty())
        {
            ImGui::BulletText("%s", describe(event).c_str());
            return;
        }

        if (!ImGui::TreeNode("Event", "%s", describe(event).c_str()))
            return;

        for (const RecordedDraws& draws : pPass->draws)
            ImGui::BulletText("%s", describe(draws).c_str());
        ImGui::TreePop();
    }

    void ImGuiOverlay::renderHudFinder()
    {
        ImGui::Checkbox("Show the game without its HUD", &showWithoutHud);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Shows the image that the game had right before it started to draw the HUD.\nFrames where that isn't found are shown normally. Effects are off.");
        if (pLogicalDevice->hudFinder->isActive())
            ImGui::TextWrapped("%s", pLogicalDevice->hudFinder->getStatus().c_str());
        ImGui::Separator();
    }

    void ImGuiOverlay::renderFrameListTab()
    {
        if (!FrameRecorder::isEnabled())
        {
            ImGui::TextWrapped("Turn on \"Frame Recording\" in the settings and restart the game.");
            return;
        }

        renderHudFinder();
        if (pLogicalDevice->depthFinder && pLogicalDevice->depthFinder->isActive())
        {
            ImGui::TextWrapped("%s", pLogicalDevice->depthFinder->getStatus().c_str());
            ImGui::Separator();
        }

        const bool isRecording = frameRecorder.isRecording();
        ImGui::BeginDisabled(isRecording);
        if (ImGui::Button(isRecording ? "Recording..." : "Record"))
            frameRecorder.start();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Checkbox("Only screen-sized images", &frameListOnlyScreenSized);

        const std::shared_ptr<const FrameList> pFrameList = frameRecorder.getFrameList();
        if (!pFrameList)
        {
            ImGui::TextDisabled("Records %zu frames and saves them to a file.", FrameRecorder::FRAME_COUNT);
            return;
        }

        if (pFrameList->path.empty())
            ImGui::TextWrapped("The file couldn't be written.");
        else
            ImGui::TextWrapped("Saved %zu frames to %s. This is the last one:", pFrameList->frames.size(), pFrameList->path.c_str());
        ImGui::Separator();

        ImGui::BeginChild("FrameEvents", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
        const std::vector<FrameEvent>& events = pFrameList->frames.back().events;
        for (size_t i = 0; i < events.size(); i++)
        {
            const RecordedPass* pPass = std::get_if<RecordedPass>(&events[i]);
            if (frameListOnlyScreenSized && (!pPass || !isScreenSized(*pPass, pFrameList->swapchainExtent)))
                continue;

            ImGui::PushID((int) i);
            renderFrameEvent(events[i]);
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
} // namespace vkBasalt
