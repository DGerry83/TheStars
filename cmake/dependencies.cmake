include_guard(GLOBAL)

set(THESTARS_IMGUI_VERSION "v1.93.1")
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
