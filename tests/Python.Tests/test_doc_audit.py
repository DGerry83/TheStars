"""C40 documentation link, CMake target, Section 7 string inventory, license, and image audits.

Runs inside existing CTest Python.Smoke (tests/Python.Tests discovery, PYTHONPATH=tools).
Pure standard library and repository-source reads only; does not require network or build/ artifacts.
"""

from __future__ import annotations

import importlib
import os
from pathlib import Path
import re
import struct
import sys
import unittest
from urllib.parse import unquote

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS_DIR = REPO_ROOT / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

SPEC_PATH = REPO_ROOT / ".flybywire" / "finished" / "2026-12-24_DesignSpec_TheStars" / "DESIGN_SPEC.md"
UI_STRINGS_CPP = REPO_ROOT / "src" / "Infrastructure" / "Generator" / "UiStrings.cpp"
UI_STRINGS_H = REPO_ROOT / "src" / "Infrastructure" / "Generator" / "UiStrings.h"

# Section 7 IDs whose exact English text is bound by named Python constants used in active CLI help/output,
# rather than by C++ string-ID lookup. Tuple: (module_name, constant_name, python_file_relative).
CLI_CONSTANT_BINDINGS = {
    "converter.description": ("convert_hyg", "HELP_DESCRIPTION", "tools/convert_hyg.py"),
    "converter.input": ("convert_hyg", "HELP_INPUT", "tools/convert_hyg.py"),
    "converter.output": ("convert_hyg", "HELP_OUTPUT", "tools/convert_hyg.py"),
    "converter.name": ("convert_hyg", "HELP_NAME", "tools/convert_hyg.py"),
    "converter.limit": ("convert_hyg", "HELP_LIMIT", "tools/convert_hyg.py"),
    "converter.strict": ("convert_hyg", "HELP_STRICT", "tools/convert_hyg.py"),
    "converter.overwrite": ("convert_hyg", "HELP_OVERWRITE", "tools/convert_hyg.py"),
    "validator.description": ("validate_catalog", "DESCRIPTION", "tools/validate_catalog.py"),
    "validator.input": ("validate_catalog", "HELP_INPUT", "tools/validate_catalog.py"),
    "cli.conversionSummary": ("thestars.reports", "MSG_CONVERSION_SUMMARY", "tools/thestars/reports.py"),
    "cli.catalogWritten": ("thestars.reports", "MSG_CATALOG_WRITTEN", "tools/thestars/reports.py"),
    "cli.outputExists": ("thestars.reports", "MSG_OUTPUT_EXISTS", "tools/thestars/reports.py"),
    "cli.validationPassed": ("thestars.reports", "MSG_VALIDATION_PASSED", "tools/thestars/reports.py"),
    "cli.validationFailed": ("thestars.reports", "MSG_VALIDATION_FAILED", "tools/thestars/reports.py"),
    "error.csvRow": ("thestars.reports", "MSG_CSV_ROW", "tools/thestars/reports.py"),
    "error.csvEmpty": ("thestars.reports", "MSG_CSV_EMPTY", "tools/thestars/reports.py"),
}

# Remaining unbound IDs explicitly reserved with reason and owner (ruling C40-D3).
RESERVED_STRINGS = {
    "app.title": (
        "Window title text is supplied by wide literal kWindowTitle (L\"TheStars Generator\") and ProductName rather than an ID lookup; English text equals table text.",
        "Generator Win32 shell (Win32Window.cpp)",
    ),
    "catalog.defaultDisplayName": (
        "Default display-name text My Starfield is unused at runtime; procedural generation sets DisplayName to Procedural Sky and Save As uses active DisplayName or MyStarfield (catalog.defaultFileName). Held for future binding or retirement.",
        "Generator catalog presenter (GeneratorPresenter.cpp)",
    ),
    "catalog.cancel": (
        "Reserved Cancel label for catalog panels; dialog cancel buttons use common.cancel and the catalog list uses a Load button only. Not referenced by string ID in src/.",
        "Generator ImGui view (ImGuiGeneratorView.cpp)",
    ),
    "error.unsupportedCatalog": (
        "Reserved {version}/{path} unsupported-version message template; STRC reader emits specific Message text (STRC version must be 4, 5, or 6) and Python codec emits 'unsupported STRC version ...', and error modal displays Error.Message directly.",
        "Catalog load error reporting (StrcReader / UI error modal)",
    ),
    "error.malformedCatalog": (
        "Reserved {path}/{error} malformed-catalog wrapper template; STRC reader and validator produce specific field-scoped Error.Message strings displayed directly by error modal rather than formatting this template.",
        "Catalog load error reporting (StrcReader / UI error modal)",
    ),
    "error.deviceRemoved": (
        "Reserved device-removed banner message; runtime surfaces renderer Error.Message (for example device-removed state message) directly through LastError in error modal instead of this ID.",
        "Device-loss UI presentation (GeneratorPresenter / ImGuiGeneratorView)",
    ),
    "error.recreateRenderer": (
        "Reserved button label for future in-generator renderer recreation action; current error modal has only a dismiss button labeled common.cancel and renderer recreation is caller-directed in C++ or via app restart.",
        "Generator recovery UX (ImGuiGeneratorView.cpp / Composition.cpp)",
    ),
    "common.retry": (
        "Reserved generic retry button label for future retry actions; current error modal has only a dismiss button labeled common.cancel and generation retry uses Generate Catalog.",
        "Generator error dialog UI (ImGuiGeneratorView.cpp)",
    ),
}

AUDIT_MARKDOWN_FILES = [
    "README.md",
    "tools/README.md",
    "examples/MinimalD3D11/README.md",
    "THIRD_PARTY_NOTICES.md",
    "docs/INTEGRATION.md",
    "docs/GENERATOR.md",
    "docs/CATALOGS.md",
    "docs/PERFORMANCE.md",
    "docs/VALIDATION.md",
    "docs/BUILDING.md",
]

EXPECTED_DOC_IMAGES = [
    "starfield-view.png",
    "performance-view.png",
    "export-view.png",
]


def strip_code_blocks_and_spans(text: str) -> str:
    out_lines = []
    in_fence = False
    for line in text.splitlines():
        if line.lstrip().startswith("```"):
            in_fence = not in_fence
            continue
        if not in_fence:
            out_lines.append(line)
    joined = "\n".join(out_lines)
    return re.sub(r"`[^`\n]*`", "", joined)


def github_heading_slugs(md_text: str) -> set[str]:
    slugs: set[str] = set()
    in_fence = False
    for raw in md_text.splitlines():
        line = raw.strip()
        if line.startswith("```"):
            in_fence = not in_fence
            continue
        if in_fence:
            continue
        m = re.match(r"^#{1,6}\s+(.+?)\s*$", line)
        if not m:
            continue
        heading = re.sub(r"\s+#+$", "", m.group(1)).strip().lower()
        slug = "".join(ch for ch in heading if ch.isalnum() or ch in (" ", "-", "_")).replace(" ", "-")
        slugs.add(slug)
    return slugs


def parse_spec_section7() -> tuple[list[str], dict[str, str]]:
    text = SPEC_PATH.read_text(encoding="utf-8")
    sec7 = text[text.index("## 7. Content & Strings"):text.index("## 8. Assets")]
    ids: list[str] = []
    mapping: dict[str, str] = {}
    for line in sec7.splitlines():
        if not line.startswith("|"):
            continue
        cells = line.split("|")
        if len(cells) < 5:
            continue
        cid_cell = cells[2].strip()
        if re.fullmatch(r"`[^`]+`", cid_cell):
            cid = cid_cell[1:-1]
            if "." in cid and cid not in mapping:
                ids.append(cid)
                mapping[cid] = cells[3][1:-1]
    for m in re.finditer(r"`([a-zA-Z]+\.[a-zA-Z]+)`\s*:\s*`([^`]*)`", sec7):
        cid, val = m.group(1), m.group(2)
        if cid not in mapping:
            ids.append(cid)
            mapping[cid] = val
    return ids, mapping


def parse_ui_strings_table() -> list[tuple[str, str]]:
    rows: list[tuple[str, str]] = []
    pattern = re.compile(r'^\{"([^"]+)", "((?:[^"\\]|\\.)*)"\},$')
    for raw in UI_STRINGS_CPP.read_text(encoding="utf-8").splitlines():
        t = raw.strip()
        if t.startswith('{"'):
            m = pattern.match(t)
            if not m:
                raise AssertionError(f"Unparseable UiStrings row: {t!r}")
            rows.append((m.group(1), m.group(2)))
    return rows


def src_literal_reference_files() -> dict[str, list[str]]:
    src_files = sorted(
        p for p in (REPO_ROOT / "src").rglob("*")
        if p.suffix in (".cpp", ".h", ".hpp")
        and p.name not in ("UiStrings.cpp", "UiStrings.h")
    )
    contents = {p.relative_to(REPO_ROOT).as_posix(): p.read_text(encoding="utf-8", errors="replace") for p in src_files}
    ids, _ = parse_spec_section7()
    result: dict[str, list[str]] = {}
    for cid in ids:
        needle = '"' + cid + '"'
        result[cid] = sorted(rel for rel, txt in contents.items() if needle in txt)
    return result


def classify_section7() -> dict[str, dict[str, object]]:
    ids, mapping = parse_spec_section7()
    ref_files = src_literal_reference_files()
    out: dict[str, dict[str, object]] = {}
    for cid in ids:
        if ref_files[cid]:
            out[cid] = {"status": "used-runtime-id", "files": ref_files[cid]}
        elif cid in CLI_CONSTANT_BINDINGS:
            out[cid] = {"status": "used-cli-constant", "binding": CLI_CONSTANT_BINDINGS[cid]}
        elif cid in RESERVED_STRINGS:
            out[cid] = {"status": "reserved", "reserved": RESERVED_STRINGS[cid]}
        else:
            out[cid] = {"status": "unclassified", "files": []}
    return out


def expected_table_rows() -> list[tuple[str, str, str, str, str, str]]:
    ids, mapping = parse_spec_section7()
    info = classify_section7()
    rows: list[tuple[str, str, str, str, str, str]] = []
    for index, cid in enumerate(ids, 1):
        entry = info[cid]
        status = str(entry["status"])
        text = mapping[cid]
        assert "|" not in text
        if status == "used-runtime-id":
            files = list(entry["files"])
            shown = ", ".join("`" + f + "`" for f in files[:3])
            if len(files) > 3:
                shown += f" (+{len(files) - 3} more)"
            binding = "Literal ID referenced in " + shown
            owner = "Runtime UI / settings code (`src/`)"
        elif status == "used-cli-constant":
            mod_name, const_name, py_rel = entry["binding"]
            binding = f"Exact text in constant `{const_name}` used by `{py_rel}`"
            owner = f"Python CLI (`{py_rel}`, `{mod_name}.{const_name}`)"
        elif status == "reserved":
            reason, owner_str = entry["reserved"]
            binding = reason
            owner = owner_str
        else:
            binding = "UNCLASSIFIED"
            owner = "UNCLASSIFIED"
        assert "|" not in binding and "|" not in owner and "\n" not in binding and "\n" not in owner
        rows.append((str(index), f"`{cid}`", text, status, binding, owner))
    return rows


class Section7StringInventoryAuditTests(unittest.TestCase):
    def test_section7_spec_and_table_definitions_exact(self) -> None:
        ids, mapping = parse_spec_section7()
        self.assertEqual(len(ids), 184)
        self.assertEqual(len(set(ids)), 184)
        rows = parse_ui_strings_table()
        self.assertEqual(len(rows), 184)
        self.assertEqual([r[0] for r in rows], ids, "UiStrings.cpp order matches Section 7 order")
        for cid, text in rows:
            self.assertEqual(text, mapping[cid], f"Exact English text for {cid}")
        h_text = UI_STRINGS_H.read_text(encoding="utf-8")
        self.assertRegex(h_text, r"UiStringCount\s*=\s*184\b")

    def test_referenced_or_reserved_classification_exhaustive(self) -> None:
        info = classify_section7()
        counts = {"used-runtime-id": 0, "used-cli-constant": 0, "reserved": 0, "unclassified": 0}
        for cid, entry in info.items():
            status = str(entry["status"])
            counts[status] += 1
            self.assertNotEqual(status, "unclassified", f"{cid} must be referenced or explicitly reserved")
            if status == "used-cli-constant":
                mod_name, const_name, py_rel = entry["binding"]
                _, mapping = parse_spec_section7()
                module = importlib.import_module(mod_name)
                actual_const = getattr(module, const_name)
                self.assertEqual(actual_const, mapping[cid], f"{cid} Python constant exact text")
                py_src = (REPO_ROOT / py_rel).read_text(encoding="utf-8")
                self.assertGreaterEqual(py_src.count(const_name), 2, f"{const_name} actively used beyond definition")
            if status == "reserved":
                reason, owner = entry["reserved"]
                self.assertTrue(reason.strip() and owner.strip())
        self.assertEqual(counts["used-runtime-id"], 160)
        self.assertEqual(counts["used-cli-constant"], 16)
        self.assertEqual(counts["reserved"], 8)
        self.assertEqual(sum(counts.values()), 184)

    def test_no_unknown_literal_textof_or_finduistring_ids_and_descriptors_resolve(self) -> None:
        ids, _ = parse_spec_section7()
        id_set = set(ids)
        src_texts = [
            p.read_text(encoding="utf-8")
            for p in (REPO_ROOT / "src").rglob("*")
            if p.suffix in (".cpp", ".h")
        ]
        joined = "\n".join(src_texts)
        for fn in ("TextOf", "FindUiString", "UiText"):
            for lit in re.findall(rf"{fn}\(\"([^\"]+)\"\)", joined):
                self.assertIn(lit, id_set, f"{fn} literal ID {lit} must exist in Section 7")

        desc_src = (REPO_ROOT / "src" / "Core" / "Catalog" / "SettingDescriptor.cpp").read_text(encoding="utf-8")
        block = desc_src[desc_src.index("kSettingDescriptors{{"):]
        block = block[:block.index("}};")]
        row_starts = [m.start() for m in re.finditer(r"\bMake(?:Float|Integer|Boolean|Enum)\(", block)]
        self.assertEqual(len(row_starts), 44, "44 SettingDescriptor rows")
        ui_ids: list[str] = []
        desc_ids: list[str] = []
        for i, pos in enumerate(row_starts):
            end = row_starts[i + 1] if i + 1 < len(row_starts) else len(block)
            chunk = block[pos:end]
            lits = re.findall(r'"([^"]*)"', chunk)
            self.assertGreaterEqual(len(lits), 2, chunk[:80])
            desc_ids.append(lits[0])
            ui_ids.append(lits[-1])
        self.assertEqual(desc_ids.count("generation.count"), 1)
        self.assertIn("generation.size", ui_ids, "generation.count descriptor label alias generation.size")
        empties = [d for d, u in zip(desc_ids, ui_ids) if u == ""]
        self.assertEqual(sorted(empties), sorted(["generation.algorithmVersion", "camera.verticalFov"]))
        self.assertEqual(ui_ids.count("export.format"), 1)
        direct = [u for u in ui_ids if u and u != "export.format"]
        self.assertEqual(len(direct), 41)
        for u in direct:
            self.assertIn(u, id_set, f"Descriptor UiStringId {u} resolves in Section 7")

    def test_validation_doc_inventory_table_matches_mechanical_expected(self) -> None:
        doc = (REPO_ROOT / "docs" / "VALIDATION.md").read_text(encoding="utf-8")
        start_tag = "<!-- STRING_INVENTORY_TABLE_START -->"
        end_tag = "<!-- STRING_INVENTORY_TABLE_END -->"
        self.assertIn(start_tag, doc)
        self.assertIn(end_tag, doc)
        block = doc.split(start_tag, 1)[1].split(end_tag, 1)[0]
        lines = [l for l in block.splitlines() if l.strip().startswith("|")]
        self.assertGreaterEqual(len(lines), 2)
        self.assertTrue(set(lines[1].replace("|", "").replace("-", "").replace(":", "").strip()) <= {""})
        data_lines = lines[2:]
        self.assertEqual(len(data_lines), 184)
        actual: list[tuple[str, str, str, str, str, str]] = []
        for line in data_lines:
            cells = line.split("|")
            self.assertEqual(len(cells), 8, f"6 columns expected: {line[:80]}")
            num = cells[1].strip()
            cid_cell = cells[2].strip()
            self.assertTrue(cid_cell.startswith("`") and cid_cell.endswith("`"), cid_cell)
            cid = cid_cell[1:-1]
            text = cells[3][1:-1]
            status = cells[4].strip()
            binding = cells[5].strip()
            owner = cells[6].strip()
            actual.append((num, cid, text, status, binding, owner))
        expected_formatted: list[tuple[str, str, str, str, str, str]] = []
        for row in expected_table_rows():
            expected_formatted.append((row[0], row[1][1:-1], row[2], row[3], row[4], row[5]))
        self.assertEqual(actual, expected_formatted)


class DocumentationLinkAndTargetAuditTests(unittest.TestCase):
    def test_relative_markdown_links_and_anchors_exist(self) -> None:
        link_re = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")
        checked_links = 0
        for rel_md in AUDIT_MARKDOWN_FILES:
            md_path = REPO_ROOT / rel_md
            self.assertTrue(md_path.is_file(), f"Missing audited doc {rel_md}")
            clean = strip_code_blocks_and_spans(md_path.read_text(encoding="utf-8"))
            for raw_target in link_re.findall(clean):
                target = raw_target.strip()
                if target.startswith("<") and ">" in target:
                    target = target[1:target.index(">")]
                else:
                    target = target.split()[0]
                if target.startswith("http://"):
                    self.fail(f"Plain http link in {rel_md}: {target}")
                if target.startswith("https://") or target.startswith("mailto:"):
                    continue
                if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target):
                    continue
                target_no_frag, _, frag = unquote(target).partition("#")
                if target_no_frag:
                    resolved = (md_path.parent / target_no_frag).resolve()
                    self.assertTrue(resolved.exists(), f"Broken link {target} in {rel_md} -> {resolved}")
                    checked_links += 1
                    if frag and resolved.suffix.lower() == ".md":
                        slugs = github_heading_slugs(resolved.read_text(encoding="utf-8"))
                        self.assertIn(frag, slugs, f"Broken anchor #{frag} in {rel_md} -> {rel_target_for(frag, resolved)}")
                elif frag:
                    slugs = github_heading_slugs(md_path.read_text(encoding="utf-8"))
                    self.assertIn(frag, slugs, f"Broken local anchor #{frag} in {rel_md}")
                    checked_links += 1
        for rel_md in ("cmake/PackageREADME.md", "CHANGELOG.md"):
            md_path = REPO_ROOT / rel_md
            self.assertTrue(md_path.is_file(), f"Missing audited package doc {rel_md}")
            clean = strip_code_blocks_and_spans(md_path.read_text(encoding="utf-8"))
            for raw_target in link_re.findall(clean):
                target = raw_target.strip()
                if target.startswith("<") and ">" in target:
                    target = target[1:target.index(">")]
                else:
                    target = target.split()[0]
                if target.startswith("http://"):
                    self.fail(f"Plain http link in {rel_md}: {target}")
                if target.startswith("https://") or target.startswith("mailto:"):
                    continue
                if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target):
                    continue
                target_no_frag, _, frag = unquote(target).partition("#")
                if rel_md == "cmake/PackageREADME.md":
                    for forbidden_piece in (".flybywire", ".git", "AGENTS.md", "Users/"):
                        self.assertNotIn(forbidden_piece, target, f"Package README link {target} contains {forbidden_piece}")
                    self.assertNotRegex(target, r"^[A-Za-z]:[\\/]", f"Drive-letter link in package README: {target}")
                if target_no_frag:
                    resolved = (REPO_ROOT / target_no_frag).resolve()
                    self.assertTrue(resolved.is_relative_to(REPO_ROOT), f"Link escapes root {target} in {rel_md}")
                    self.assertTrue(resolved.exists(), f"Broken package link {target} in {rel_md} -> {resolved}")
                    checked_links += 1
                    if frag and resolved.suffix.lower() == ".md":
                        slugs = github_heading_slugs(resolved.read_text(encoding="utf-8"))
                        self.assertIn(frag, slugs, f"Broken anchor #{frag} in {rel_md}")
                elif frag:
                    slugs = github_heading_slugs(md_path.read_text(encoding="utf-8"))
                    self.assertIn(frag, slugs, f"Broken local anchor #{frag} in {rel_md}")
                    checked_links += 1
        self.assertGreater(checked_links, 50, f"Expected many relative links audited, got {checked_links}")

    def test_building_guide_navigation_and_package_install_coverage(self) -> None:
        building_rel = "docs/BUILDING.md"
        self.assertIn(building_rel, AUDIT_MARKDOWN_FILES)
        building_path = REPO_ROOT / building_rel
        self.assertTrue(building_path.is_file(), "docs/BUILDING.md exists")
        building_text = building_path.read_text(encoding="utf-8")
        self.assertIn("windows-msvc", building_text)
        self.assertIn("FETCHCONTENT_FULLY_DISCONNECTED", building_text)

        root_readme = (REPO_ROOT / "README.md").read_text(encoding="utf-8")
        self.assertLessEqual(len(root_readme.splitlines()), 100, "Root README stays a concise overview of ~100 lines or fewer")
        for guide in ("docs/BUILDING.md", "docs/INTEGRATION.md", "docs/GENERATOR.md", "docs/CATALOGS.md", "docs/PERFORMANCE.md", "docs/VALIDATION.md"):
            self.assertIn(f"]({guide})", root_readme, f"Root README links {guide}")

        pkg_readme = (REPO_ROOT / "cmake" / "PackageREADME.md").read_text(encoding="utf-8")
        self.assertIn("](docs/BUILDING.md)", pkg_readme, "Package README navigation links docs/BUILDING.md")
        self.assertTrue((REPO_ROOT / "docs/BUILDING.md").resolve().is_file())

        packaging = (REPO_ROOT / "cmake" / "packaging.cmake").read_text(encoding="utf-8")
        self.assertIn("DIRECTORY docs/", packaging)
        self.assertIn('PATTERN "*.md"', packaging)
        self.assertNotIn('PATTERN "BUILDING.md" EXCLUDE', packaging)

    def test_documented_cmake_targets_and_export_scope_match_files(self) -> None:
        cmake_texts = []
        for rel in ["CMakeLists.txt", "examples/MinimalD3D11/CMakeLists.txt"]:
            cmake_texts.append((REPO_ROOT / rel).read_text(encoding="utf-8"))
        for p in (REPO_ROOT / "cmake").glob("*.cmake"):
            cmake_texts.append(p.read_text(encoding="utf-8"))
        joined = "\n".join(cmake_texts)
        build_targets = [
            "TheStarsCore", "TheStarsApplication", "TheStarsInfrastructure", "TheStarsD3D11",
            "TheStarsGenerator", "TheStarsGenerate", "TheStarsBenchmark",
        ]
        for t in build_targets:
            self.assertIn(t, joined, f"Target {t} declared in CMake files")
        for alias in ("TheStars::Core", "TheStars::Application", "TheStars::D3D11", "TheStars::Infrastructure"):
            self.assertIn(f"add_library({alias} ALIAS", (REPO_ROOT / "CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertIn("add_executable(TheStarsMinimalD3D11 main.cpp)", (REPO_ROOT / "examples" / "MinimalD3D11" / "CMakeLists.txt").read_text(encoding="utf-8"))

        packaging = (REPO_ROOT / "cmake" / "packaging.cmake").read_text(encoding="utf-8")
        tset_start = packaging.index("set(thestars_install_targets")
        tset_end = packaging.index("install(\n    TARGETS")
        tset_block = packaging[tset_start:tset_end]
        self.assertNotIn("TheStarsInfrastructure", tset_block, "Infrastructure not exported in packaging.cmake (C40)")
        self.assertIn("TheStarsCore", tset_block)
        self.assertIn("TheStarsD3D11", tset_block)
        self.assertIn("TheStarsGenerator", tset_block)
        for doc_rel in ("docs/INTEGRATION.md", "docs/VALIDATION.md"):
            doc = (REPO_ROOT / doc_rel).read_text(encoding="utf-8")
            for needle in ("TheStars::Core", "TheStars::D3D11", "TheStars::Infrastructure"):
                self.assertIn(needle, doc)

        tracked_assets = [
            "assets/catalogs/RealSky.bin",
            "assets/catalogs/hyg_v42_tycho2_250k.bin",
            "assets/catalogs/hyg_v42_tycho2_400k.bin",
            "assets/data/hyg_v42_tycho2_400k.csv.gz",
            "assets/data/hyg_v42_tycho2_NOTICE.txt",
            "assets/data/Tycho2_ReadMe.txt",
            "assets/config/default.recipe.json",
            "assets/config/recipe.schema.json",
            "assets/config/default_settings.json",
            "assets/config/settings.schema.json",
            "assets/config/session.schema.json",
            "tests/data/synthetic_stars.csv",
        ]
        for rel in tracked_assets:
            self.assertTrue((REPO_ROOT / rel).is_file(), f"Documented repo asset missing: {rel}")

        self.assertIn("PackageREADME.md", packaging)
        self.assertIn("RENAME README.md", packaging)
        self.assertNotIn("install(FILES README.md", packaging)
        self.assertIn("DIRECTORY docs/", packaging)
        self.assertIn('PATTERN "plans" EXCLUDE', packaging)
        self.assertIn("DIRECTORY examples/", packaging)
        self.assertIn("DIRECTORY tools/", packaging)
        self.assertIn('PATTERN "__pycache__" EXCLUDE', packaging)
        self.assertIn('PATTERN "build_release_package.py" EXCLUDE', packaging)


class LicenseAndImageAuditTests(unittest.TestCase):
    def test_distinct_data_licenses_and_urls_and_no_unqualified_by_sa_only_claims(self) -> None:
        required_common = ["CC BY-SA 4.0", "CC BY-NC 3.0 IGO", "NonCommercial"]
        data_license = (REPO_ROOT / "DATA_LICENSE.txt").read_text(encoding="utf-8")
        notices = (REPO_ROOT / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
        catalogs_doc = (REPO_ROOT / "docs" / "CATALOGS.md").read_text(encoding="utf-8")
        readme = (REPO_ROOT / "README.md").read_text(encoding="utf-8")
        pkg_readme = (REPO_ROOT / "cmake" / "PackageREADME.md").read_text(encoding="utf-8")

        for text_name, text in (("DATA_LICENSE.txt", data_license), ("THIRD_PARTY_NOTICES.md", notices), ("PackageREADME.md", pkg_readme)):
            for needle in required_common:
                self.assertIn(needle, text, f"{text_name} missing {needle}")
            self.assertIn("not cc by-sa", text.lower())
        for url in (
            "https://creativecommons.org/licenses/by-sa/4.0/",
            "https://github.com/astronexus/HYG-Database",
            "https://creativecommons.org/licenses/by-nc/3.0/igo/",
            "https://cdsarc.cds.unistra.fr/viz-bin/cat/I/259",
        ):
            for text_name, text in (("DATA_LICENSE.txt", data_license), ("THIRD_PARTY_NOTICES.md", notices), ("CATALOGS.md", catalogs_doc), ("README.md", readme), ("PackageREADME.md", pkg_readme)):
                self.assertIn(url, text, f"{text_name} missing canonical URL {url}")

        for rel in ("README.md", "cmake/PackageREADME.md", "docs/CATALOGS.md", "docs/GENERATOR.md", "docs/VALIDATION.md", "THIRD_PARTY_NOTICES.md", "DATA_LICENSE.txt"):
            raw = (REPO_ROOT / rel).read_text(encoding="utf-8")
            low = raw.lower()
            for phrase in ("cc by-sa-only", "cc by-sa 4.0-only"):
                pos = 0
                while True:
                    idx = low.find(phrase, pos)
                    if idx == -1:
                        break
                    prefix = low[max(0, idx - 60):idx]
                    self.assertIn("not ", prefix, f"{rel} has unqualified '{phrase}' near offset {idx}")
                    pos = idx + len(phrase)

    def test_third_party_full_mit_license_texts_present_and_project_mit(self) -> None:
        notices = (REPO_ROOT / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
        for copyright_line in (
            "Copyright (c) 2014-2026 Omar Cornut",
            "Copyright (c) 2013-2025 Niels Lohmann",
            "Copyright: 2026 DGerry83",
        ):
            self.assertIn(copyright_line, notices)
        self.assertEqual(notices.count('THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND'), 2)
        self.assertEqual(notices.count("Permission is hereby granted, free of charge, to any person obtaining a copy"), 2)
        self.assertIn("1ddd7ee13d12cf2663ca175141e38398fab39711", notices)
        self.assertIn("55f93686c01528224f448c19128836e7df245f72", notices)
        self.assertNotIn("the pinned dependency's license text is retained with its source package", notices)

        license_txt = (REPO_ROOT / "LICENSE").read_text(encoding="utf-8")
        self.assertIn("MIT License", license_txt)
        self.assertIn("Copyright (c) 2026 DGerry83 and TheStars contributors", license_txt)
        self.assertIn("NonCommercial", (REPO_ROOT / "README.md").read_text(encoding="utf-8"))
        self.assertIn("CC BY-NC 3.0 IGO", (REPO_ROOT / "README.md").read_text(encoding="utf-8"))

    def test_final_documentation_images_valid_pngs_and_referenced(self) -> None:
        gen_doc = (REPO_ROOT / "docs" / "GENERATOR.md").read_text(encoding="utf-8")
        images_dir = REPO_ROOT / "docs" / "images"
        found_pngs = sorted(p.name for p in images_dir.glob("*.png"))
        self.assertEqual(found_pngs, sorted(EXPECTED_DOC_IMAGES), f"Exact final doc image set expected, got {found_pngs}")
        for name in EXPECTED_DOC_IMAGES:
            data = (images_dir / name).read_bytes()
            self.assertTrue(data.startswith(b"\x89PNG\r\n\x1a\n"), f"{name} PNG signature")
            width, height = struct.unpack(">II", data[16:24])
            self.assertEqual((width, height), (1600, 900), f"{name} expected 1600x900 client capture")
            self.assertGreater(len(data), 10000, f"{name} non-trivial capture size")
            self.assertIn(f"images/{name}", gen_doc, f"{name} linked in docs/GENERATOR.md")


def rel_target_for(frag: str, resolved: Path) -> str:
    return f"{resolved.name}#{frag}"


if __name__ == "__main__":
    unittest.main()
