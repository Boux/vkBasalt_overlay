#pragma once

#include <cstdint>
#include <set>
#include <string>

// What the game does differently than a simple game. Every option is one thing that a real game did to us.
struct Options
{
    uint32_t              frames       = 200;
    uint32_t              measure      = 0;           // Goes on for this many milliseconds after the last frame, and prints how fast it was
    std::string           format       = "unorm";     // Of the swapchain: unorm or srgb
    std::string           passes       = "dynamic";   // dynamic (vkCmdBeginRendering), objects, imageless or subpasses, see passes.hpp
    std::string           hud          = "one-pass";  // none, one-pass, two-passes, own-pass (without the copy of the world), or
                                                      // next-subpass (the same, but in the pass of that copy. Needs subpasses)
    std::set<std::string> hudCommands;                // Between the draws of the HUD: clear, query, or alpha (a mask in the alpha channel)
    uint32_t              hudDraws     = 0;           // How many small ones there are in the HUD, like letters
    std::string           panels       = "none";      // Opaque rectangles in the HUD: none, small, same-shader (as the world's copy),
                                                      // or loading (none after a quarter of the frames, one covers the world after half)
    std::string           colorChange  = "none";      // After the HUD: none, gamma, brightness, dark-corners or saturation
    std::string           depth        = "normal";    // normal or reversed
    std::set<std::string> submit;                     // Where a new command buffer starts: before-cover, before-hud, in-hud or after-hud
    uint32_t              smallDraws   = 0;           // How many there are in the world. With thousands, the CPU takes longer than the GPU
    uint32_t              newSwapchain = 0;           // The frame that replaces the swapchain
    uint32_t              resize       = 0;           // The same, with another size
    bool                  hasMenu      = false;       // Something see-through over the whole screen
    bool                  hasWeapon    = false;       // Clears the depth in the middle of the pass, and draws something close
    bool                  isUpsideDown = false;       // Until the last draw, like Unity
    bool                  drawsLast    = false;       // Something on top of the finished image, like the Steam overlay
    bool                  isDirect     = false;       // The HUD is drawn on the swapchain image, and there's no color change
    bool                  hasHudDepth  = false;       // The passes of the HUD have a depth and stencil image too, but it's not kept
    bool                  hasJobs      = false;       // Other command buffers draw the HUD and the copy of the world (secondary ones)
    bool                  hasGrid      = false;       // The copy of the world is drawn as many small rectangles, like Unreal can do it
    bool                  hasShadows   = false;       // Draws them on an image with only one color, on top of something that covers it
    bool                  isStill      = false;

    static Options read(int argc, char** argv);
};
