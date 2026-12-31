#pragma once

#include "painter.hpp"
#include "swapchain.hpp"

// Draws a frame in the order of a real game: the world, the HUD, a color change, and then the copy to the screen
class Scene
{
public:
    Scene(const Gpu& gpu, const Options& options, const Swapchain& swapchain);

    void draw(Commands& commands, uint32_t swapchainIndex, uint32_t frame) const;

private:
    struct Target
    {
        Target(const Gpu& gpu, const Painter& painter, vk::Extent2D extent);

        Image                   image;
        vk::raii::DescriptorSet texture;
    };

    // What the world is copied to before the HUD is drawn on it
    struct Screen
    {
        vk::Image  image;
        PassTarget target;
    };

    Screen getScreen(uint32_t swapchainIndex) const;

    void drawWorld(Commands& commands, float offset) const;
    void drawShadows(Commands& commands) const;
    void drawScreen(Commands& commands, const Screen& screen, uint32_t frame) const;
    void drawFirstHudPart(const Commands& commands) const;
    bool isLoading(uint32_t frame) const { return options.panels == "loading" && frame >= options.frames / 2; }
    bool hasPanels(uint32_t frame) const { return options.panels != "none" && (options.panels != "loading" || frame < options.frames / 4); }
    void drawPanels(Commands& commands, const Screen& screen) const;
    void drawPanel(const Commands& commands, Draw draw) const;
    void drawSecondHudPart(const Commands& commands) const;
    void addHudCommands(const Commands& commands) const;
    void drawBox(const Commands& commands, vk::Pipeline pipeline, Draw draw) const;
    void changeColors(Commands& commands) const;
    void copyToSwapchain(Commands& commands, uint32_t index) const;

    void beginHudPass(Commands& commands, const Screen& screen, vk::AttachmentLoadOp loadOp) const;
    void restartHudPass(Commands& commands, const Screen& screen) const;
    void keepLayout(Commands& commands, const Screen& screen) const;
    vk::ImageLayout getPassLayout() const { return painter.getLayout(Painter::COLOR_FORMAT); }
    void startNextCommandBuffer(Commands& commands, const Screen& screen, const std::string& place, bool isInPass) const;

    const Options&      options;
    const Swapchain&    swapchain;
    vk::Extent2D        extent;
    Painter             painter;
    Image               depth;
    Image               hudDepth;
    Image               shadows;
    Target              world;
    Target              withHud;
    Target              colored;  // The same after the color change
    vk::raii::QueryPool query;
};
