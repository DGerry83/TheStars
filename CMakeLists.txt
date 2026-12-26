cmake_minimum_required(VERSION 3.28)

project(TheStars VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(cmake/dependencies.cmake)
thestars_acquire_nlohmann_json()

file(GLOB_RECURSE THESTARS_CORE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/Core/*.cpp")
add_library(TheStarsCore STATIC ${THESTARS_CORE_SOURCES})
add_library(TheStars::Core ALIAS TheStarsCore)
set_target_properties(TheStarsCore PROPERTIES EXPORT_NAME Core)
target_compile_features(TheStarsCore PUBLIC cxx_std_20)
target_include_directories(
    TheStarsCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
if(MSVC)
    target_compile_options(TheStarsCore PRIVATE /W4 /permissive- /EHsc)
endif()

file(GLOB_RECURSE THESTARS_APPLICATION_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/Application/*.cpp")
add_library(TheStarsApplication STATIC ${THESTARS_APPLICATION_SOURCES})
add_library(TheStars::Application ALIAS TheStarsApplication)
set_target_properties(TheStarsApplication PROPERTIES EXPORT_NAME Application)
target_compile_features(TheStarsApplication PUBLIC cxx_std_20)
target_link_libraries(TheStarsApplication PUBLIC TheStarsCore)
target_include_directories(
    TheStarsApplication
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
if(MSVC)
    target_compile_options(TheStarsApplication PRIVATE /W4 /permissive- /EHsc)
endif()

file(GLOB_RECURSE THESTARS_INFRASTRUCTURE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/Infrastructure/*.cpp")
list(FILTER THESTARS_INFRASTRUCTURE_SOURCES EXCLUDE REGEX "/Rendering/D3D11/")
list(FILTER THESTARS_INFRASTRUCTURE_SOURCES EXCLUDE REGEX "/Generator/")
add_library(TheStarsInfrastructure STATIC ${THESTARS_INFRASTRUCTURE_SOURCES})
add_library(TheStars::Infrastructure ALIAS TheStarsInfrastructure)
set_target_properties(TheStarsInfrastructure PROPERTIES EXPORT_NAME Infrastructure)
target_compile_features(TheStarsInfrastructure PUBLIC cxx_std_20)
target_link_libraries(TheStarsInfrastructure PUBLIC TheStarsCore TheStarsApplication)
if(WIN32)
    target_link_libraries(TheStarsInfrastructure PRIVATE windowscodecs ole32 TheStarsD3D11)
endif()
target_include_directories(
    TheStarsInfrastructure
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    PRIVATE
        $<BUILD_INTERFACE:${THESTARS_NLOHMANN_JSON_INCLUDE_DIR}>
)
if(MSVC)
    target_compile_options(TheStarsInfrastructure PRIVATE /W4 /permissive- /EHsc)
endif()

if(WIN32)
    file(GLOB_RECURSE THESTARS_D3D11_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/Infrastructure/Rendering/D3D11/*.cpp")
    add_library(TheStarsD3D11 STATIC ${THESTARS_D3D11_SOURCES})
    add_library(TheStars::D3D11 ALIAS TheStarsD3D11)
    set_target_properties(TheStarsD3D11 PROPERTIES EXPORT_NAME D3D11)
    target_compile_features(TheStarsD3D11 PUBLIC cxx_std_20)
    target_link_libraries(TheStarsD3D11 PUBLIC TheStarsCore d3d11 dxgi)
    target_include_directories(
        TheStarsD3D11
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    )
    if(MSVC)
        target_compile_options(TheStarsD3D11 PRIVATE /W4 /permissive- /EHsc)
    endif()

    include(cmake/shaders.cmake)
    thestars_add_star_splat_shaders(TheStarsD3D11)
    thestars_add_classic_shaders(TheStarsD3D11)
    thestars_add_soft_hdr_shaders(TheStarsD3D11)
    thestars_acquire_imgui()

    file(GLOB_RECURSE THESTARS_GENERATOR_INFRASTRUCTURE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/Infrastructure/Generator/*.cpp")
    list(FILTER THESTARS_GENERATOR_INFRASTRUCTURE_SOURCES EXCLUDE REGEX "/ImGuiDx11Backend\\.cpp$")
    add_executable(TheStarsGenerator
        src/main.cpp
        src/Composition.cpp
        ${THESTARS_GENERATOR_INFRASTRUCTURE_SOURCES}
    )
    target_compile_features(TheStarsGenerator PRIVATE cxx_std_20)
    target_link_libraries(TheStarsGenerator PRIVATE TheStarsApplication TheStarsInfrastructure TheStarsD3D11 TheStarsImGui ole32 comdlg32 shell32 windowscodecs)
    target_include_directories(
        TheStarsGenerator
        PRIVATE
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    )
    target_compile_definitions(
        TheStarsGenerator
        PRIVATE
            _WIN32_WINNT=0x0A00
            THESTARS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    if(MSVC)
        target_compile_options(TheStarsGenerator PRIVATE /W4 /permissive- /EHsc)
    endif()

    add_executable(TheStarsGenerate tools/generate_catalog.cpp)
    target_compile_features(TheStarsGenerate PRIVATE cxx_std_20)
    target_link_libraries(TheStarsGenerate PRIVATE TheStarsCore TheStarsApplication TheStarsInfrastructure)
    if(MSVC)
        target_compile_options(TheStarsGenerate PRIVATE /W4 /permissive- /EHsc)
    endif()

    add_executable(TheStarsBenchmark
        tools/benchmark/main.cpp
        tools/benchmark/benchmark_io.cpp
        tools/benchmark/benchmark_capture.cpp
        tools/benchmark/benchmark_capture.h
    )
    target_compile_features(TheStarsBenchmark PRIVATE cxx_std_20)
    target_link_libraries(TheStarsBenchmark PRIVATE TheStarsCore TheStarsApplication TheStarsInfrastructure TheStarsD3D11)
    target_compile_definitions(TheStarsBenchmark PRIVATE THESTARS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(MSVC)
        target_compile_options(TheStarsBenchmark PRIVATE /W4 /permissive- /EHsc)
    endif()

    add_subdirectory(examples/MinimalD3D11)
endif()

if(BUILD_TESTING AND TARGET TheStarsGenerator)
    add_subdirectory(tests)
endif()

include(cmake/packaging.cmake)
