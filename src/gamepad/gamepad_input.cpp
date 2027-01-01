#include "gamepad_input.hpp"

#include "gamepad_device.hpp"

#include "../logger.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <memory>
#include <vector>

#include <sys/inotify.h>
#include <unistd.h>

namespace vkBasalt
{
    namespace
    {
        constexpr const char* DEVICE_DIR = "/dev/input";

        struct Gamepads
        {
            bool                                        isInitialized = false;
            int                                         watch         = -1; // inotify, for new files in DEVICE_DIR
            std::vector<std::unique_ptr<GamepadDevice>> devices;
        };
        auto& gamepads = *new Gamepads(); // Never destroyed, see basalt.cpp

        void addDevice(const std::string& fileName)
        {
            const bool isKnown = std::ranges::any_of(gamepads.devices, [&](const auto& pDevice) { return pDevice->getFileName() == fileName; });
            if (isKnown || !fileName.starts_with("event"))
                return;
            auto pDevice = GamepadDevice::open(fileName);
            if (!pDevice)
                return;
            Logger::info("found gamepad " + pDevice->getName() + " (" + fileName + ")");
            gamepads.devices.push_back(std::move(pDevice));
        }

        void findAllDevices()
        {
            gamepads.watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
            inotify_add_watch(gamepads.watch, DEVICE_DIR, IN_CREATE | IN_ATTRIB); // A new file can only be opened after its attributes changed

            std::error_code error;
            for (const auto& file : std::filesystem::directory_iterator(DEVICE_DIR, error))
                addDevice(file.path().filename());
        }

        void findNewDevices()
        {
            alignas(inotify_event) char buffer[4096];
            const ssize_t size = read(gamepads.watch, buffer, sizeof(buffer));
            for (ssize_t position = 0; position < size;)
            {
                const auto& event = *reinterpret_cast<const inotify_event*>(buffer + position);
                position += sizeof(inotify_event) + event.len;
                if (event.len > 0)
                    addDevice(event.name);
            }
        }

        // With Steam Input, a button is pressed on two gamepads, and Steam can have a different one for it
        std::vector<GamepadDevice*> getUsedDevices()
        {
            const bool                  usesSteamInput = std::ranges::any_of(gamepads.devices, [](const auto& pDevice) { return pDevice->isFromSteam() && pDevice->wasUsed(); });
            std::vector<GamepadDevice*> devices;
            for (const auto& pDevice : gamepads.devices)
                if (!usesSteamInput || pDevice->isFromSteam())
                    devices.push_back(pDevice.get());
            return devices;
        }

        float getStronger(float a, float b)
        {
            return std::abs(a) > std::abs(b) ? a : b;
        }
    } // anonymous namespace

    void updateGamepads()
    {
        std::erase_if(gamepads.devices, [](const auto& pDevice) { return !pDevice->isConnected(); });
        if (gamepads.isInitialized)
            return findNewDevices();

        gamepads.isInitialized = true;
        findAllDevices();
    }

    bool areButtonsHeld(GamepadButtons buttons)
    {
        return std::ranges::any_of(gamepads.devices, [buttons](const auto& pDevice) { return pDevice->areHeld(buttons); });
    }

    GamepadState getGamepadState()
    {
        GamepadState result;
        for (GamepadDevice* pDevice : getUsedDevices())
        {
            const GamepadState state = pDevice->getState();
            result.isConnected |= state.isConnected;
            result.buttons |= state.buttons;
            result.stickX = getStronger(result.stickX, state.stickX);
            result.stickY = getStronger(result.stickY, state.stickY);
        }
        return result;
    }

    std::vector<std::string> getUsedGamepads()
    {
        std::vector<std::string> fileNames;
        std::ranges::transform(getUsedDevices(), std::back_inserter(fileNames), &GamepadDevice::getFileName);
        return fileNames;
    }
} // namespace vkBasalt
