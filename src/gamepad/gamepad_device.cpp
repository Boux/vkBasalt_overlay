#include "gamepad_device.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace vkBasalt
{
    // https://docs.kernel.org/input/gamepad.html
    namespace
    {
        constexpr uint16_t VENDOR_SONY           = 0x054c;
        constexpr uint16_t VENDOR_NINTENDO       = 0x057e;
        constexpr uint16_t VENDOR_VALVE          = 0x28de;
        constexpr uint16_t PRODUCT_STEAM_GAMEPAD = 0x11ff;

        // These are an axis on some gamepads
        constexpr GamepadButtons AXIS_BUTTONS =
            GamepadButton::L2 | GamepadButton::R2 | GamepadButton::UP | GamepadButton::DOWN | GamepadButton::LEFT | GamepadButton::RIGHT;

        // The sticks and the D-pad. Some gamepads have their triggers on Z and RZ
        constexpr int AXES_WITH_MIDDLE[] = {ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y};

        constexpr float MAX_STICK_AT_REST   = 0.25f; // Sticks are never exactly in the middle
        constexpr float MAX_TRIGGER_AT_REST = -0.9f; // -1 is released, 1 is fully pressed

        struct ButtonCode
        {
            GamepadButtons button;
            int            code;
        };

        constexpr ButtonCode BUTTON_CODES[] = {
            {GamepadButton::A, BTN_SOUTH},         {GamepadButton::B, BTN_EAST},        {GamepadButton::L1, BTN_TL},
            {GamepadButton::R1, BTN_TR},           {GamepadButton::L2, BTN_TL2},        {GamepadButton::R2, BTN_TR2},
            {GamepadButton::L3, BTN_THUMBL},       {GamepadButton::R3, BTN_THUMBR},     {GamepadButton::SELECT, BTN_SELECT},
            {GamepadButton::START, BTN_START},     {GamepadButton::UP, BTN_DPAD_UP},    {GamepadButton::DOWN, BTN_DPAD_DOWN},
            {GamepadButton::LEFT, BTN_DPAD_LEFT},  {GamepadButton::RIGHT, BTN_DPAD_RIGHT},
        };

        bool hasBit(const uint8_t* bits, int index)
        {
            return bits[index / 8] & 1 << index % 8;
        }

        // Without opening it, because closing one can take longer than a frame. The file has all keys in hexadecimal, the last ones first
        bool isGamepad(const std::string& fileName)
        {
            constexpr size_t BITS = sizeof(unsigned long) * 8;
            constexpr size_t WORD = BTN_GAMEPAD / BITS;

            std::ifstream                  file("/sys/class/input/" + fileName + "/device/capabilities/key");
            const std::vector<std::string> words(std::istream_iterator<std::string>(file), {});
            return words.size() > WORD && std::strtoul(words[words.size() - 1 - WORD].c_str(), nullptr, 16) >> BTN_GAMEPAD % BITS & 1;
        }
    } // anonymous namespace

    std::unique_ptr<GamepadDevice> GamepadDevice::open(const std::string& fileName)
    {
        if (!isGamepad(fileName))
            return nullptr;

        const int fd = ::open(("/dev/input/" + fileName).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        return fd < 0 ? nullptr : std::make_unique<GamepadDevice>(fd, fileName);
    }

    GamepadDevice::GamepadDevice(int fd, const std::string& fileName) : fd(fd), fileName(fileName)
    {
        char buffer[256] = "";
        ioctl(fd, EVIOCGNAME(sizeof(buffer) - 1), buffer);
        name = buffer;
        ioctl(fd, EVIOCGID, &id);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(axes)), axes);

        // Xbox gamepads over Bluetooth have pedals as triggers, and their Z axis is the right stick
        const bool hasPedals = hasAxis(ABS_BRAKE) && hasAxis(ABS_GAS);
        if (hasPedals || hasAxis(ABS_RX))
        {
            leftTrigger  = hasPedals ? ABS_BRAKE : ABS_Z;
            rightTrigger = hasPedals ? ABS_GAS : ABS_RZ;
        }
    }

    GamepadDevice::~GamepadDevice()
    {
        close(fd);
    }

    bool GamepadDevice::isFromSteam() const
    {
        return id.vendor == VENDOR_VALVE && id.product == PRODUCT_STEAM_GAMEPAD;
    }

    bool GamepadDevice::hasAxis(int axis) const
    {
        return axis >= 0 && hasBit(axes, axis);
    }

    // From -1 to 1, or 0 if it doesn't have this axis
    float GamepadDevice::readAxis(int axis) const
    {
        input_absinfo info = {};
        if (!hasAxis(axis) || ioctl(fd, EVIOCGABS(axis), &info) < 0 || info.maximum <= info.minimum)
            return 0.0f;
        return 2.0f * (info.value - info.minimum) / (info.maximum - info.minimum) - 1.0f;
    }

    GamepadDevice::KeyBits GamepadDevice::readKeyBits()
    {
        KeyBits keys = {};
        if (ioctl(fd, EVIOCGKEY(sizeof(keys)), keys.data()) >= 0)
            return keys;

        connected = errno != ENODEV;
        return {};
    }

    GamepadButtons GamepadDevice::readKeys()
    {
        const KeyBits keys = readKeyBits();

        // Sony and Nintendo use the code for the position, all others the one for the letter
        const bool     usesPosition = id.vendor == VENDOR_SONY || id.vendor == VENDOR_NINTENDO;
        GamepadButtons buttons      = 0;
        if (hasBit(keys.data(), usesPosition ? BTN_WEST : BTN_X))
            buttons |= GamepadButton::X;
        if (hasBit(keys.data(), usesPosition ? BTN_NORTH : BTN_Y))
            buttons |= GamepadButton::Y;
        for (const auto& [button, code] : BUTTON_CODES)
            if (hasBit(keys.data(), code))
                buttons |= button;

        used |= buttons != 0;
        return buttons;
    }

    GamepadButtons GamepadDevice::readAxisButtons() const
    {
        const float    hatX    = readAxis(ABS_HAT0X);
        const float    hatY    = readAxis(ABS_HAT0Y);
        GamepadButtons buttons = 0;
        buttons |= readAxis(leftTrigger) > 0.0f ? GamepadButton::L2 : 0;
        buttons |= readAxis(rightTrigger) > 0.0f ? GamepadButton::R2 : 0;
        buttons |= hatY < -0.5f ? GamepadButton::UP : 0;
        buttons |= hatY > 0.5f ? GamepadButton::DOWN : 0;
        buttons |= hatX < -0.5f ? GamepadButton::LEFT : 0;
        buttons |= hatX > 0.5f ? GamepadButton::RIGHT : 0;
        return buttons;
    }

    bool GamepadDevice::areHeld(GamepadButtons buttons)
    {
        const GamepadButtons missing = buttons & ~readKeys();
        if (!connected || missing & ~AXIS_BUTTONS)
            return false;
        return !missing || !(missing & ~readAxisButtons());
    }

    bool GamepadDevice::setBlocked(bool isBlocked)
    {
        return ioctl(fd, EVIOCGRAB, isBlocked ? 1 : 0) == 0;
    }

    bool GamepadDevice::isTriggerReleased(int axis) const
    {
        return !hasAxis(axis) || readAxis(axis) < MAX_TRIGGER_AT_REST;
    }

    bool GamepadDevice::areButtonsReleased()
    {
        const KeyBits keys = readKeyBits();
        return std::ranges::none_of(keys, [](uint8_t bits) { return bits; }) && isTriggerReleased(leftTrigger) && isTriggerReleased(rightTrigger);
    }

    bool GamepadDevice::isAtRest()
    {
        const auto isInMiddle = [this](int axis) { return axis == leftTrigger || axis == rightTrigger || std::abs(readAxis(axis)) < MAX_STICK_AT_REST; };
        return areButtonsReleased() && std::ranges::all_of(AXES_WITH_MIDDLE, isInMiddle);
    }

    GamepadState GamepadDevice::getState()
    {
        const GamepadButtons keys = readKeys();
        if (!connected)
            return GamepadState();
        return {true, keys | readAxisButtons(), readAxis(ABS_X), readAxis(ABS_Y)};
    }
} // namespace vkBasalt
