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
