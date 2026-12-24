add_test(NAME Generator.Version COMMAND $<TARGET_FILE:TheStarsGenerator> --version)
set_tests_properties(Generator.Version PROPERTIES PASS_REGULAR_EXPRESSION "TheStars Generator 0\\.1\\.0")

find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
add_test(
    NAME Python.Smoke
    COMMAND
        ${CMAKE_COMMAND} -E env "PYTHONPATH=${PROJECT_SOURCE_DIR}/tools"
        ${Python3_EXECUTABLE} -m unittest discover
        -s ${PROJECT_SOURCE_DIR}/tests/Python.Tests
        -p test_*.py
)

file(GLOB CORE_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Core.Tests/*.cpp")
foreach(test_source IN LISTS CORE_TEST_SOURCES)
    get_filename_component(test_name "${test_source}" NAME_WE)
    add_executable("${test_name}" "${test_source}")
    target_link_libraries("${test_name}" PRIVATE TheStars::Core)
    target_compile_features("${test_name}" PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options("${test_name}" PRIVATE /W4 /permissive- /EHsc)
    endif()
    add_test(NAME "Core.${test_name}" COMMAND $<TARGET_FILE:${test_name}>)
endforeach()

file(GLOB INFRASTRUCTURE_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Infrastructure.Tests/*.cpp")
foreach(test_source IN LISTS INFRASTRUCTURE_TEST_SOURCES)
    get_filename_component(test_name "${test_source}" NAME_WE)
    add_executable("${test_name}" "${test_source}")
    target_link_libraries("${test_name}" PRIVATE TheStars::Infrastructure TheStars::Core)
    target_compile_features("${test_name}" PRIVATE cxx_std_20)
    target_compile_definitions("${test_name}" PRIVATE THESTARS_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data")
    if(MSVC)
        target_compile_options("${test_name}" PRIVATE /W4 /permissive- /EHsc)
    endif()
    add_test(NAME "Infrastructure.${test_name}" COMMAND $<TARGET_FILE:${test_name}>)
endforeach()

file(GLOB APPLICATION_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Application.Tests/*.cpp")
foreach(test_source IN LISTS APPLICATION_TEST_SOURCES)
    get_filename_component(test_name "${test_source}" NAME_WE)
    add_executable("${test_name}" "${test_source}")
    target_link_libraries("${test_name}" PRIVATE TheStars::Application TheStars::Core)
    target_compile_features("${test_name}" PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options("${test_name}" PRIVATE /W4 /permissive- /EHsc)
    endif()
    add_test(NAME "Application.${test_name}" COMMAND $<TARGET_FILE:${test_name}>)
endforeach()
