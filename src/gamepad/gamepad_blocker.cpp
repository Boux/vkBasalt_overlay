#include "gamepad_blocker.hpp"

#include "gamepad_device.hpp"

#include "../background_thread.hpp"
#include "../logger.hpp"

#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace vkBasalt
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr auto FRAME_TIMEOUT  = std::chrono::seconds(1); // A frozen game must not keep the gamepads
        constexpr auto CHECK_INTERVAL = std::chrono::milliseconds(10);
        constexpr int  CHECKS_AT_REST = 5; // In a row. A stick that was let go also moves through the middle

        struct Request
        {
            std::vector<std::string> fileNames;
            bool                     waitsForRelease = false;
            Clock::time_point        time;
        };

        // Shared between the game's thread and the blocking thread
        struct BlockerState
        {
            std::mutex  mutex;
            std::thread thread;
            Request     request;
            bool        isRunning = false;
            bool        isExiting = false;

            ~BlockerState()
            {
                {
                    std::lock_guard<std::mutex> l(mutex);
                    isExiting = true;
                }
                if (thread.joinable())
                    thread.join();
            }
        };

        BlockerState& getBlockerState()
        {
            static BlockerState state;
            return state;
        }

        // Linux gives the input of a gamepad to only one program if it asks for that. It ends when the file is closed, also after a crash
        class BlockedGamepad
        {
        public:
            explicit BlockedGamepad(const std::string& fileName) : fileName(fileName), pDevice(GamepadDevice::open(fileName)) {}

            const std::string& getFileName() const { return fileName; }

            void update()
            {
                if (!pDevice || isBlocked || hasFailed)
                    return;

                // The game wouldn't notice that something is released, and the character would keep running
                checksAtRest = pDevice->isAtRest() ? checksAtRest + 1 : 0;
                if (checksAtRest >= CHECKS_AT_REST)
                    block();
            }

            bool canBeReleased() const { return !isBlocked || pDevice->areButtonsReleased(); }

        private:
            void block()
            {
                isBlocked = pDevice->setBlocked(true);
                hasFailed = !isBlocked;
                if (hasFailed)
                    return Logger::warn("could not block " + fileName + " for the game");

                // Pressed just before that, start over
                if (!pDevice->isAtRest())
                    isBlocked = !pDevice->setBlocked(false);
                checksAtRest = 0;
            }

            std::string                    fileName;
            std::unique_ptr<GamepadDevice> pDevice; // Not the one that the overlay reads, because closing it can take longer than a frame
            int                            checksAtRest = 0;
            bool                           isBlocked    = false;
            bool                           hasFailed    = false;
        };

        // Nothing if the thread can end
        std::optional<Request> getRequest(bool isBlocking)
        {
            BlockerState& state = getBlockerState();

            std::lock_guard<std::mutex> l(state.mutex);
            const bool    isFrozen = Clock::now() - state.request.time > FRAME_TIMEOUT;
            const Request request  = state.isExiting || isFrozen ? Request() : state.request;
            state.isRunning        = isBlocking || !request.fileNames.empty();
            return state.isRunning ? std::optional(request) : std::nullopt;
        }

        void updateBlockedGamepads(std::vector<BlockedGamepad>& gamepads, const Request& request)
        {
            const auto isRequested = [&](const BlockedGamepad& gamepad) { return std::ranges::count(request.fileNames, gamepad.getFileName()) > 0; };
            const auto isDone      = [&](const BlockedGamepad& gamepad) { return !isRequested(gamepad) && (!request.waitsForRelease || gamepad.canBeReleased()); };
            std::erase_if(gamepads, isDone);

            for (const std::string& fileName : request.fileNames)
                if (std::ranges::count(gamepads, fileName, &BlockedGamepad::getFileName) == 0)
                    gamepads.emplace_back(fileName);
            std::ranges::for_each(gamepads, &BlockedGamepad::update);
        }

        void runBlockingThread()
        {
            std::vector<BlockedGamepad> gamepads;
            while (const std::optional<Request> request = getRequest(!gamepads.empty()))
            {
                updateBlockedGamepads(gamepads, *request);
                std::this_thread::sleep_for(CHECK_INTERVAL);
            }
        }
    } // anonymous namespace

    void blockGamepads(const std::vector<std::string>& fileNames)
    {
        BlockerState& state = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        state.request = {fileNames, false, Clock::now()};
        if (fileNames.empty() || state.isRunning || state.isExiting)
            return;

        if (state.thread.joinable())
            state.thread.join();
        state.isRunning = true;
        state.thread    = startBackgroundThread(runBlockingThread);
    }

    void unblockGamepads()
    {
        BlockerState& state = getBlockerState();

        std::lock_guard<std::mutex> l(state.mutex);
        state.request = {{}, true, Clock::now()};
    }
} // namespace vkBasalt
