#include "scene.hpp"

#include <map>
#include <ranges>

namespace
{
    const std::map<std::string, int32_t> COLOR_CHANGES = {{"none", 0}, {"gamma", 1}, {"brightness", 2}, {"dark-corners", 3}, {"saturation", 4}};

    constexpr auto UNDEFINED = vk::ImageLayout::eUndefined;
    constexpr auto TEXTURE   = vk::ImageLayout::eShaderReadOnlyOptimal;
    constexpr int  SOFT      = 1;
    constexpr int  STRIPES   = 2;

    constexpr int UNREAL_GRID = 3840;  // 32x20 rectangles
} // namespace

Scene::Target::Target(const Gpu& gpu, const Painter& painter, vk::Extent2D extent)
    : image(gpu, Painter::COLOR_FORMAT, extent, painter.getUsage(Painter::COLOR_FORMAT)), texture(painter.makeTexture(image.view))
{
}

Scene::Scene(const Gpu& gpu, const Options& options, const Swapchain& swapchain)
    : options(options),
      swapchain(swapchain),
      extent(swapchain.extent),
      painter(gpu, options, swapchain.format),
      depth(gpu, Painter::DEPTH_FORMAT, extent, painter.getUsage(Painter::DEPTH_FORMAT)),
      hudDepth(gpu, Painter::HUD_DEPTH_FORMAT, extent, painter.getUsage(Painter::HUD_DEPTH_FORMAT)),
      shadows(gpu, Painter::SHADOW_FORMAT, extent, painter.getUsage(Painter::SHADOW_FORMAT)),
      world(gpu, painter, extent),
      withHud(gpu, painter, extent),
      colored(gpu, painter, extent),
      query(gpu.device, vk::QueryPoolCreateInfo{.queryType = vk::QueryType::eOcclusion, .queryCount = 2})
{
}

void Scene::draw(Commands& commands, uint32_t swapchainIndex, uint32_t frame) const
{
    drawWorld(commands, options.isStill ? 0 : frame * 0.013f);
    if (options.hasShadows)
        drawShadows(commands);
    drawScreen(commands, getScreen(swapchainIndex), frame);
    if (options.isDirect)
        return;

    changeColors(commands);
    copyToSwapchain(commands, swapchainIndex);
}

Scene::Screen Scene::getScreen(uint32_t swapchainIndex) const
{
    if (options.isDirect)
        return {swapchain.getImage(swapchainIndex), {swapchain.getView(swapchainIndex), swapchain.format, extent, true}};
    return {withHud.image.image, {withHud.image.view, withHud.image.format, extent, true}};
}

void Scene::drawWorld(Commands& commands, float offset) const
{
    commands.setLayout(world.image.image, UNDEFINED, getPassLayout());
    commands.setLayout(depth.image, UNDEFINED, vk::ImageLayout::eDepthStencilAttachmentOptimal, vk::ImageAspectFlagBits::eDepth);
    painter.beginPass(commands, {world.image.view, world.image.format, extent}, vk::AttachmentLoadOp::eDontCare, depth.view);
    painter.draw(commands, painter.sky, {.depth = painter.getDepth(1), .offset = offset});

    for (const int i : std::views::iota(0, 5))
        drawBox(commands,
                painter.box,
                {.rect  = {0.1f + i * 0.15f, 0.2f + i * 0.08f, 0.2f, 0.4f},
                 .color = {0.2f + i * 0.15f, 0.5f, 0.9f - i * 0.15f, 1},
                 .depth = painter.getDepth(0.999f - i * 0.004f)});

    for (const uint32_t i : std::views::iota(0u, options.smallDraws))
        drawBox(commands,
                painter.box,
                {.rect  = {0.1f + i % 100 * 0.008f, 0.1f + i / 100 * 0.01f, 0.002f, 0.004f},
                 .color = {0.9f, 0.9f, 0.2f, 1},
                 .depth = painter.getDepth(0.95f)});

    if (options.hasWeapon)
    {
        painter.clearDepth(commands, extent);
        drawBox(commands, painter.box, {.rect = {0.6f, 0.6f, 0.2f, 0.2f}, .color = {0.8f, 0.1f, 0.1f, 1}, .depth = painter.getDepth(0.9f)});
    }
    painter.endPass(commands);
    commands.setLayout(world.image.image, getPassLayout(), TEXTURE);
}

void Scene::drawShadows(Commands& commands) const
{
    commands.setLayout(shadows.image, UNDEFINED, painter.getLayout(shadows.format));
    painter.beginPass(commands, {shadows.view, shadows.format, extent}, vk::AttachmentLoadOp::eDontCare);
    painter.draw(commands, painter.light, {});
    drawBox(commands, painter.shadow, {.rect = {0.3f, 0.3f, 0.4f, 0.4f}, .color = {0, 0, 0, 0.5f}});
    painter.endPass(commands);
}

void Scene::beginHudPass(Commands& commands, const Screen& screen, vk::AttachmentLoadOp loadOp) const
{
    if (options.hasHudDepth)
        commands.setLayout(hudDepth.image, UNDEFINED, vk::ImageLayout::eDepthStencilAttachmentOptimal, getAspects(hudDepth.format));
    painter.beginPass(commands, screen.target, loadOp, options.hasHudDepth ? *hudDepth.view : nullptr);
}

void Scene::keepLayout(Commands& commands, const Screen& screen) const
{
    const vk::ImageLayout layout = painter.getLayout(screen.target.format);
    commands.setLayout(screen.image, layout, layout);
}

void Scene::restartHudPass(Commands& commands, const Screen& screen) const
{
    painter.endPass(commands);
    keepLayout(commands, screen);
    beginHudPass(commands, screen, vk::AttachmentLoadOp::eLoad);
}

void Scene::startNextCommandBuffer(Commands& commands, const Screen& screen, const std::string& place, bool isInPass) const
{
    if (!options.submit.contains(place))
        return;

    if (isInPass)
        painter.endPass(commands);
    keepLayout(commands, screen);
    commands.startNext();
    if (isInPass)
        beginHudPass(commands, screen, vk::AttachmentLoadOp::eLoad);
}

void Scene::drawScreen(Commands& commands, const Screen& screen, uint32_t frame) const
{
    commands->resetQueryPool(query, 0, 2);
    commands.setLayout(screen.image, UNDEFINED, painter.getLayout(screen.target.format));
    startNextCommandBuffer(commands, screen, "before-cover", false);
    beginHudPass(commands, screen, vk::AttachmentLoadOp::eClear);
    painter.draw(commands, painter.copy, {.gridVertices = options.hasGrid ? UNREAL_GRID : 0}, world.texture);
    if (isLoading(frame))
        drawPanel(commands, {.color = {0.3f, 0.4f, 0.6f, 1}});

    if (options.hud == "own-pass")
        restartHudPass(commands, screen);
    if (options.hud == "next-subpass")
        painter.startHudSubpass(commands, extent);
    startNextCommandBuffer(commands, screen, "before-hud", true);
    if (options.hud != "none" && !isLoading(frame))
        drawFirstHudPart(commands);
    if (options.hud == "two-passes")
        restartHudPass(commands, screen);
    startNextCommandBuffer(commands, screen, "in-hud", true);
    if (hasPanels(frame))
        drawPanels(commands, screen);
    if (options.hud != "none")
        drawSecondHudPart(commands);

    painter.endPass(commands);
    startNextCommandBuffer(commands, screen, "after-hud", false);
    commands.setLayout(screen.image, painter.getLayout(screen.target.format), options.isDirect ? vk::ImageLayout::ePresentSrcKHR : TEXTURE);
}

void Scene::drawBox(const Commands& commands, vk::Pipeline pipeline, Draw draw) const
{
    draw.isFlipped = options.isUpsideDown;
    painter.draw(commands, pipeline, draw);
}

void Scene::drawFirstHudPart(const Commands& commands) const
{
    if (options.hasMenu)
        drawBox(commands, painter.hud, {.color = {0, 0, 0, 0.6f}});
    drawBox(commands, painter.hud, {.rect = {0.05f, 0.05f, 0.4f, 0.2f}, .color = {0.05f, 0.1f, 0.2f, 0.5f}});
    drawBox(commands, painter.hud, {.rect = {0.07f, 0.1f, 0.3f, 0.05f}, .color = {0.3f, 1, 0.5f, 1}, .pattern = STRIPES});
    drawBox(commands, painter.hud, {.rect = {0.6f, 0.1f, 0.2f, 0.2f}, .color = {0.8f, 0.6f, 0.2f, 1}});
}

void Scene::drawPanel(const Commands& commands, Draw draw) const
{
    if (options.panels != "same-shader")
        return drawBox(commands, painter.panel, draw);
    draw.isFlipped = options.isUpsideDown;
    painter.draw(commands, painter.copy, draw, world.texture);
}

// Every panel starts a new pass, because games read the image before that to blur it
void Scene::drawPanels(Commands& commands, const Screen& screen) const
{
    const bool isInQuery = options.hudCommands.contains("query");
    restartHudPass(commands, screen);
    if (isInQuery)
        commands->beginQuery(query, 1, {});
    drawPanel(commands, {.rect = {0.3f, 0.3f, 0.2f, 0.12f}, .color = {0.1f, 0.3f, 0.3f, 1}, .change = 2});
    if (isInQuery)
        commands->endQuery(query, 1);
    drawBox(commands, painter.hud, {.rect = {0.32f, 0.34f, 0.16f, 0.04f}, .color = {1, 1, 1, 0.9f}, .pattern = STRIPES});
    restartHudPass(commands, screen);
    drawPanel(commands, {.rect = {0.72f, 0.4f, 0.2f, 0.12f}, .color = {0.4f, 0.2f, 0.3f, 1}, .change = 2});
    drawBox(commands, painter.hud, {.rect = {0.74f, 0.44f, 0.16f, 0.04f}, .color = {1, 1, 1, 0.9f}, .pattern = STRIPES});
}

void Scene::addHudCommands(const Commands& commands) const
{
    if (options.hudCommands.contains("clear"))
        painter.clearColor(commands, {{int(extent.width / 10), int(extent.height / 2)}, {extent.width / 8, extent.height / 12}});

    if (options.hudCommands.contains("alpha"))
    {
        drawBox(commands, painter.mask, {.rect = {0.2f, 0.4f, 0.3f, 0.2f}, .color = {0, 0, 0, 0.3f}});
        drawBox(commands, painter.masked, {.rect = {0.1f, 0.35f, 0.3f, 0.2f}, .color = {0.2f, 0.4f, 1, 1}});
    }

    if (options.hudCommands.contains("query"))
    {
        commands->beginQuery(query, 0, {});
        drawBox(commands, painter.hud, {.rect = {0.3f, 0.35f, 0.1f, 0.1f}, .color = {0.9f, 0.3f, 0.1f, 0.7f}});
        commands->endQuery(query, 0);
    }
}

void Scene::drawSecondHudPart(const Commands& commands) const
{
    addHudCommands(commands);
    for (const uint32_t i : std::views::iota(0u, options.hudDraws))
        drawBox(commands, painter.hud, {.rect = {0.05f + i % 40 * 0.02f, 0.3f + i / 40 * 0.02f, 0.015f, 0.015f}, .color = {1, 1, 1, 0.8f}});
    drawBox(commands, painter.hud, {.rect = {0.55f, 0.6f, 0.4f, 0.1f}, .color = {0, 0, 0, 0.6f}, .pattern = SOFT});
    drawBox(commands, painter.glow, {.rect = {0.1f, 0.7f, 0.3f, 0.15f}, .color = {0.3f, 0.2f, 0.1f, 1}});
    drawBox(commands, painter.hud, {.rect = {0.48f, 0.45f, 0.04f, 0.08f}, .color = {1, 1, 1, 1}, .pattern = STRIPES});
}

void Scene::changeColors(Commands& commands) const
{
    commands.setLayout(colored.image.image, UNDEFINED, getPassLayout());
    painter.beginPass(commands, {colored.image.view, colored.image.format, extent}, vk::AttachmentLoadOp::eDontCare);
    painter.draw(commands, painter.changeColors, {.change = COLOR_CHANGES.at(options.colorChange)}, withHud.texture);
    painter.endPass(commands);
    commands.setLayout(colored.image.image, getPassLayout(), TEXTURE);
}

void Scene::copyToSwapchain(Commands& commands, uint32_t index) const
{
    const vk::ImageLayout layout = painter.getLayout(swapchain.format);
    commands.setLayout(swapchain.getImage(index), UNDEFINED, layout);
    painter.beginPass(commands, {swapchain.getView(index), swapchain.format, extent}, vk::AttachmentLoadOp::eDontCare);
    painter.draw(commands, painter.copyToScreen, {.isFlipped = options.isUpsideDown}, colored.texture);
    if (options.drawsLast)
        painter.draw(commands, painter.drawOnScreen, {.rect = {0.8f, 0.8f, 0.15f, 0.15f}, .color = {0.2f, 0.7f, 0.9f, 1}});
    painter.endPass(commands);
    commands.setLayout(swapchain.getImage(index), layout, vk::ImageLayout::ePresentSrcKHR);
}
