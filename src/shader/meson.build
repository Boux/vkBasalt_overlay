shader_src = [
    'cas.frag.glsl',
    'deband.frag.glsl',
    'dls.frag.glsl',
    'full_screen_triangle.vert.glsl',
    'fxaa.frag.glsl',
    'hud_canvas.frag.glsl',
    'hud_input.frag.glsl',
    'hud_mask.frag.glsl',
    'lut.frag.glsl',
    'smaa_blend.frag.glsl',
    'smaa_blend.vert.glsl',
    'smaa_edge_color.frag.glsl',
    'smaa_edge_luma.frag.glsl',
    'smaa_edge.vert.glsl',
    'smaa_neighbor.frag.glsl',
    'smaa_neighbor.vert.glsl',
]

glsl_compiler = find_program('glslangValidator')
glsl_generator = generator(glsl_compiler,
    output    : [ '@BASENAME@.h' ],
    arguments : [ '-V', '-x', '@INPUT@', '-o', '@OUTPUT@' ])

# For games that change the colors after the HUD
glsl_colors_generator = generator(glsl_compiler,
    output    : [ '@BASENAME@_colors.h' ],
    arguments : [ '-V', '-x', '-DCHANGES_COLORS', '@INPUT@', '-o', '@OUTPUT@' ])

shader_include = [glsl_generator.process(shader_src), glsl_colors_generator.process('hud_canvas.frag.glsl')]
