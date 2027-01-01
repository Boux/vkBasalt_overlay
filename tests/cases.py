"""Everything that compare.py checks. The options of the game are explained in game/options.hpp."""

from dataclasses import dataclass, field

MANY_DRAWS = "--small-draws=5000"


@dataclass(frozen=True)
class Case:
    name: str
    effects: tuple[str, ...] = ()
    config: dict = field(default_factory=dict)
    settings: dict = field(default_factory=dict)
    game: tuple[str, ...] = ()
    changes_picture: bool = True  # Otherwise the picture has to be the same as without vkBasalt
    needs_options: bool = True  # Every option in config and settings has to change the picture, otherwise the case doesn't test it

    @property
    def is_limited_by_cpu(self):
        return MANY_DRAWS in self.game


HUD_DETECTION = {"hudDetection": "true"}
DEPTH_CAPTURE = {"depthCapture": "on"}
MASK_HUD = {"maskHud": "true"}
OBJECTS = "--passes=objects"
SUBPASSES = "--passes=subpasses"
UNITY = (SUBPASSES, "--hud=next-subpass", "--hud-depth", "--direct", "--jobs")  # Unity 6 with Vulkan
ALL_PLACES = "--submit=before-cover,before-hud,in-hud,after-hud"

BUILT_IN = [
    Case("cas", ("cas",)),
    Case("cas-sharp", ("cas",), {"cas.casSharpness": "1.0"}),
    Case("dls", ("dls",)),
    Case("dls-settings", ("dls",), {"dls.dlsSharpness": "1.0", "dls.dlsDenoise": "0.8"}),
    Case("fxaa", ("fxaa",)),
    Case("fxaa-settings", ("fxaa",), {"fxaa.fxaaQualitySubpix": "0.2", "fxaa.fxaaQualityEdgeThreshold": "0.3"}),
    Case("smaa", ("smaa",)),
    Case("smaa-color", ("smaa",), {"smaa.smaaEdgeDetection": "color", "smaa.smaaMaxSearchSteps": "8"}),
    Case("deband", ("deband",)),
    Case("deband-settings", ("deband",), {"deband.debandRange": "40", "deband.debandAvgdiff": "20", "deband.debandIterations": "2"}),
    Case("lut-cube", ("lut",), {"lut.lutFile": "{effects}/textures/lut.cube"}),
    Case("lut-png", ("lut",), {"lut.lutFile": "{effects}/textures/lut.png"}),
]

RESHADE = [
    Case("parameters-defaults", ("parameters",), changes_picture=False),
    Case("parameters-numbers", ("parameters",), {"parameters.Brightness": "0.7", "parameters.Tint[0]": "1.2", "parameters.Tint[2]": "0.5", "parameters.Levels": "9"}),
    Case("parameters-choices", ("parameters",), {"parameters.Mode": "1", "parameters.Mirror": "true", "parameters.Shift[0]": "30", "parameters.Shift[1]": "-20"}),
    Case("parameters-definition", ("parameters",), {"parameters@SWAP_CHANNELS": "1"}),
    Case("constants-defaults", ("constants",)),
    Case("constants-changed", ("constants",), {"constants.First": "0.5", "constants.Steps[1]": "3", "constants.Last[2]": "0.9"}),
    Case("definitions", ("definitions",)),
    Case("include-search", ("include-search",)),
    Case("include-order", ("include-order",)),
    Case("uniforms", ("uniforms",)),
    Case("language", ("language",)),
    Case("functions", ("functions",)),
    Case("corrections", ("corrections",)),
    Case("passes-1", ("passes",)),
    Case("passes-2", ("passes",), {"passes.technique": "TwoPasses"}),
    Case("passes-3", ("passes",), {"passes.technique": "ThreePasses"}),
    Case("passes-4", ("passes",), {"passes.technique": "FourPasses"}),
    Case("passes-techniques", ("passes",), {"passes.technique": "ThreePasses:OnePass:TwoPasses"}),
    Case("targets", ("targets",)),
    Case("newer-targets", ("newer-targets",)),
    Case("formats", ("formats",)),
    Case("vertices", ("vertices",)),
    Case("skipped-pixels", ("skipped-pixels",)),
    Case("skipped-pixels-cleared", ("skipped-pixels",), {"skipped-pixels.technique": "Cleared"}),
    Case("skipped-pixels-hidden", ("skipped-pixels",), {"skipped-pixels.technique": "Hidden"}),
    Case("blending", ("blending",)),
    Case("blend-modes", ("blend-modes",)),
    Case("stencil", ("stencil",)),
    Case("textures", ("textures",)),
    Case("texture-order", ("texture-order",)),
    Case("sampling", ("sampling",)),
    Case("srgb", ("srgb",)),
    Case("history", ("history",)),
    Case("compute-chain", ("compute",)),
    Case("compute-chain-changed", ("compute",), {"compute.Strength": "0.9"}),
    *(Case(f"compute-{name.lower()}", ("compute",), {"compute.technique": name}) for name in ("Levels", "Histogram", "History", "Functions")),
    Case("dimensions-volume", ("dimensions",)),
    *(Case(f"dimensions-{name.lower()}", ("dimensions",), {"dimensions.technique": name}) for name in ("Line", "Files")),
    Case("compute-formats", ("compute-formats",)),
    Case("saved-picture-1", ("saved-picture",)),
    Case("saved-picture-2", ("saved-picture",), {"saved-picture.technique": "SaveAfterTwo"}),
    Case("saved-picture-3", ("saved-picture",), {"saved-picture.technique": "SaveAfterThree"}),
    Case("techniques-default", ("techniques",)),
    Case("techniques-several", ("techniques",), {"techniques.technique": "Invert:Prepare:HalfPrepared"}),
    Case("techniques-none", ("techniques",), {"techniques.technique": "none"}, changes_picture=False),
    Case("techniques-unseen", ("techniques",), {"techniques.technique": "Prepare"}, changes_picture=False),
    Case("techniques-timeout", ("techniques-timeout",), {"techniques-timeout.technique": "Once:Long:FlashBefore:Check:FlashAfter"}, changes_picture=False),
    Case("techniques-enabled", ("techniques-enabled",), {"techniques-enabled.technique": "ShowMirrored"}),
]

SEVERAL = [
    Case("no-effects", changes_picture=False),
    Case("chain-2", ("cas", "passes")),
    Case("chain-3", ("smaa", "targets", "cas")),
    Case("chain-6", ("fxaa", "passes", "srgb", "dls", "history", "cas"), {"passes.technique": "TwoPasses"}),
    Case("chain-same", ("parameters", "cas", "parameters.2", "cas.2"), {"parameters.Mode": "1", "parameters.2.Mirror": "true", "cas.2.casSharpness": "1.0"}),
    Case("chain-disabled", ("cas", "passes", "srgb"), {"disabledEffects": "passes"}),
    Case("chain-all-disabled", ("cas", "passes"), {"disabledEffects": "cas:passes"}, changes_picture=False),
]

SWAPCHAIN = [
    *(Case(f"srgb-screen-{name}", (name,), game=("--format=srgb",)) for name in ("cas", "dls", "fxaa", "smaa", "deband", "targets", "blending", "srgb")),
    Case("srgb-screen-lut", ("lut",), {"lut.lutFile": "{effects}/textures/lut.cube"}, game=("--format=srgb",)),
    Case("new-swapchain", ("smaa", "passes", "targets"), game=("--new-swapchain=100",)),
    Case("new-swapchain-compute", ("compute", "passes"), game=("--new-swapchain=100",)),
    Case("resize", ("smaa", "passes", "targets"), game=("--resize=100",)),
]


def hud_case(name, *game, effects=("passes",), changes_picture=True, needs_options=True, **config):
    return Case(f"hud-{name}", effects, MASK_HUD | config, HUD_DETECTION, game, changes_picture, needs_options)


HUD = [
    Case("hud-not-masked", ("passes",), settings=HUD_DETECTION, needs_options=False),
    hud_case("masked"),
    hud_case("masked-without-canvas", effectsBehindHud="false"),
    hud_case("no-effects", effects=(), changes_picture=False),
    hud_case("chain", effects=("smaa", "passes", "cas")),
    hud_case("srgb-screen", "--format=srgb"),
    hud_case("none", "--hud=none", needs_options=False),
    hud_case("two-passes", "--hud=two-passes"),
    hud_case("own-pass", "--hud=own-pass"),
    hud_case("menu", "--menu"),
    hud_case("many-draws", "--hud-draws=300"),
    *(hud_case(name, f"--hud-commands={name}") for name in ("clear", "query", "alpha")),
    hud_case("submit-before", "--submit=before-hud"),
    hud_case("submit-inside", "--submit=in-hud"),
    hud_case("submit-everywhere", ALL_PLACES),
    hud_case("submit-own-pass", ALL_PLACES, "--hud=own-pass"),
    hud_case("submit-without-canvas", ALL_PLACES, effectsBehindHud="false"),
    hud_case("upside-down", "--upside-down"),
    hud_case("draw-last", "--draw-last"),
    hud_case("gamma", "--color-change=gamma", "--still"),
    hud_case("gamma-moving", "--color-change=gamma"),
    hud_case("gamma-without-canvas", "--color-change=gamma", "--still", effectsBehindHud="false"),
    hud_case("gamma-upside-down", "--color-change=gamma", "--still", "--upside-down"),
    hud_case("brightness", "--color-change=brightness", "--still"),
    hud_case("dark-corners", "--color-change=dark-corners", "--still"),
    hud_case("saturation", "--color-change=saturation", "--still"),
    hud_case("gamma-not-adjusted", "--color-change=gamma", "--still", adjustToColorCorrection="false"),
    hud_case("new-swapchain", "--new-swapchain=100"),
    hud_case("resize", "--resize=100"),
    hud_case("objects", OBJECTS),
    hud_case("objects-own-pass", OBJECTS, "--hud=own-pass"),
    hud_case("objects-query", OBJECTS, "--hud-commands=query"),
    hud_case("objects-submit", OBJECTS, ALL_PLACES),
    hud_case("objects-gamma", OBJECTS, "--color-change=gamma", "--still"),
    hud_case("panels", "--panels=small"),
    hud_case("panels-without-canvas", "--panels=small", effectsBehindHud="false"),
    hud_case("panels-objects", "--panels=small", OBJECTS),
    hud_case("panels-submit", "--panels=small", ALL_PLACES),
    hud_case("panels-same-shader", "--panels=same-shader"),
    hud_case("panels-query", "--panels=small", "--hud-commands=query"),
    hud_case("panels-loading", "--panels=loading"),
    hud_case("imageless", "--passes=imageless"),
    hud_case("subpasses", SUBPASSES, "--hud=own-pass"),
    hud_case("subpasses-next", SUBPASSES, "--hud=next-subpass"),
    hud_case("subpasses-next-gamma", SUBPASSES, "--hud=next-subpass", "--color-change=gamma", "--still"),
    hud_case("direct", "--direct"),
    hud_case("direct-objects", OBJECTS, "--direct"),
    hud_case("depth-not-kept", "--hud-depth"),
    hud_case("depth-not-kept-objects", OBJECTS, "--hud-depth"),
    hud_case("jobs", OBJECTS, "--jobs", "--hud=own-pass"),
    hud_case("unity", *UNITY),
    hud_case("unity-srgb", *UNITY, "--format=srgb"),
    hud_case("grid", "--grid"),
    hud_case("grid-own-pass", "--grid", "--hud=own-pass"),
    hud_case("grid-shadows", "--grid", "--shadows"),
    hud_case("shadows", "--shadows"),
    hud_case("none-shadows", "--shadows", "--hud=none", needs_options=False),
]


def depth_case(name, *game, effects=("depth",), settings=DEPTH_CAPTURE, **config):
    return Case(f"depth-{name}", effects, config, settings, game)


DEPTH = [
    depth_case("off", settings={}),
    depth_case("normal"),
    depth_case("reversed", "--depth=reversed"),
    depth_case("compute", **{"depth.technique": "ComputeDepth"}),
    depth_case("weapon", "--weapon"),
    depth_case("weapon-reversed", "--weapon", "--depth=reversed"),
    depth_case("chain", effects=("cas", "depth", "passes")),
    depth_case("masked-hud", maskHud="true"),
    depth_case("in-function", effects=("depth-functions",), **{"depth-functions.technique": "WithDepth"}),
    depth_case("resize", "--resize=100"),
    depth_case("objects-weapon", OBJECTS, "--weapon"),
    depth_case("imageless-weapon", "--passes=imageless", "--weapon"),
    depth_case("subpasses", SUBPASSES),
    depth_case("subpasses-weapon", SUBPASSES, "--weapon"),
    depth_case("unity", *UNITY, maskHud="true"),
]

DRAWS = [
    Case("draws-no-effects", game=(MANY_DRAWS,), changes_picture=False),
    Case("draws-hud-not-masked", ("passes",), settings=HUD_DETECTION, game=(MANY_DRAWS,), needs_options=False),
    hud_case("draws-masked", MANY_DRAWS),
    depth_case("draws", MANY_DRAWS),
    depth_case("draws-masked-hud", MANY_DRAWS, maskHud="true"),
]

CASES = [*BUILT_IN, *RESHADE, *SEVERAL, *SWAPCHAIN, *HUD, *DEPTH, *DRAWS]

# compare.py --speed only measures these, because it takes about 8 seconds for each
SPEED_NAMES = [
    "no-effects",
    *("cas", "dls", "fxaa", "smaa", "deband", "lut-cube"),
    *("passes-4", "chain-6", "chain-all-disabled"),
    *("hud-masked", "hud-masked-without-canvas", "hud-gamma", "hud-many-draws", "hud-objects"),
    *("depth-normal", "depth-weapon"),
    *(case.name for case in DRAWS),
]
SPEED_CASES = [next(case for case in CASES if case.name == name) for name in SPEED_NAMES]
