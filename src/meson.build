subdir('shader')
subdir('reshade')

imgui_src = [
    'imgui/imgui.cpp',
    'imgui/imgui_draw.cpp',
    'imgui/imgui_tables.cpp',
    'imgui/imgui_widgets.cpp',
    'imgui/backends/imgui_impl_vulkan.cpp',
    'imgui/file_dialog/ImGuiFileDialog.cpp',
]

overlay_src = [
    'overlay/effect_history.cpp',
    'overlay/gamepad_navigation.cpp',
    'overlay/held_button.cpp',
    'overlay/help_marker.cpp',
    'overlay/highlighted_effects.cpp',
    'overlay/imgui_overlay.cpp',
    'overlay/tab_list.cpp',
    'overlay/tab_mover.cpp',
    'overlay/top_window.cpp',
    'overlay/view_add_effects.cpp',
    'overlay/view_configs.cpp',
    'overlay/view_debug.cpp',
    'overlay/view_diagnostics.cpp',
    'overlay/view_effect_menu.cpp',
    'overlay/view_effect_times.cpp',
    'overlay/view_effects_help.cpp',
    'overlay/view_frame_list.cpp',
    'overlay/view_gamepad_shortcut.cpp',
    'overlay/view_missing_effect.cpp',
    'overlay/view_pasted_preset.cpp',
    'overlay/view_patch_notes.cpp',
    'overlay/view_settings.cpp',
    'overlay/view_shader_manager.cpp',
    'overlay/view_shader_test.cpp',
    'overlay/view_undo.cpp',
    'overlay/view_main.cpp',
    'overlay/window_mover.cpp',
    'overlay/configs/config_row.cpp',
    'overlay/file_browser/browser_history.cpp',
    'overlay/file_browser/browser_places.cpp',
    'overlay/file_browser/file_browser.cpp',
    'overlay/screen_keyboard/key_grid.cpp',
    'overlay/screen_keyboard/screen_keyboard.cpp',
    'overlay/params/field_editor.cpp',
    'overlay/params/items_field.cpp',
    'overlay/params/number_field.cpp',
    'overlay/params/param_list.cpp',
    'overlay/params/fields/field_bool.cpp',
    'overlay/params/fields/field_float.cpp',
    'overlay/params/fields/field_floatvec.cpp',
    'overlay/params/fields/field_int.cpp',
    'overlay/params/fields/field_intvec.cpp',
    'overlay/params/fields/field_string.cpp',
    'overlay/params/fields/field_techniques.cpp',
    'overlay/params/fields/field_uint.cpp',
    'overlay/params/fields/field_uintvec.cpp',
]

vkBasalt_src = [
    'basalt.cpp',
    'buffer.cpp',
    'clipboard.cpp',
    'clipboard_owner.cpp',
    'command_buffer.cpp',
    'config.cpp',
    'config_effects.cpp',
    'config_serializer.cpp',
    'settings_manager.cpp',
    'descriptor_set.cpp',
    'effect_timer.cpp',
    'effects/effect.cpp',
    'effects/effect_blit.cpp',
    'effects/effect_hud_input.cpp',
    'effects/effect_hud_mask.cpp',
    'effects/effect_multi_image.cpp',
    'effects/effect_registry.cpp',
    'effects/effect_reshade.cpp',
    'effects/effect_simple.cpp',
    'effects/effect_transfer.cpp',
    'effects/builtin/builtin_effects.cpp',
    'effects/builtin/effect_cas.cpp',
    'effects/builtin/effect_deband.cpp',
    'effects/builtin/effect_dls.cpp',
    'effects/builtin/effect_fxaa.cpp',
    'effects/builtin/effect_lut.cpp',
    'effects/builtin/effect_smaa.cpp',
    'effects/passes/compute_pass.cpp',
    'effects/passes/graphics_pass.cpp',
    'effects/passes/reshade_conversions.cpp',
    'depth_finder/depth_commands.cpp',
    'depth_finder/depth_copy.cpp',
    'depth_finder/depth_finder.cpp',
    'depth_finder/depth_input.cpp',
    'reshade_parser.cpp',
    'reshade_preset.cpp',
    'fake_swapchain.cpp',
    'frame_recorder/frame_list.cpp',
    'frame_recorder/frame_recorder.cpp',
    'frame_recorder/hooks.cpp',
    'frame_recorder/tracked_objects.cpp',
    'format.cpp',
    'framebuffer.cpp',
    'gamepad/gamepad_blocker.cpp',
    'gamepad/gamepad_device.cpp',
    'gamepad/gamepad_input.cpp',
    'gamepad/gamepad_state.cpp',
    'graphics_pipeline.cpp',
    'hud_finder/color_change.cpp',
    'hud_finder/color_correction.cpp',
    'hud_finder/color_curve_buffer.cpp',
    'hud_finder/command_buffers.cpp',
    'hud_finder/draw_state.cpp',
    'hud_finder/effect_input.cpp',
    'hud_finder/effect_output.cpp',
    'hud_finder/flip_finder.cpp',
    'hud_finder/hud_canvas.cpp',
    'hud_finder/hud_commands.cpp',
    'hud_finder/hud_copy.cpp',
    'hud_finder/hud_finder.cpp',
    'hud_finder/image_comparison.cpp',
    'hud_finder/image_history.cpp',
    'hud_finder/masked_input.cpp',
    'hud_finder/panel_commands.cpp',
    'hud_finder/panel_finder.cpp',
    'hud_finder/restarted_rendering.cpp',
    'hud_finder/upright_copy.cpp',
    'image.cpp',
    'image_view.cpp',
    'ini_file.cpp',
    'keyboard_input.cpp',
    'layer_loading.cpp',
    'logger.cpp',
    'logical_swapchain.cpp',
    'lut_cube.cpp',
    'memory.cpp',
    'patch_notes.cpp',
    'queue.cpp',
    'running_game.cpp',
    'renderpass.cpp',
    'reshade_uniforms.cpp',
    'sampler.cpp',
    'shader.cpp',
    'shader_folders.cpp',
    'shader_packages/download.cpp',
    'shader_packages/shader_downloader.cpp',
    'shader_packages/shader_package.cpp',
    'shader_packages/zip_file.cpp',
    'skip_search.cpp',
    'stb_image.c',
    'stb_image_resize.c',
    'util.cpp',
    'vkdispatch.cpp',
    'wayland_clipboard.cpp',
    'wayland_clipboard_offer.cpp',
    'wayland_connection.cpp',
    'wayland_data_control.cpp',
    'wayland_input_cover.cpp',
    'wayland_invisible_surface.cpp',
    'wayland_keyboard.cpp',
    'wayland_own_display.cpp',
    'wayland_pointer.cpp',
    'wayland_refocus.cpp',
    'wayland_surface_size.cpp',
]

x11_dep = dependency('x11')
xi_dep = dependency('xi')
thread_dep = dependency('threads')
wayland_dep = dependency('wayland-client')
xkbcommon_dep = dependency('xkbcommon')

wayland_scanner = find_program('wayland-scanner')
wayland_protocols_dir = dependency('wayland-protocols').get_variable('pkgdatadir')
wayland_protocols = {
    'ext-data-control-v1': meson.current_source_dir() / 'protocols', # only in wayland-protocols since 1.39
    'relative-pointer-unstable-v1': 'unstable/relative-pointer',
    'single-pixel-buffer-v1': 'staging/single-pixel-buffer',
    'viewporter': 'stable/viewporter',
    'wlr-layer-shell-unstable-v1': meson.current_source_dir() / 'protocols', # not part of wayland-protocols
    'xdg-output-unstable-v1': 'unstable/xdg-output',
    'xdg-shell': 'stable/xdg-shell', # used by wlr-layer-shell
}

wayland_protocol_src = []
foreach name, dir : wayland_protocols
    xml = wayland_protocols_dir / dir / name + '.xml'
    wayland_protocol_src += custom_target(name + '-header',
        input : xml, output : name + '-client-protocol.h', command : [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
    wayland_protocol_src += custom_target(name + '-code',
        input : xml, output : name + '-protocol.c', command : [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
endforeach

conf_paths = configuration_data()
conf_paths.set_quoted('SYSCONFDIR', join_paths(get_option('prefix'), get_option('sysconfdir')))
conf_paths.set_quoted('DATADIR', join_paths(get_option('prefix'), get_option('datadir')))

configure_file(output: 'config_paths.hpp',
               configuration : conf_paths)

# The same as pkgver in the AUR packages
build_number = vcs_tag(
    command : ['sh', '-c', 'count=$(git rev-list --count HEAD) && hash=$(git rev-parse --short HEAD) && echo "r$count.$hash"'],
    fallback : 'unknown build',
    input : 'build_number.hpp.in',
    output : 'build_number.hpp',
)

# X11/X.h library contains many definitions (e.g. None)
# which conflicts with the rest codebase with with Meson --unity=on option
x11_display_lib = static_library('x11_display', 'x11_display.cpp')
clipboard_x11_lib = static_library('clipboard_x11', 'clipboard_x11.cpp')
keyboard_input_x11_lib = static_library('keyboard_input_x11', 'keyboard_input_x11.cpp', dependencies : [xkbcommon_dep])
mouse_input_lib = static_library('mouse_input', 'mouse_input.cpp')
input_blocker_lib = static_library('input_blocker', 'input_blocker.cpp', dependencies : [thread_dep])
game_window_lib = static_library('game_window', 'game_window.cpp')

imgui_inc = include_directories('imgui')
overlay_inc = include_directories('overlay')
effects_inc = include_directories('effects')
effects_builtin_inc = include_directories('effects/builtin')
effects_params_inc = include_directories('effects/params')

shared_library(meson.project_name().to_lower(),
    vkBasalt_src, overlay_src, imgui_src, shader_include, wayland_protocol_src, build_number,
    link_with: [x11_display_lib, clipboard_x11_lib, keyboard_input_x11_lib, mouse_input_lib, input_blocker_lib, game_window_lib],
    include_directories : [vkBasalt_include_path, imgui_inc, overlay_inc, effects_inc, effects_builtin_inc, effects_params_inc],
    cpp_args : ['-DIMGUI_IMPL_VULKAN_NO_PROTOTYPES'],
    dependencies : [x11_dep, xi_dep, thread_dep, wayland_dep, xkbcommon_dep, reshade_dep],
    gnu_symbol_visibility: 'hidden',
    install : true,
    install_dir : lib_dir)
