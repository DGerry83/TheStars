add_test(NAME Generator.Version COMMAND $<TARGET_FILE:TheStarsGenerator> --version)
set_tests_properties(Generator.Version PROPERTIES PASS_REGULAR_EXPRESSION "TheStars Generator 0\\.1\\.0")

find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)

if(TARGET TheStarsGenerator)
    set(THESTARS_SHELL_SMOKE_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/generator_shell_smoke.py")
    file(GENERATE OUTPUT "${THESTARS_SHELL_SMOKE_SCRIPT}" CONTENT [==[
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

exe = sys.argv[1]
expected_smoke = (
    "smoke frames=5 clientWidth=1600 clientHeight=900 minClientWidth=1024 "
    "minClientHeight=640 resizeVerified=1 skyVisible=1 stars=109400 uiVerified=1 sessionVerified=1\n"
)


with tempfile.TemporaryDirectory(prefix="thestars_c34_shell_") as temp_root:
    work = Path(temp_root) / "cwd"
    work.mkdir()
    appdata_root = Path(temp_root) / "appdata"
    bmp_path = Path(temp_root) / "preview.bmp"
    env_base = dict(os.environ)
    env_base["APPDATA"] = str(appdata_root)
    env_base["THESTARS_SMOKE_APPDATA_DIR"] = str(appdata_root)

    def run(args, extra_env=None):
        env = dict(env_base)
        if extra_env:
            env.update(extra_env)
        result = subprocess.run(
            [exe, *args], cwd=str(work), env=env, capture_output=True, text=True, timeout=45
        )
        leftovers = list(work.iterdir())
        if leftovers:
            raise SystemExit(f"CWD side effects after {args}: {[str(p) for p in leftovers]}")
        return result

    metrics_path = Path(temp_root) / "review_metrics.json"
    smoke1 = run(["--smoke"], {
        "THESTARS_PREVIEW_BMP_PATH": str(bmp_path),
        "THESTARS_SMOKE_METRICS_PATH": str(metrics_path),
    })
    if smoke1.returncode != 0 or smoke1.stdout != expected_smoke or smoke1.stderr != "":
        raise SystemExit(
            f"pass1 --smoke failed: rc={smoke1.returncode} stdout={smoke1.stdout!r} stderr={smoke1.stderr!r}"
        )
    if not metrics_path.exists():
        raise SystemExit("review self-check metrics file was not written")
    review_metrics = json.loads(metrics_path.read_text(encoding="utf-8"))
    expected_zero_fields = ("rotationFrameUploadsAdded", "requestedMismatchBytes", "asyncDisplacedAndStalePublishedCount")
    expected_one_fields = (
        "tempExportUploads",
        "exportRestoreUploads",
        "rendererRestoredBitExact",
        "postExportFrameWithoutReupload",
        "exportOverwriteConfirmRestored",
        "unsavedDialogCallsBeforeConfirm",
        "unsavedDialogCallsAfterConfirm",
        "unsavedBytesUnchangedBeforeConfirm",
        "unsavedPendingKindCatalogPath",
        "unsavedOverwrittenAfterConfirm",
        "unsavedCancelPreservedPriorBytes",
        "unsavedNativeDialogCancelClean",
        "postChecksStateRestored",
        "asyncBlockedCatalogPreserved",
        "asyncEditDuringRunKeptRunning",
        "asyncCancelQuiet",
        "asyncCancelLeftDraftPending",
        "asyncLateCancelPreservedCatalog",
        "asyncSupersededKeptRunningOnEdit",
        "asyncNewestCanonicalParity",
        "asyncNewestGenerationIdleAndCompleteStatus",
        "asyncElapsedMsPositive",
        "asyncRealSkyRestoredAfterAsync",
        "asyncShutdownJoinedBeforePersist",
    )
    for field_name in expected_zero_fields:
        if review_metrics.get(field_name) != 0:
            raise SystemExit(f"review metric {field_name}={review_metrics.get(field_name)} expected 0")
    for field_name in expected_one_fields:
        if review_metrics.get(field_name) != 1:
            raise SystemExit(f"review metric {field_name}={review_metrics.get(field_name)} expected 1")
    if not (isinstance(review_metrics.get("bakedMismatchBytes"), int) and review_metrics["bakedMismatchBytes"] > 0):
        raise SystemExit(f"review metric bakedMismatchBytes must be > 0: {review_metrics}")
    if not (isinstance(review_metrics.get("asyncBlockedFramesRendered"), int) and review_metrics["asyncBlockedFramesRendered"] >= 12):
        raise SystemExit(f"async metric asyncBlockedFramesRendered must be >= 12: {review_metrics}")
    if not (isinstance(review_metrics.get("asyncFramesWhileNewestRunning"), int) and review_metrics["asyncFramesWhileNewestRunning"] >= 1):
        raise SystemExit(f"async metric asyncFramesWhileNewestRunning must be >= 1: {review_metrics}")

    if not bmp_path.exists():
        raise SystemExit("preview BMP was not written")
    bmp_data = bmp_path.read_bytes()
    if len(bmp_data) < 54 or bmp_data[:2] != b"BM":
        raise SystemExit("preview BMP signature/size invalid")
    file_size, = struct.unpack_from("<I", bmp_data, 2)
    data_offset, = struct.unpack_from("<I", bmp_data, 10)
    width, = struct.unpack_from("<i", bmp_data, 18)
    height, = struct.unpack_from("<i", bmp_data, 22)
    bpp, = struct.unpack_from("<H", bmp_data, 28)
    if file_size != len(bmp_data) or data_offset != 54 or width != 1600 or height != -900 or bpp != 32:
        raise SystemExit(f"preview BMP header mismatch: size={file_size}/{len(bmp_data)} width={width} height={height} bpp={bpp}")
    pixels = bmp_data[data_offset:]
    non_black = sum(
        1 for i in range(0, len(pixels), 4)
        if pixels[i] != 0 or pixels[i + 1] != 0 or pixels[i + 2] != 0
    )
    if non_black <= 0 or non_black >= (width * -height):
        raise SystemExit(f"preview BMP non-black count out of range: {non_black}")

    settings_file = appdata_root / "TheStars" / "settings.json"
    session_file = appdata_root / "TheStars" / "session.json"
    if not settings_file.exists() or not session_file.exists():
        raise SystemExit("settings.json or session.json missing after pass1")
    settings_doc = json.loads(settings_file.read_text(encoding="utf-8"))
    session_doc = json.loads(session_file.read_text(encoding="utf-8"))
    if settings_doc.get("schemaVersion") != 1 or settings_doc.get("export.faceSize") != 512:
        raise SystemExit(f"saved settings JSON unexpected: {settings_doc.get('export.faceSize')}")
    if session_doc.get("schemaVersion") != 1 or session_doc.get("camera", {}).get("yawDegrees") != 23.5:
        raise SystemExit(f"saved session JSON unexpected camera: {session_doc.get('camera')}")

    smoke2 = run(["--smoke"])
    if smoke2.returncode != 0 or smoke2.stdout != expected_smoke or smoke2.stderr != "":
        raise SystemExit(
            f"pass2 --smoke failed: rc={smoke2.returncode} stdout={smoke2.stdout!r} stderr={smoke2.stderr!r}"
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

print(f"Generator.ShellSmoke passed: smokeFrames=5 invalidCases=7 versionExact=1 cwdClean=1 sessionPasses=2 bmpNonBlack={non_black}")
]==])
    add_test(
        NAME Generator.ShellSmoke
        COMMAND ${Python3_EXECUTABLE} "${THESTARS_SHELL_SMOKE_SCRIPT}" $<TARGET_FILE:TheStarsGenerator>
    )
    set_tests_properties(Generator.ShellSmoke PROPERTIES
        TIMEOUT 120
        PASS_REGULAR_EXPRESSION "Generator\\.ShellSmoke passed"
    )
    add_test(
        NAME Generator.FolderDialogSmoke
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tests/FolderDialogSmoke.py" $<TARGET_FILE:TheStarsGenerator>
    )
    set_tests_properties(Generator.FolderDialogSmoke PROPERTIES
        TIMEOUT 90
        RUN_SERIAL TRUE
        PASS_REGULAR_EXPRESSION "FolderDialogSmoke passed"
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
    elseif(test_name STREQUAL "GeneratorViewTests" AND TARGET TheStarsImGui)
        target_sources("${test_name}" PRIVATE
            "${PROJECT_SOURCE_DIR}/src/Infrastructure/Generator/ImGuiGeneratorView.cpp"
            "${PROJECT_SOURCE_DIR}/src/Infrastructure/Generator/ImGuiStyle.cpp"
            "${PROJECT_SOURCE_DIR}/src/Infrastructure/Generator/UiStrings.cpp"
            "${PROJECT_SOURCE_DIR}/src/Infrastructure/Generator/Win32FileDialog.cpp"
        )
        target_link_libraries("${test_name}" PRIVATE TheStars::Application TheStars::Core TheStarsImGui user32 comdlg32 shell32 ole32)
        target_include_directories("${test_name}" PRIVATE "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>")
        target_compile_definitions("${test_name}" PRIVATE _WIN32_WINNT=0x0A00)
    elseif(test_name MATCHES "^D3D11.*Tests$" AND TARGET TheStars::D3D11)
        target_link_libraries("${test_name}" PRIVATE TheStars::D3D11 TheStars::Core)
        target_include_directories("${test_name}" PRIVATE "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>")
        if(test_name STREQUAL "D3D11RendererTests" OR test_name STREQUAL "D3D11CubemapTests")
            target_link_libraries("${test_name}" PRIVATE TheStars::Infrastructure)
        endif()
        if(test_name STREQUAL "D3D11StateTests")
            target_include_directories("${test_name}" PRIVATE "${THESTARS_SHADER_BINARY_DIR}")
            add_dependencies("${test_name}" TheStarsShaders)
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

if(TARGET TheStarsBenchmark)
    add_test(
        NAME CLI.TheStarsBenchmark
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tests/BenchmarkCliSmoke.py" $<TARGET_FILE:TheStarsBenchmark>
    )
    set_tests_properties(CLI.TheStarsBenchmark PROPERTIES
        TIMEOUT 360
        RUN_SERIAL TRUE
    )
endif()
