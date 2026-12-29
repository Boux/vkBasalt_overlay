data_dir = get_option('datadir')

vulkan_layer_dir = join_paths(data_dir, 'vulkan', 'implicit_layer.d')

# The loader only reads one variable from each file, so ENABLE_VKBASALT needs its own.
# That one is turned off by the new variable, which leaves DISABLE_VKBASALT to src/layer_loading.cpp.
layer_files = {
    'vkBasalt-overlay.json' : {
        'name' : 'VK_LAYER_VKBASALT_OVERLAY_post_processing',
        'negotiate_function' : 'vkBasalt_Negotiate',
        'enable_variable' : 'ENABLE_VKBASALT_OVERLAY',
        'disable_variable' : 'DISABLE_VKBASALT_OVERLAY',
    },
    'vkBasalt-overlay-compat.json' : {
        'name' : 'VK_LAYER_VKBASALT_OVERLAY_compat',
        'negotiate_function' : 'vkBasalt_NegotiateCompat',
        'enable_variable' : 'ENABLE_VKBASALT',
        'disable_variable' : 'ENABLE_VKBASALT_OVERLAY',
    },
}

foreach file, values : layer_files
    configure_file(
        input : 'vkBasalt-overlay.json.in',
        output : file,
        configuration : values + {'ld_lib_dir_vkbasalt' : ld_lib_dir_vkbasalt},
        install : true,
        install_dir : vulkan_layer_dir,
    )
endforeach
