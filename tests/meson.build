# Not part of the normal build, see README.md
project('vkBasalt-overlay-tests', 'cpp', default_options: ['cpp_std=c++20', 'warning_level=2', 'buildtype=debugoptimized'])

shader_generator = generator(find_program('glslangValidator'),
    output    : '@PLAINNAME@.h',
    arguments : ['-V', '--target-env', 'vulkan1.3', '--vn', '@EXTRA_ARGS@', '@INPUT@', '-o', '@OUTPUT@'])

shaders = []
foreach shader : ['copy.frag', 'hud.frag', 'rectangle.vert', 'world.frag']
    shaders += shader_generator.process('game/shaders' / shader, extra_args : shader.underscorify())
endforeach

executable('test-game',
    'game/commands.cpp',
    'game/gpu.cpp',
    'game/main.cpp',
    'game/measure.cpp',
    'game/options.cpp',
    'game/painter.cpp',
    'game/passes.cpp',
    'game/scene.cpp',
    'game/swapchain.cpp',
    shaders,
    cpp_args     : ['-DVULKAN_HPP_NO_STRUCT_CONSTRUCTORS', '-Wno-missing-field-initializers'],
    dependencies : dependency('vulkan'))
