#include "frame_recorder/frame_list.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "config_serializer.hpp"
#include "logger.hpp"

namespace vkBasalt
{
    namespace
    {
        // A pass that draws the 3D scene can have thousands, but the HUD comes last
        constexpr size_t MAX_FIRST_DRAWS = 50;
        constexpr size_t MAX_LAST_DRAWS  = 200;

        std::string formatName(VkFormat format)
        {
            static const std::map<VkFormat, const char*> names = {
                {VK_FORMAT_R8G8B8A8_UNORM, "RGBA8"},
                {VK_FORMAT_R8G8B8A8_SRGB, "RGBA8 sRGB"},
                {VK_FORMAT_B8G8R8A8_UNORM, "BGRA8"},
                {VK_FORMAT_B8G8R8A8_SRGB, "BGRA8 sRGB"},
                {VK_FORMAT_A2B10G10R10_UNORM_PACK32, "RGB10A2"},
                {VK_FORMAT_A2R10G10B10_UNORM_PACK32, "BGR10A2"},
                {VK_FORMAT_B10G11R11_UFLOAT_PACK32, "RG11B10 float"},
                {VK_FORMAT_R16G16B16A16_SFLOAT, "RGBA16 float"},
                {VK_FORMAT_D16_UNORM, "D16"},
                {VK_FORMAT_D32_SFLOAT, "D32 float"},
                {VK_FORMAT_D24_UNORM_S8_UINT, "D24S8"},
                {VK_FORMAT_D32_SFLOAT_S8_UINT, "D32S8 float"},
            };
            auto it = names.find(format);
            return it == names.end() ? "format " + std::to_string(format) : it->second;
        }

        std::string countName(uint32_t count, const std::string& name)
        {
            return std::to_string(count) + " " + name + (count == 1 ? "" : "s");
        }

        std::string sizeName(VkExtent2D extent)
        {
            return std::to_string(extent.width) + "x" + std::to_string(extent.height);
        }

        std::string imageName(const std::shared_ptr<const RecordedImage>& image)
        {
            if (!image)
                return "unknown image";

            return std::string(image->isSwapchain ? "swapchain image " : "image ") + std::to_string(image->id);
        }

        std::string loadName(VkAttachmentLoadOp loadOp)
        {
            if (loadOp == VK_ATTACHMENT_LOAD_OP_LOAD)
                return "kept";
            if (loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR)
                return "cleared";
            return "discarded";
        }

        std::string targetName(const RecordedTarget& target)
        {
            if (!target.image)
                return "unknown image";

            std::string name = imageName(target.image) + " (" + sizeName(target.image->extent) + " " + formatName(target.viewFormat) + ", "
                               + loadName(target.loadOp) + ")";
            return target.resolveImage ? name + " resolved to " + imageName(target.resolveImage) : name;
        }

        std::string blendName(const std::optional<VkPipelineColorBlendAttachmentState>& blend)
        {
            if (!blend)
                return "?";
            if (!blend->blendEnable)
                return "off";

            static const std::map<std::pair<VkBlendFactor, VkBlendFactor>, const char*> names = {
                {{VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA}, "alpha"},
                {{VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA}, "premultiplied alpha"},
                {{VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE}, "add"},
                {{VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE}, "add alpha"},
                {{VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ZERO}, "multiply"},
                {{VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_SRC_COLOR}, "multiply"},
                {{VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO}, "replace"},
            };
            auto it = names.find({blend->srcColorBlendFactor, blend->dstColorBlendFactor});
            if (it != names.end())
                return it->second;
            return "factors " + std::to_string(blend->srcColorBlendFactor) + "/" + std::to_string(blend->dstColorBlendFactor);
        }

        std::string onOff(const std::optional<bool>& value)
        {
            if (!value)
                return "?";
            return *value ? "on" : "off";
        }

        std::string verticesName(const RecordedDraws& draws)
        {
            if (!draws.maxVertices)
                return "? vertices";
            if (draws.minVertices == draws.maxVertices)
                return std::to_string(draws.maxVertices) + " vertices";
            return std::to_string(draws.minVertices) + ".." + std::to_string(draws.maxVertices) + " vertices";
        }

        std::string passName(const RecordedPass& pass)
        {
            if (pass.isContinuation)
                return "pass (continued):";
            return pass.isNextSubpass ? "next subpass:" : "pass:";
        }

        std::string describePass(const RecordedPass& pass)
        {
            uint32_t drawCount = 0;
            for (const RecordedDraws& draws : pass.draws)
                drawCount += draws.count;

            std::string text = passName(pass);
            for (const RecordedTarget& target : pass.colorTargets)
                text += " " + targetName(target);
            if (pass.depthTarget)
                text += " depth " + targetName(*pass.depthTarget);
            return text + " - " + countName(drawCount, "draw");
        }

        std::string describeTransfer(const RecordedTransfer& transfer)
        {
            std::string text = std::string(transfer.name) + ": ";
            if (transfer.source)
                text += imageName(transfer.source) + " (" + sizeName(transfer.source->extent) + ") -> ";
            return text + imageName(transfer.destination) + (transfer.destination ? " (" + sizeName(transfer.destination->extent) + ")" : "");
        }

        void writeDraws(std::ostream& file, const std::vector<RecordedDraws>& draws)
        {
            for (size_t i = 0; i < draws.size(); i++)
            {
                const bool isLeftOut = i >= MAX_FIRST_DRAWS && i + MAX_LAST_DRAWS < draws.size();
                if (!isLeftOut)
                    file << "        " << describe(draws[i]) << "\n";
                else if (i == MAX_FIRST_DRAWS)
                    file << "        ... " << draws.size() - MAX_FIRST_DRAWS - MAX_LAST_DRAWS << " lines left out\n";
            }
        }

        void writeFrame(std::ostream& file, const RecordedFrame& frame, VkExtent2D swapchainExtent)
        {
            if (frame.unknownCommandBuffers)
                file << "    " << countName(frame.unknownCommandBuffers, "command buffer") << " filled before the recording started\n";

            for (const FrameEvent& event : frame.events)
            {
                file << "    " << describe(event) << "\n";

                const RecordedPass* pPass = std::get_if<RecordedPass>(&event);
                if (pPass && isScreenSized(*pPass, swapchainExtent))
                    writeDraws(file, pPass->draws);
            }
        }

        std::string getProgramName()
        {
            std::ifstream file("/proc/self/comm");
            std::string   name;
            std::getline(file, name);
            std::replace(name.begin(), name.end(), '/', '_');
            return name.empty() ? "unknown" : name;
        }

        std::string getTimeName()
        {
            const std::time_t now = std::time(nullptr);
            std::tm           local;
            localtime_r(&now, &local);
            char text[32];
            std::strftime(text, sizeof(text), "%Y-%m-%d_%H-%M-%S", &local);
            return text;
        }
    } // namespace

    bool isScreenSized(const RecordedPass& pass, VkExtent2D swapchainExtent)
    {
        return std::any_of(pass.colorTargets.begin(), pass.colorTargets.end(), [&](const RecordedTarget& target) {
            return target.image && target.image->extent.width * 2 >= swapchainExtent.width && target.image->extent.height * 2 >= swapchainExtent.height;
        });
    }

    std::string describe(const RecordedImage& image)
    {
        return std::string(image.isSwapchain ? "swapchain image " : "image ") + std::to_string(image.id) + " (" + sizeName(image.extent) + " "
               + formatName(image.format) + ")";
    }

    std::string describe(const FrameEvent& event)
    {
        if (const RecordedPass* pPass = std::get_if<RecordedPass>(&event))
            return describePass(*pPass);
        if (const RecordedTransfer* pTransfer = std::get_if<RecordedTransfer>(&event))
            return describeTransfer(*pTransfer);
        const uint32_t count = std::get<RecordedDispatches>(event).count;
        return std::to_string(count) + (count == 1 ? " compute dispatch" : " compute dispatches");
    }

    std::string describe(const RecordedDraws& draws)
    {
        std::stringstream text;
        text << countName(draws.count, "draw") << ", " << verticesName(draws) << ", ";
        if (!draws.pipeline)
            text << "unknown pipeline, blend ?";
        else
            text << "pipeline " << draws.pipeline->id << " shader " << std::hex << draws.pipeline->fragmentShader << std::dec << ", blend "
                 << blendName(draws.pipeline->blend);
        text << ", depth test " << onOff(draws.depthTest) << ", depth write " << onOff(draws.depthWrite);
        return text.str();
    }

    std::string writeFrameList(const FrameList& frameList)
    {
        const std::string baseDir = ConfigSerializer::getBaseConfigDir();
        if (baseDir.empty())
            return "";

        const std::string directory   = baseDir + "/frame-lists";
        const std::string programName = getProgramName();
        std::error_code   error;
        std::filesystem::create_directories(directory, error);

        const std::string path = directory + "/" + programName + "_" + getTimeName() + ".txt";
        std::ofstream     file(path);
        file << programName << ", swapchain " << sizeName(frameList.swapchainExtent) << " " << formatName(frameList.swapchainFormat) << "\n";
        for (size_t i = 0; i < frameList.frames.size(); i++)
        {
            file << "\nframe " << i + 1 << "\n";
            writeFrame(file, frameList.frames[i], frameList.swapchainExtent);
        }
        file.close();

        if (!file)
        {
            Logger::err("Can't write the frame list to " + path);
            return "";
        }

        Logger::info("Frame list saved to " + path);
        return path;
    }
} // namespace vkBasalt
