add_test(NAME Generator.Version COMMAND $<TARGET_FILE:TheStarsGenerator> --version)
set_tests_properties(Generator.Version PROPERTIES PASS_REGULAR_EXPRESSION "TheStars Generator 0\\.1\\.0")

find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)

if(TARGET TheStarsGenerator)
    set(THESTARS_SHELL_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/generator_shell_smoke.py")
    file(GENERATE OUTPUT "${THESTARS_SHELL_SMOKE_SCRIPT}" CONTENT [==[
import subprocess
import sys
import tempfile
from pathlib import Path

exe = sys.argv[1]
expected_smoke = (
    "smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 "
    "minClientHeight=640 resizeVerified=1 blackVerified=1\n"
)


def run(args):
    result = subprocess.run([exe, *args], cwd=str(work), capture_output=True, text=True, timeout=30)
    leftovers = list(work.iterdir())
    if leftovers:
        raise SystemExit(f"CWD side effects after {args}: {[str(p) for p in leftovers]}")
    return result


with tempfile.TemporaryDirectory(prefix="thestars_c29_shell_") as temp_root:
    work = Path(temp_root)

    smoke = run(["--smoke"])
    if smoke.returncode != 0 or smoke.stdout != expected_smoke or smoke.stderr != "":
        raise SystemExit(
            f"--smoke failed: rc={smoke.returncode} stdout={smoke.stdout!r} stderr={smoke.stderr!r}"
        )

    version = run(["--version"])
    if version.returncode != 0 or version.stdout != "TheStars Generator 0.1.0\n" or version.stderr != "":
        raise SystemExit(
            f"--version mismatch: rc={version.returncode} stdout={version.stdout!r} stderr={version.stderr!r}"
        )

    invalid_cases = [
        ["--bogus"],
        ["--help"],
        ["-h"],
        ["--version", "extra"],
        ["--smoke", "extra"],
        ["extra"],
        [""],
    ]
    for args in invalid_cases:
        result = run(args)
        if result.returncode != 2 or result.stdout != "" or "Usage:" not in result.stderr or "TheStarsGenerator" not in result.stderr:
            raise SystemExit(
                f"invalid args {args} mismatch: rc={result.returncode} stdout={result.stdout!r} stderr={result.stderr!r}"
            )

print("Generator.ShellSmoke passed: smokeFrames=5 invalidCases=7 versionExact=1 cwdClean=1")
]==])
    add_test(
        NAME Generator.ShellSmoke
        COMMAND ${Python3_EXECUTABLE} "${THESTARS_SHELL_SMOKE_SCRIPT}" $<TARGET_FILE:TheStarsGenerator>
    )
    set_tests_properties(Generator.ShellSmoke PROPERTIES
        TIMEOUT 60
        PASS_REGULAR_EXPRESSION "Generator\\.ShellSmoke passed"
    )
endif()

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
    if(test_name STREQUAL "Win32InputTests" AND TARGET TheStarsImGui)
        target_sources("${test_name}" PRIVATE "${PROJECT_SOURCE_DIR}/src/Infrastructure/Generator/Win32InputRouter.cpp")
        target_link_libraries("${test_name}" PRIVATE TheStars::Core TheStarsImGui user32)
        target_include_directories("${test_name}" PRIVATE "${PROJECT_SOURCE_DIR}/src")
        target_compile_definitions("${test_name}" PRIVATE _WIN32_WINNT=0x0A00)
    elseif(test_name MATCHES "^D3D11.*Tests$" AND TARGET TheStars::D3D11)
        target_link_libraries("${test_name}" PRIVATE TheStars::D3D11 TheStars::Core)
        target_include_directories("${test_name}" PRIVATE "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>")
        if(test_name STREQUAL "D3D11RendererTests" OR test_name STREQUAL "D3D11CubemapTests")
            target_link_libraries("${test_name}" PRIVATE TheStars::Infrastructure)
        endif()
    else()
        target_link_libraries("${test_name}" PRIVATE TheStars::Infrastructure TheStars::Core)
    endif()
    if(test_name STREQUAL "UiContractTests")
        target_sources("${test_name}" PRIVATE
            "${PROJECT_SOURCE_DIR}/src/Infrastructure/Generator/ImGuiStyle.cpp"
            "${PROJECT_SOURCE_DIR}/src/Infrastructure/Generator/UiStrings.cpp"
        )
        target_link_libraries("${test_name}" PRIVATE TheStarsImGui)
        target_include_directories("${test_name}" PRIVATE "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>")
    endif()
    target_compile_features("${test_name}" PRIVATE cxx_std_20)
    target_compile_definitions("${test_name}" PRIVATE THESTARS_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data" THESTARS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    if(test_name STREQUAL "JsonRepositoryTests")
        target_include_directories("${test_name}" PRIVATE "$<BUILD_INTERFACE:${THESTARS_NLOHMANN_JSON_INCLUDE_DIR}>")
    endif()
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
    if(test_name STREQUAL "ExportTests" AND TARGET TheStars::D3D11)
        target_link_libraries("${test_name}" PRIVATE TheStars::Infrastructure TheStars::D3D11)
    endif()
    target_compile_features("${test_name}" PRIVATE cxx_std_20)
    target_compile_definitions("${test_name}" PRIVATE THESTARS_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/tests/data" THESTARS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    if(MSVC)
        target_compile_options("${test_name}" PRIVATE /W4 /permissive- /EHsc)
    endif()
    add_test(NAME "Application.${test_name}" COMMAND $<TARGET_FILE:${test_name}>)
endforeach()

if(TARGET TheStarsGenerate)
    set(THESTARS_CLI_TEST_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/thestars_cli_test.py")
    file(GENERATE OUTPUT "${THESTARS_CLI_TEST_SCRIPT}" CONTENT [==[
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe = sys.argv[1]
python_exe = sys.argv[2]
source_root = Path(sys.argv[3])
sys.path.insert(0, str(source_root / "tools"))
from thestars.catalog_format import decode  # noqa: E402

default_recipe_path = source_root / "assets" / "config" / "default.recipe.json"
validator_script = source_root / "tools" / "validate_catalog.py"


def run_cli(args):
    return subprocess.run([exe, *[str(a) for a in args]], capture_output=True, text=True)


def require(condition, message):
    if not condition:
        raise SystemExit(f"CLI test failure: {message}")


with tempfile.TemporaryDirectory(prefix="thestars_c18_cli_") as temp_root:
    work = Path(temp_root)
    for bad_args in (
        [],
        ["only-one"],
        [default_recipe_path, work / "out.bin", "--bad-flag"],
        [default_recipe_path, work / "out.bin", "--overwrite", "extra"],
        ["--help"],
        ["", work / "out.bin"],
    ):
        result = run_cli(bad_args)
        require(result.returncode == 2, f"usage args {bad_args} returned {result.returncode}, expected 2: {result.stderr}")
        require(result.stderr.strip() != "", "usage error stderr must be non-empty")

    missing_out = work / "missing_out.bin"
    result = run_cli([work / "no_such_recipe.json", missing_out])
    require(result.returncode == 1, f"missing recipe exit {result.returncode}, expected 1")
    require(result.stderr.strip() != "" and not missing_out.exists(), "missing recipe must fail on stderr without output")

    bad_json = work / "bad.json"
    bad_json.write_text("{ broken json", encoding="utf-8")
    bad_json_out = work / "bad_json.bin"
    result = run_cli([bad_json, bad_json_out])
    require(result.returncode == 1 and not bad_json_out.exists(), "malformed recipe must exit 1 without output")

    bad_version_doc = json.loads(default_recipe_path.read_text(encoding="utf-8"))
    bad_version_doc["schemaVersion"] = 2
    bad_version = work / "version2.json"
    bad_version.write_text(json.dumps(bad_version_doc), encoding="utf-8")
    bad_version_out = work / "version2.bin"
    result = run_cli([bad_version, bad_version_out])
    require(result.returncode == 1 and not bad_version_out.exists(), "schemaVersion 2 must exit 1 without output")

    nested_output = work / "missing_parent" / "out.bin"
    result = run_cli([default_recipe_path, nested_output, "--overwrite"])
    require(result.returncode == 1, f"missing parent dir exit {result.returncode}, expected 1")
    require(not nested_output.parent.exists(), "CLI must not create missing parent directories")

    out1 = work / "generated_one.bin"
    result = run_cli([default_recipe_path, out1])
    require(result.returncode == 0, f"first generation failed ({result.returncode}): {result.stderr}")
    require(result.stderr == "", f"unexpected stderr on success: {result.stderr}")
    expected_line = f"Generated 50000 stars to {out1}\n"
    require(result.stdout == expected_line, f"stdout mismatch: {result.stdout!r} != {expected_line!r}")

    val = subprocess.run([python_exe, str(validator_script), str(out1)], capture_output=True, text=True)
    require(val.returncode == 0, f"validate_catalog.py failed: {val.stderr}")
    require("50000" in val.stdout, f"validator output missing 50000: {val.stdout}")

    decoded = decode(out1.read_bytes())
    require(decoded.star_count == 50000, f"decoded star_count {decoded.star_count} != 50000")
    require(decoded.hero_count == 128, f"decoded hero_count {decoded.hero_count} != 128")
    require(decoded.header.flags == 6 and decoded.header.is_procedural and not decoded.header.read_only,
            f"unexpected header flags {decoded.header.flags}")

    sha1 = hashlib.sha256(out1.read_bytes()).hexdigest()

    result_no_overwrite = run_cli([default_recipe_path, out1])
    require(result_no_overwrite.returncode == 1, "existing output without --overwrite must exit 1")
    require("--overwrite" in result_no_overwrite.stderr, "overwrite-refusal stderr must mention --overwrite")
    require(hashlib.sha256(out1.read_bytes()).hexdigest() == sha1, "refused overwrite modified existing file")

    result_overwrite = run_cli([default_recipe_path, out1, "--overwrite"])
    require(result_overwrite.returncode == 0, f"--overwrite run failed: {result_overwrite.stderr}")
    require(hashlib.sha256(out1.read_bytes()).hexdigest() == sha1, "same recipe produced different bytes on overwrite")

    out2 = work / "generated_two.bin"
    result_two = run_cli([default_recipe_path, out2])
    require(result_two.returncode == 0, f"second clean process generation failed: {result_two.stderr}")
    sha2 = hashlib.sha256(out2.read_bytes()).hexdigest()
    require(sha1 == sha2, f"SHA-256 mismatch across clean processes: {sha1} != {sha2}")

    print(f"CLI.TheStarsGenerate passed: star_count=50000 hero_count=128 flags={decoded.header.flags} sha256={sha1}")
]==])
    add_test(
        NAME CLI.TheStarsGenerate
        COMMAND ${Python3_EXECUTABLE} "${THESTARS_CLI_TEST_SCRIPT}" $<TARGET_FILE:TheStarsGenerate> ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}"
    )
    set_tests_properties(CLI.TheStarsGenerate PROPERTIES TIMEOUT 600)
endif()
