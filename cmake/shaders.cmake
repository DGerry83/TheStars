include_guard(GLOBAL)

include(CMakeParseArguments)

set(THESTARS_SHADER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
set(THESTARS_SHADER_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")

if(WIN32)
    find_program(THESTARS_FXC_EXECUTABLE NAMES fxc.exe fxc DOC "DirectX Shader Compiler (fxc)")

    if(NOT THESTARS_FXC_EXECUTABLE)
        get_filename_component(thestars_kits_root10
            "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots;KitsRoot10]" ABSOLUTE)
        if(thestars_kits_root10)
            file(GLOB thestars_fxc_candidates LIST_DIRECTORIES FALSE
                "${thestars_kits_root10}/bin/*/x64/fxc.exe")
            if(thestars_fxc_candidates)
                list(SORT thestars_fxc_candidates COMPARE NATURAL ORDER DESCENDING)
                list(GET thestars_fxc_candidates 0 thestars_fxc_fallback)
                set(THESTARS_FXC_EXECUTABLE "${thestars_fxc_fallback}" CACHE FILEPATH "DirectX Shader Compiler (fxc)" FORCE)
            endif()
        endif()
    endif()

    if(NOT THESTARS_FXC_EXECUTABLE OR NOT EXISTS "${THESTARS_FXC_EXECUTABLE}")
        message(FATAL_ERROR "fxc.exe was not found on PATH or in Windows Kits bin directories; set THESTARS_FXC_EXECUTABLE")
    endif()
    message(STATUS "TheStars fxc compiler: ${THESTARS_FXC_EXECUTABLE}")
endif()

function(thestars_write_file_if_different file_path content)
    set(tmp_path "${file_path}.tmp")
    file(WRITE "${tmp_path}" "${content}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${tmp_path}" "${file_path}"
        RESULT_VARIABLE copy_result)
    file(REMOVE "${tmp_path}")
    if(NOT copy_result EQUAL 0)
        message(FATAL_ERROR "Failed to write generated shader file ${file_path} (rc=${copy_result})")
    endif()
endfunction()

# Compiles one HLSL shader with fxc to SM 5.0 bytecode (.cso), C array header (.fxc.h), and asm listing (.asm).
function(thestars_compile_hlsl)
    cmake_parse_arguments(ARG "" "BASENAME;SOURCE;PROFILE;ENTRY;ARRAY_SYMBOL" "" ${ARGN})
    foreach(required_var BASENAME SOURCE PROFILE ENTRY ARRAY_SYMBOL)
        if(NOT ARG_${required_var})
            message(FATAL_ERROR "thestars_compile_hlsl missing required argument ${required_var}")
        endif()
    endforeach()

    if(NOT WIN32)
        message(FATAL_ERROR "thestars_compile_hlsl requires Windows fxc toolchain")
    endif()

    file(MAKE_DIRECTORY "${THESTARS_SHADER_BINARY_DIR}")

    set(cso_path "${THESTARS_SHADER_BINARY_DIR}/${ARG_BASENAME}.cso")
    set(fxc_header_path "${THESTARS_SHADER_BINARY_DIR}/${ARG_BASENAME}.fxc.h")
    set(asm_path "${THESTARS_SHADER_BINARY_DIR}/${ARG_BASENAME}.asm")
    set(hlsli_dep "${THESTARS_SHADER_SOURCE_DIR}/ShaderLayout.hlsli")

    add_custom_command(
        OUTPUT "${cso_path}" "${fxc_header_path}" "${asm_path}"
        COMMAND "${THESTARS_FXC_EXECUTABLE}"
            /nologo /WX /O3
            /T "${ARG_PROFILE}"
            /E "${ARG_ENTRY}"
            /I "${THESTARS_SHADER_SOURCE_DIR}"
            /Fo "${cso_path}"
            /Fh "${fxc_header_path}"
            /Vn "${ARG_ARRAY_SYMBOL}"
            /Fc "${asm_path}"
            "${ARG_SOURCE}"
        DEPENDS "${ARG_SOURCE}" "${hlsli_dep}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/shaders.cmake"
        COMMENT "fxc ${ARG_PROFILE} ${ARG_SOURCE} -> ${cso_path}"
        VERBATIM
        COMMAND_EXPAND_LISTS
    )

    set(THESTARS_LAST_SHADER_CSO "${cso_path}" PARENT_SCOPE)
    set(THESTARS_LAST_SHADER_FXC_HEADER "${fxc_header_path}" PARENT_SCOPE)
    set(THESTARS_LAST_SHADER_ASM "${asm_path}" PARENT_SCOPE)
endfunction()

# Generates a C++ header/source pair exposing fxc-compiled arrays inside one namespace and attaches them to TARGET.
function(thestars_add_shader_bundle)
    cmake_parse_arguments(ARG "" "TARGET;BUNDLE_TARGET;NAMESPACE;HEADER_NAME;SOURCE_NAME" "SYMBOLS;ENTRY_POINTS;ENTRY_CONSTANTS;FXC_HEADERS;ARTIFACTS" ${ARGN})

    foreach(required_var TARGET BUNDLE_TARGET NAMESPACE HEADER_NAME SOURCE_NAME)
        if(NOT ARG_${required_var})
            message(FATAL_ERROR "thestars_add_shader_bundle missing required argument ${required_var}")
        endif()
    endforeach()

    list(LENGTH ARG_SYMBOLS symbol_count)
    list(LENGTH ARG_ENTRY_POINTS entry_count)
    list(LENGTH ARG_FXC_HEADERS header_count)
    if(NOT symbol_count EQUAL entry_count OR NOT symbol_count EQUAL header_count OR symbol_count EQUAL 0)
        message(FATAL_ERROR "thestars_add_shader_bundle SYMBOLS, ENTRY_POINTS, FXC_HEADERS must have equal non-zero lengths")
    endif()
    if(ARG_ENTRY_CONSTANTS)
        list(LENGTH ARG_ENTRY_CONSTANTS entry_constant_count)
        if(NOT entry_constant_count EQUAL symbol_count)
            message(FATAL_ERROR "ENTRY_CONSTANTS length must match SYMBOLS length when supplied")
        endif()
    else()
        set(ARG_ENTRY_CONSTANTS ${ARG_SYMBOLS})
        list(TRANSFORM ARG_ENTRY_CONSTANTS APPEND "EntryPoint")
    endif()

    set(bundle_dir "${THESTARS_SHADER_BINARY_DIR}")
    set(header_path "${bundle_dir}/${ARG_HEADER_NAME}")
    set(source_path "${bundle_dir}/${ARG_SOURCE_NAME}")

    set(header_content "#pragma once\n\n#include <cstddef>\n\nnamespace ${ARG_NAMESPACE}\n{\n")
    set(source_content "#include \"${ARG_HEADER_NAME}\"\n\nnamespace ${ARG_NAMESPACE}\n{\nusing BYTE = unsigned char;\n\n")

    math(EXPR last_index "${symbol_count} - 1")
    foreach(index RANGE ${last_index})
        list(GET ARG_SYMBOLS ${index} symbol)
        list(GET ARG_ENTRY_POINTS ${index} entry_point)
        list(GET ARG_ENTRY_CONSTANTS ${index} entry_constant)
        list(GET ARG_FXC_HEADERS ${index} fxc_header)
        get_filename_component(fxc_header_file_name "${fxc_header}" NAME)

        string(APPEND header_content "extern const unsigned char ${symbol}[];\n")
        string(APPEND header_content "extern const std::size_t ${symbol}Size;\n")
        string(APPEND header_content "inline constexpr char ${entry_constant}[] = \"${entry_point}\";\n")

        string(APPEND source_content "#include \"${fxc_header_file_name}\"\n")
    endforeach()
    string(STRIP "${header_content}" header_content)

    string(APPEND header_content "\n}\n")
    foreach(symbol IN LISTS ARG_SYMBOLS)
        string(APPEND source_content "const std::size_t ${symbol}Size = sizeof(${symbol});\n")
    endforeach()
    string(APPEND source_content "}\n")

    thestars_write_file_if_different("${header_path}" "${header_content}")
    thestars_write_file_if_different("${source_path}" "${source_content}")

    if(TARGET ${ARG_BUNDLE_TARGET})
        message(FATAL_ERROR "Shader bundle target ${ARG_BUNDLE_TARGET} already exists")
    endif()
    add_custom_target(${ARG_BUNDLE_TARGET} DEPENDS ${ARG_ARTIFACTS} ${ARG_FXC_HEADERS})

    target_sources(${ARG_TARGET} PRIVATE "${source_path}")
    target_include_directories(${ARG_TARGET} PRIVATE "${bundle_dir}")
    add_dependencies(${ARG_TARGET} ${ARG_BUNDLE_TARGET})
    set_source_files_properties("${source_path}" PROPERTIES OBJECT_DEPENDS "${ARG_FXC_HEADERS}")
endfunction()

function(thestars_add_star_splat_shaders target_name)
    thestars_compile_hlsl(
        BASENAME "StarSplat.vert"
        SOURCE "${THESTARS_SHADER_SOURCE_DIR}/StarSplat.vert.hlsl"
        PROFILE "vs_5_0"
        ENTRY "main"
        ARRAY_SYMBOL "kStarSplatVertexShader"
    )
    set(vs_cso "${THESTARS_LAST_SHADER_CSO}")
    set(vs_header "${THESTARS_LAST_SHADER_FXC_HEADER}")
    set(vs_asm "${THESTARS_LAST_SHADER_ASM}")

    thestars_compile_hlsl(
        BASENAME "StarSplat.pixel"
        SOURCE "${THESTARS_SHADER_SOURCE_DIR}/StarSplat.pixel.hlsl"
        PROFILE "ps_5_0"
        ENTRY "main"
        ARRAY_SYMBOL "kStarSplatPixelShader"
    )
    set(ps_cso "${THESTARS_LAST_SHADER_CSO}")
    set(ps_header "${THESTARS_LAST_SHADER_FXC_HEADER}")
    set(ps_asm "${THESTARS_LAST_SHADER_ASM}")

    thestars_compile_hlsl(
        BASENAME "StarSplatVisibility.compute"
        SOURCE "${THESTARS_SHADER_SOURCE_DIR}/StarSplatCompact.compute.hlsl"
        PROFILE "cs_5_0"
        ENTRY "Visibility"
        ARRAY_SYMBOL "kStarSplatVisibilityShader"
    )
    set(visibility_cso "${THESTARS_LAST_SHADER_CSO}")
    set(visibility_header "${THESTARS_LAST_SHADER_FXC_HEADER}")
    set(visibility_asm "${THESTARS_LAST_SHADER_ASM}")

    thestars_compile_hlsl(
        BASENAME "StarSplatScanBlocks.compute"
        SOURCE "${THESTARS_SHADER_SOURCE_DIR}/StarSplatCompact.compute.hlsl"
        PROFILE "cs_5_0"
        ENTRY "ScanBlocks"
        ARRAY_SYMBOL "kStarSplatScanBlocksShader"
    )
    set(scan_blocks_cso "${THESTARS_LAST_SHADER_CSO}")
    set(scan_blocks_header "${THESTARS_LAST_SHADER_FXC_HEADER}")
    set(scan_blocks_asm "${THESTARS_LAST_SHADER_ASM}")

    thestars_compile_hlsl(
        BASENAME "StarSplatScatter.compute"
        SOURCE "${THESTARS_SHADER_SOURCE_DIR}/StarSplatCompact.compute.hlsl"
        PROFILE "cs_5_0"
        ENTRY "Scatter"
        ARRAY_SYMBOL "kStarSplatScatterShader"
    )
    set(scatter_cso "${THESTARS_LAST_SHADER_CSO}")
    set(scatter_header "${THESTARS_LAST_SHADER_FXC_HEADER}")
    set(scatter_asm "${THESTARS_LAST_SHADER_ASM}")

    thestars_add_shader_bundle(
        TARGET "${target_name}"
        BUNDLE_TARGET "TheStarsShaders"
        NAMESPACE "TheStars"
        HEADER_NAME "StarSplatShaders.h"
        SOURCE_NAME "StarSplatShaders.cpp"
        SYMBOLS "kStarSplatVertexShader;kStarSplatPixelShader;kStarSplatVisibilityShader;kStarSplatScanBlocksShader;kStarSplatScatterShader"
        ENTRY_POINTS "main;main;Visibility;ScanBlocks;Scatter"
        ENTRY_CONSTANTS "kStarSplatVertexEntryPoint;kStarSplatPixelEntryPoint;kStarSplatVisibilityEntryPoint;kStarSplatScanBlocksEntryPoint;kStarSplatScatterEntryPoint"
        FXC_HEADERS "${vs_header};${ps_header};${visibility_header};${scan_blocks_header};${scatter_header}"
        ARTIFACTS "${vs_cso};${ps_cso};${visibility_cso};${scan_blocks_cso};${scatter_cso};${vs_asm};${ps_asm};${visibility_asm};${scan_blocks_asm};${scatter_asm};${vs_header};${ps_header};${visibility_header};${scan_blocks_header};${scatter_header}"
    )
endfunction()

function(thestars_add_classic_shaders target_name)
    thestars_compile_hlsl(
        BASENAME "Fullscreen.vert"
        SOURCE "${THESTARS_SHADER_SOURCE_DIR}/Fullscreen.hlsl"
        PROFILE "vs_5_0"
        ENTRY "main"
        ARRAY_SYMBOL "kFullscreenVertexShader"
    )
    set(fs_cso "${THESTARS_LAST_SHADER_CSO}")
    set(fs_header "${THESTARS_LAST_SHADER_FXC_HEADER}")
    set(fs_asm "${THESTARS_LAST_SHADER_ASM}")

    thestars_compile_hlsl(
        BASENAME "ClassicComposite.pixel"
        SOURCE "${THESTARS_SHADER_SOURCE_DIR}/ClassicComposite.hlsl"
        PROFILE "ps_5_0"
        ENTRY "main"
        ARRAY_SYMBOL "kClassicCompositePixelShader"
    )
    set(cc_cso "${THESTARS_LAST_SHADER_CSO}")
    set(cc_header "${THESTARS_LAST_SHADER_FXC_HEADER}")
    set(cc_asm "${THESTARS_LAST_SHADER_ASM}")

    thestars_add_shader_bundle(
        TARGET "${target_name}"
        BUNDLE_TARGET "TheStarsClassicShaders"
        NAMESPACE "TheStars"
        HEADER_NAME "ClassicShaders.h"
        SOURCE_NAME "ClassicShaders.cpp"
        SYMBOLS "kFullscreenVertexShader;kClassicCompositePixelShader"
        ENTRY_POINTS "main;main"
        ENTRY_CONSTANTS "kFullscreenVertexEntryPoint;kClassicCompositeEntryPoint"
        FXC_HEADERS "${fs_header};${cc_header}"
        ARTIFACTS "${fs_cso};${cc_cso};${fs_asm};${cc_asm};${fs_header};${cc_header}"
    )
endfunction()

function(thestars_add_soft_hdr_shaders target_name)
    set(soft_basenames "SoftPrefilter.pixel;BlurX.pixel;BlurY.pixel;SoftComposite.pixel")
    set(soft_files "SoftPrefilter.hlsl;BlurX.hlsl;BlurY.hlsl;SoftComposite.hlsl")
    set(soft_symbols "kSoftPrefilterPixelShader;kBlurXPixelShader;kBlurYPixelShader;kSoftCompositePixelShader")

    set(all_headers)
    set(all_artifacts)
    list(LENGTH soft_basenames soft_count)
    math(EXPR soft_last "${soft_count} - 1")
    foreach(index RANGE ${soft_last})
        list(GET soft_basenames ${index} base)
        list(GET soft_files ${index} file)
        list(GET soft_symbols ${index} sym)
        thestars_compile_hlsl(
            BASENAME "${base}"
            SOURCE "${THESTARS_SHADER_SOURCE_DIR}/${file}"
            PROFILE "ps_5_0"
            ENTRY "main"
            ARRAY_SYMBOL "${sym}"
        )
        list(APPEND all_headers "${THESTARS_LAST_SHADER_FXC_HEADER}")
        list(APPEND all_artifacts
            "${THESTARS_LAST_SHADER_CSO}"
            "${THESTARS_LAST_SHADER_FXC_HEADER}"
            "${THESTARS_LAST_SHADER_ASM}")
    endforeach()

    thestars_add_shader_bundle(
        TARGET "${target_name}"
        BUNDLE_TARGET "TheStarsSoftHdrShaders"
        NAMESPACE "TheStars"
        HEADER_NAME "SoftHdrShaders.h"
        SOURCE_NAME "SoftHdrShaders.cpp"
        SYMBOLS "${soft_symbols}"
        ENTRY_POINTS "main;main;main;main"
        ENTRY_CONSTANTS "kSoftPrefilterPixelEntryPoint;kBlurXPixelEntryPoint;kBlurYPixelEntryPoint;kSoftCompositePixelEntryPoint"
        FXC_HEADERS "${all_headers}"
        ARTIFACTS "${all_artifacts}"
    )
endfunction()
