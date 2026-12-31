#include "options.hpp"

#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>

namespace
{
    using Setter = std::function<void(const std::string&)>;

    Setter setText(std::string& option, const std::set<std::string>& allowed)
    {
        return [&option, allowed](const std::string& value) {
            if (!allowed.contains(value))
                throw std::runtime_error("unknown value " + value);
            option = value;
        };
    }

    Setter setList(std::set<std::string>& option, const std::set<std::string>& allowed)
    {
        return [&option, allowed](const std::string& value) {
            std::istringstream stream(value);
            for (std::string item; std::getline(stream, item, ',');)
            {
                std::string known;
                setText(known, allowed)(item);
                option.insert(known);
            }
        };
    }

    Setter setNumber(uint32_t& option)
    {
        return [&option](const std::string& value) { option = std::stoul(value); };
    }

    Setter turnOn(bool& option)
    {
        return [&option](const std::string&) { option = true; };
    }
} // namespace

Options Options::read(int argc, char** argv)
{
    Options                             options;
    const std::map<std::string, Setter> setters = {
        {"--frames", setNumber(options.frames)},
        {"--measure", setNumber(options.measure)},
        {"--format", setText(options.format, {"unorm", "srgb"})},
        {"--passes", setText(options.passes, {"dynamic", "objects", "imageless", "subpasses"})},
        {"--hud", setText(options.hud, {"none", "one-pass", "two-passes", "own-pass", "next-subpass"})},
        {"--hud-commands", setList(options.hudCommands, {"clear", "query", "alpha"})},
        {"--hud-draws", setNumber(options.hudDraws)},
        {"--panels", setText(options.panels, {"none", "small", "same-shader", "loading"})},
        {"--color-change", setText(options.colorChange, {"none", "gamma", "brightness", "dark-corners", "saturation"})},
        {"--depth", setText(options.depth, {"normal", "reversed"})},
        {"--submit", setList(options.submit, {"before-cover", "before-hud", "in-hud", "after-hud"})},
        {"--small-draws", setNumber(options.smallDraws)},
        {"--new-swapchain", setNumber(options.newSwapchain)},
        {"--resize", setNumber(options.resize)},
        {"--menu", turnOn(options.hasMenu)},
        {"--weapon", turnOn(options.hasWeapon)},
        {"--upside-down", turnOn(options.isUpsideDown)},
        {"--draw-last", turnOn(options.drawsLast)},
        {"--direct", turnOn(options.isDirect)},
        {"--hud-depth", turnOn(options.hasHudDepth)},
        {"--jobs", turnOn(options.hasJobs)},
        {"--grid", turnOn(options.hasGrid)},
        {"--shadows", turnOn(options.hasShadows)},
        {"--still", turnOn(options.isStill)},
    };

    for (int i = 1; i < argc; i++)
    {
        const std::string argument = argv[i];
        const size_t      equals   = argument.find('=');
        const auto        setter   = setters.find(argument.substr(0, equals));
        if (setter == setters.end())
            throw std::runtime_error("unknown option " + argument);
        setter->second(equals == std::string::npos ? "" : argument.substr(equals + 1));
    }
    return options;
}
