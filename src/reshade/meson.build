reshade_src = [
    'effect_codegen_spirv.cpp',
    'effect_expression.cpp',
    'effect_lexer.cpp',
    'effect_parser_exp.cpp',
    'effect_parser_stmt.cpp',
    'effect_preprocessor.cpp',
    'effect_symbol_table.cpp',
]


cpp_args_reshade = cpp.get_supported_arguments(['-Wno-unknown-pragmas', '-Wno-switch', '-Wno-unused-but-set-variable', '-Wno-range-loop-construct'])


reshade_lib = static_library('reshade', reshade_src,
    include_directories : vkBasalt_include_path,
    cpp_args : cpp_args_reshade,
    # broken shaders can fail its asserts, which would close the game in debug builds
    override_options : ['b_ndebug=true'],
    )

reshade_dep = declare_dependency(
    link_with : [ reshade_lib ])