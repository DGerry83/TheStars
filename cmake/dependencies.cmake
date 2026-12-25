include_guard(GLOBAL)

set(THESTARS_IMGUI_VERSION "v1.93.1")
set(THESTARS_IMGUI_COMMIT "1ddd7ee13d12cf2663ca175141e38398fab39711")
set(THESTARS_NLOHMANN_JSON_VERSION "v3.12.0")
set(THESTARS_NLOHMANN_JSON_COMMIT "55f93686c01528224f448c19128836e7df245f72")

function(thestars_acquire_nlohmann_json)
    include(FetchContent)
    FetchContent_Declare(
        nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG ${THESTARS_NLOHMANN_JSON_COMMIT}
        GIT_SHALLOW FALSE
        SOURCE_SUBDIR thestars_headers_only
    )
    FetchContent_MakeAvailable(nlohmann_json)

    set(nlohmann_include_dir "${nlohmann_json_SOURCE_DIR}/include")
    if(NOT EXISTS "${nlohmann_include_dir}/nlohmann/json.hpp")
        message(FATAL_ERROR "nlohmann/json.hpp not found under ${nlohmann_include_dir}")
    endif()

    set(THESTARS_NLOHMANN_JSON_INCLUDE_DIR "${nlohmann_include_dir}" PARENT_SCOPE)
endfunction()

function(thestars_acquire_imgui)
    if(NOT WIN32 OR TARGET TheStarsImGui)
        return()
    endif()

    include(FetchContent)
    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG ${THESTARS_IMGUI_COMMIT}
        GIT_SHALLOW FALSE
        SOURCE_SUBDIR thestars_no_cmake_subdir
    )
    FetchContent_MakeAvailable(imgui)

    foreach(required_file
        imgui.h
        imgui.cpp
        imgui_draw.cpp
        imgui_tables.cpp
        imgui_widgets.cpp
        backends/imgui_impl_win32.h
        backends/imgui_impl_win32.cpp
        backends/imgui_impl_dx11.h
        backends/imgui_impl_dx11.cpp
    )
        if(NOT EXISTS "${imgui_SOURCE_DIR}/${required_file}")
            message(FATAL_ERROR "Dear ImGui pinned source missing ${required_file} under ${imgui_SOURCE_DIR}")
        endif()
    endforeach()

    if(NOT THESTARS_FXC_EXECUTABLE OR NOT EXISTS "${THESTARS_FXC_EXECUTABLE}")
        find_program(THESTARS_FXC_EXECUTABLE NAMES fxc.exe fxc DOC "DirectX Shader Compiler (fxc)")
    endif()
    if(NOT THESTARS_FXC_EXECUTABLE OR NOT EXISTS "${THESTARS_FXC_EXECUTABLE}")
        message(FATAL_ERROR "fxc.exe is required to compile precompiled Dear ImGui DX11 shaders")
    endif()

    set(imgui_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/imgui")
    file(MAKE_DIRECTORY "${imgui_gen_dir}")
    set(imgui_vs_hlsl "${imgui_gen_dir}/ImGui.vert.hlsl")
    set(imgui_ps_hlsl "${imgui_gen_dir}/ImGui.pixel.hlsl")
    set(imgui_vs_content [==[cbuffer vertexBuffer : register(b0)
{
  float4x4 ProjectionMatrix;
};
struct VS_INPUT
{
  float2 pos : POSITION;
  float4 col : COLOR0;
  float2 uv  : TEXCOORD0;
};
struct PS_INPUT
{
  float4 pos : SV_POSITION;
  float4 col : COLOR0;
  float2 uv  : TEXCOORD0;
};
PS_INPUT main(VS_INPUT input)
{
  PS_INPUT output;
  output.pos = mul( ProjectionMatrix, float4(input.pos.xy, 0.0f, 1.0f));
  output.col = input.col;
  output.uv  = input.uv;
  return output;
}
]==])
    set(imgui_ps_content [==[struct PS_INPUT
{
  float4 pos : SV_POSITION;
  float4 col : COLOR0;
  float2 uv  : TEXCOORD0;
};
sampler sampler0;
Texture2D texture0;
float4 main(PS_INPUT input) : SV_Target
{
  float4 out_col = input.col * texture0.Sample(sampler0, input.uv);
  return out_col;
}
]==])
    foreach(hlsl_path_var IN ITEMS imgui_vs_hlsl imgui_ps_hlsl)
        if(hlsl_path_var STREQUAL "imgui_vs_hlsl")
            set(content_var imgui_vs_content)
        else()
            set(content_var imgui_ps_content)
        endif()
        set(existing "")
        if(EXISTS "${${hlsl_path_var}}")
            file(READ "${${hlsl_path_var}}" existing)
        endif()
        if(NOT existing STREQUAL "${${content_var}}")
            file(WRITE "${${hlsl_path_var}}" "${${content_var}}")
        endif()
    endforeach()

    set(imgui_vs_cso "${imgui_gen_dir}/ImGui.vert.cso")
    set(imgui_ps_cso "${imgui_gen_dir}/ImGui.pixel.cso")
    set(imgui_vs_header "${imgui_gen_dir}/ImGuiVert.fxc.h")
    set(imgui_ps_header "${imgui_gen_dir}/ImGuiPixel.fxc.h")
    add_custom_command(
        OUTPUT "${imgui_vs_cso}" "${imgui_vs_header}" "${imgui_ps_cso}" "${imgui_ps_header}"
        COMMAND "${THESTARS_FXC_EXECUTABLE}"
            /nologo /WX /O3 /T vs_4_0 /E main
            /Fo "${imgui_vs_cso}" /Fh "${imgui_vs_header}" /Vn TheStarsImGuiVertShader
            "${imgui_vs_hlsl}"
        COMMAND "${THESTARS_FXC_EXECUTABLE}"
            /nologo /WX /O3 /T ps_4_0 /E main
            /Fo "${imgui_ps_cso}" /Fh "${imgui_ps_header}" /Vn TheStarsImGuiPixelShader
            "${imgui_ps_hlsl}"
        DEPENDS "${imgui_vs_hlsl}" "${imgui_ps_hlsl}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/dependencies.cmake"
        COMMENT "fxc precompiled Dear ImGui DX11 shaders (vs_4_0/ps_4_0)"
        VERBATIM
    )
    add_custom_target(TheStarsImGuiShaders DEPENDS "${imgui_vs_cso}" "${imgui_vs_header}" "${imgui_ps_cso}" "${imgui_ps_header}")

    set(local_dx11_backend "${CMAKE_CURRENT_SOURCE_DIR}/src/Infrastructure/Generator/ImGuiDx11Backend.cpp")
    add_library(TheStarsImGui STATIC
        "${imgui_SOURCE_DIR}/imgui.cpp"
        "${imgui_SOURCE_DIR}/imgui_draw.cpp"
        "${imgui_SOURCE_DIR}/imgui_tables.cpp"
        "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
        "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp"
        "${local_dx11_backend}"
    )
    add_dependencies(TheStarsImGui TheStarsImGuiShaders)
    set_source_files_properties("${local_dx11_backend}" PROPERTIES OBJECT_DEPENDS "${imgui_vs_header};${imgui_ps_header}")
    target_compile_features(TheStarsImGui PUBLIC cxx_std_20)
    target_include_directories(
        TheStarsImGui
        PUBLIC
            "${imgui_SOURCE_DIR}"
            "${imgui_SOURCE_DIR}/backends"
        PRIVATE
            "${imgui_gen_dir}"
    )
    target_compile_definitions(TheStarsImGui PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD _WIN32_WINNT=0x0A00)
    target_link_libraries(TheStarsImGui PRIVATE d3d11 dxgi)
    if(MSVC)
        target_compile_options(TheStarsImGui PRIVATE /EHsc /W3 /permissive-)
    endif()
endfunction()
