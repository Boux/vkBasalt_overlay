#include "frame_recorder/frame_recorder.hpp"

#include <algorithm>
#include <utility>

#include "settings_manager.hpp"

namespace vkBasalt
{
    // Never destroyed: the game's threads can still call Vulkan while it exits
    FrameRecorder& frameRecorder = *new FrameRecorder();

    namespace
    {
        using scoped_lock = std::lock_guard<std::mutex>;

        // Games fill command buffers before they submit them, so the first frames would have holes
        constexpr uint32_t FRAMES_TO_SKIP = 3;

        bool canMerge(const RecordedDraws& a, const RecordedDraws& b)
        {
            return a.pipeline == b.pipeline && a.depthTest == b.depthTest && a.depthWrite == b.depthWrite;
        }

        void addDraws(std::vector<RecordedDraws>& allDraws, const RecordedDraws& draws)
        {
            if (allDraws.empty() || !canMerge(allDraws.back(), draws))
            {
                allDraws.push_back(draws);
                return;
            }

            RecordedDraws& last = allDraws.back();
            last.count += draws.count;
            last.minVertices = std::min(last.minVertices, draws.minVertices);
            last.maxVertices = std::max(last.maxVertices, draws.maxVertices);
        }
    } // namespace

    bool FrameRecorder::isEnabled()
    {
        static const bool enabled = settingsManager.getFrameRecording();
        return enabled;
    }

    void FrameRecorder::start()
    {
        scoped_lock l(mutex);
        if (recording)
            return;

        records.clear();
        frames.clear();
        currentFrame  = {};
        skippedFrames = 0;
        recording     = true;
    }

    std::shared_ptr<const FrameList> FrameRecorder::getFrameList()
    {
        scoped_lock l(mutex);
        return pFrameList;
    }

    void FrameRecorder::beginCommandBuffer(VkCommandBuffer commandBuffer)
    {
        scoped_lock l(mutex);
        records[commandBuffer] = {};
    }

    void FrameRecorder::executeCommands(VkCommandBuffer commandBuffer, uint32_t count, const VkCommandBuffer* pSecondaries)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
            return;

        for (uint32_t i = 0; i < count; i++)
        {
            const CommandRecord* pSecondary = findRecord(pSecondaries[i]);
            if (!pSecondary)
            {
                currentFrame.unknownCommandBuffers++;
                continue;
            }

            if (!pRecord->isInPass)
            {
                pRecord->events.insert(pRecord->events.end(), pSecondary->events.begin(), pSecondary->events.end());
                continue;
            }

            for (const FrameEvent& event : pSecondary->events)
            {
                const RecordedPass* pPass = std::get_if<RecordedPass>(&event);
                for (size_t j = 0; pPass && j < pPass->draws.size(); j++)
                    addDraws(std::get<RecordedPass>(pRecord->events.back()).draws, pPass->draws[j]);
            }
        }
    }

    void FrameRecorder::beginPass(VkCommandBuffer commandBuffer, RecordedPass pass)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
            return;

        pRecord->events.push_back(std::move(pass));
        pRecord->isInPass = true;
    }

    void FrameRecorder::beginRenderPass(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo& beginInfo)
    {
        std::vector<RecordedPass> subpasses = objects.getPasses(beginInfo);
        beginPass(commandBuffer, subpasses.front());

        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
            return;

        pRecord->subpasses = std::move(subpasses);
        pRecord->subpass   = 0;
    }

    void FrameRecorder::nextSubpass(VkCommandBuffer commandBuffer)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord || !pRecord->isInPass || pRecord->subpass + 1 >= pRecord->subpasses.size())
            return;

        pRecord->events.push_back(pRecord->subpasses[++pRecord->subpass]);
    }

    void FrameRecorder::endPass(VkCommandBuffer commandBuffer)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
            return;

        pRecord->isInPass = false;
        pRecord->subpasses.clear();
    }

    void FrameRecorder::bindPipeline(VkCommandBuffer commandBuffer, VkPipeline pipeline)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (pRecord)
            pRecord->pipeline = objects.findPipeline(pipeline);
    }

    void FrameRecorder::setDepthTest(VkCommandBuffer commandBuffer, bool enabled)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (pRecord)
            pRecord->depthTest = enabled;
    }

    void FrameRecorder::setDepthWrite(VkCommandBuffer commandBuffer, bool enabled)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (pRecord)
            pRecord->depthWrite = enabled;
    }

    void FrameRecorder::draw(VkCommandBuffer commandBuffer, uint32_t vertices)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
            return;

        // Secondary command buffers can draw in a pass that the primary one began
        if (!pRecord->isInPass)
        {
            RecordedPass pass;
            pass.isContinuation = true;
            pRecord->events.push_back(std::move(pass));
            pRecord->isInPass = true;
        }

        RecordedDraws draws;
        draws.pipeline    = pRecord->pipeline;
        draws.depthTest   = draws.pipeline && draws.pipeline->depthTest ? draws.pipeline->depthTest : pRecord->depthTest;
        draws.depthWrite  = draws.pipeline && draws.pipeline->depthWrite ? draws.pipeline->depthWrite : pRecord->depthWrite;
        draws.count       = 1;
        draws.minVertices = vertices;
        draws.maxVertices = vertices;
        addDraws(std::get<RecordedPass>(pRecord->events.back()).draws, draws);
    }

    void FrameRecorder::dispatch(VkCommandBuffer commandBuffer)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
            return;

        pRecord->isInPass         = false;
        RecordedDispatches* pLast = pRecord->events.empty() ? nullptr : std::get_if<RecordedDispatches>(&pRecord->events.back());
        if (pLast)
            pLast->count++;
        else
            pRecord->events.push_back(RecordedDispatches{1});
    }

    void FrameRecorder::transfer(VkCommandBuffer commandBuffer, const char* name, VkImage source, VkImage destination)
    {
        scoped_lock    l(mutex);
        CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
            return;

        pRecord->isInPass = false;
        pRecord->events.push_back(RecordedTransfer{name, objects.findImage(source), objects.findImage(destination)});
    }

    void FrameRecorder::submit(uint32_t count, const VkSubmitInfo* pSubmits)
    {
        if (!isRecording())
            return;

        scoped_lock l(mutex);
        for (const VkSubmitInfo* pSubmit = pSubmits; pSubmit != pSubmits + count; pSubmit++)
            std::for_each_n(pSubmit->pCommandBuffers, pSubmit->commandBufferCount, [&](VkCommandBuffer commandBuffer) { addToFrame(commandBuffer); });
    }

    void FrameRecorder::submit(uint32_t count, const VkSubmitInfo2* pSubmits)
    {
        if (!isRecording())
            return;

        scoped_lock l(mutex);
        for (const VkSubmitInfo2* pSubmit = pSubmits; pSubmit != pSubmits + count; pSubmit++)
            std::for_each_n(pSubmit->pCommandBufferInfos, pSubmit->commandBufferInfoCount, [&](const auto& info) { addToFrame(info.commandBuffer); });
    }

    void FrameRecorder::present(VkExtent2D swapchainExtent, VkFormat swapchainFormat)
    {
        if (!isRecording())
            return;

        FrameList frameList = {swapchainExtent, swapchainFormat, {}, ""};
        {
            scoped_lock         l(mutex);
            const RecordedFrame frame = std::exchange(currentFrame, {});
            if (skippedFrames++ < FRAMES_TO_SKIP)
                return;

            frames.push_back(frame);
            if (frames.size() < FRAME_COUNT)
                return;

            frameList.frames = std::exchange(frames, {});
            records.clear();
            recording = false;
        }

        frameList.path = writeFrameList(frameList);

        scoped_lock l(mutex);
        pFrameList = std::make_shared<FrameList>(std::move(frameList));
    }

    FrameRecorder::CommandRecord* FrameRecorder::findRecord(VkCommandBuffer commandBuffer)
    {
        auto it = records.find(commandBuffer);
        return it == records.end() ? nullptr : &it->second;
    }

    void FrameRecorder::addToFrame(VkCommandBuffer commandBuffer)
    {
        const CommandRecord* pRecord = findRecord(commandBuffer);
        if (!pRecord)
        {
            currentFrame.unknownCommandBuffers++;
            return;
        }
        currentFrame.events.insert(currentFrame.events.end(), pRecord->events.begin(), pRecord->events.end());
    }
} // namespace vkBasalt
