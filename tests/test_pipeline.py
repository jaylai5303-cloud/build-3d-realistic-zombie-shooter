"""Checks for the scoped Checkpoint 14 build, asset and web-shell deliverables."""

from __future__ import annotations

import copy
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from html.parser import HTMLParser
from pathlib import Path

sys.dont_write_bytecode = True

ROOT = Path(os.environ.get("CP14_SOURCE_DIR", Path(__file__).resolve().parents[1])).resolve()
TOOLS = ROOT / "tools"
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import import_assets  # noqa: E402


class IdCollector(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.ids: list[str] = []
        self.tags: list[str] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        self.tags.append(tag)
        for name, value in attrs:
            if name == "id" and value:
                self.ids.append(value)


class ManifestTests(unittest.TestCase):
    def setUp(self) -> None:
        self.path = ROOT / "assets" / "manifest.json"
        self.manifest = import_assets.load_manifest(self.path)

    def test_manifest_is_valid(self) -> None:
        errors = import_assets.validate_manifest(self.manifest, root=ROOT)
        self.assertEqual(errors, [], "\n".join(errors))
        self.assertEqual(self.manifest["schema_version"], 1)
        self.assertGreaterEqual(len(self.manifest["assets"]), 18)

    def test_every_pinned_source_has_real_integrity_fields(self) -> None:
        for entry in self.manifest["assets"]:
            with self.subTest(entry=entry["id"]):
                self.assertRegex(entry["sha256"], r"^[0-9a-f]{64}$")
                self.assertGreater(entry["source_size_bytes"], 0)
                self.assertGreaterEqual(entry["size_budget_bytes"], 1024)
                self.assertTrue(entry["source_url"].startswith("https://"))
                self.assertIn(entry["license"], ("CC0-1.0", "OFL-1.1"))
                self.assertTrue(entry["author"])
                self.assertTrue(entry["local_path"].startswith("assets/"))

    def test_budgets_stay_under_caps(self) -> None:
        budgets = self.manifest["budgets"]
        total = sum(
            entry["size_budget_bytes"]
            for entry in [*self.manifest["assets"], *self.manifest["procedural_assets"]]
        )
        self.assertLessEqual(total, budgets["total_bytes"])
        self.assertLessEqual(total, budgets["web_total_bytes"])
        for kind, limit in budgets["by_type_bytes"].items():
            used = sum(
                entry["size_budget_bytes"]
                for entry in [*self.manifest["assets"], *self.manifest["procedural_assets"]]
                if entry["type"] == kind
            )
            self.assertLessEqual(used, limit, kind)

    def test_validator_rejects_bad_hash(self) -> None:
        broken = copy.deepcopy(self.manifest)
        broken["assets"][0]["sha256"] = "not-a-sha256"
        errors = import_assets.validate_manifest(broken, root=ROOT)
        self.assertTrue(any("sha256" in error for error in errors), errors)

    def test_validator_rejects_path_traversal(self) -> None:
        broken = copy.deepcopy(self.manifest)
        broken["assets"][0]["local_path"] = "assets/../escape.glb"
        errors = import_assets.validate_manifest(broken, root=ROOT)
        self.assertTrue(any("local_path" in error for error in errors), errors)

    def test_validator_rejects_budget_overflow(self) -> None:
        broken = copy.deepcopy(self.manifest)
        broken["budgets"]["total_bytes"] = 1024
        errors = import_assets.validate_manifest(broken, root=ROOT)
        self.assertTrue(any("total_bytes" in error for error in errors), errors)

    def test_cli_validate_json(self) -> None:
        completed = subprocess.run(
            [
                sys.executable,
                str(TOOLS / "import_assets.py"),
                "--root",
                str(ROOT),
                "--validate",
                "--json",
            ],
            capture_output=True,
            text=True,
            cwd=ROOT,
            env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"},
        )
        self.assertEqual(completed.returncode, 0, completed.stderr)
        payload = json.loads(completed.stdout)
        self.assertTrue(payload["ok"])
        self.assertEqual(payload["command"], "validate")
        self.assertEqual(payload["errors"], [])

    def test_credits_cover_every_author(self) -> None:
        credits = (ROOT / "assets" / "CREDITS.md").read_text(encoding="utf-8").casefold()
        authors = {
            entry["author"]
            for entry in [*self.manifest["assets"], *self.manifest["procedural_assets"]]
        }
        for author in authors:
            for name in re.sub(r"\([^)]*\)", "", author).split(","):
                self.assertIn(name.strip().casefold(), credits)


class ShellTests(unittest.TestCase):
    def setUp(self) -> None:
        self.html_path = ROOT / "web" / "shell.html"
        self.css_path = ROOT / "web" / "theme.css"
        self.html = self.html_path.read_text(encoding="utf-8")
        self.css = self.css_path.read_text(encoding="utf-8")

    def test_engine_placeholder_appears_once(self) -> None:
        self.assertEqual(self.html.count("{{{ SCRIPT }}}"), 1)
        self.assertRegex(self.html, r'<template id="engine-template">\{\{\{ SCRIPT \}\}\}</template>')

    def test_all_shell_requests_are_local(self) -> None:
        attributes = re.findall(r'(?:src|href)\s*=\s*"([^"]+)"', self.html)
        self.assertTrue(attributes)
        for value in attributes:
            self.assertNotRegex(value, r"^(?:https?:)?//", value)
        self.assertNotIn("XMLHttpRequest", self.html)
        self.assertNotIn("fetch(", self.html)
        self.assertNotIn("http://", self.html)
        self.assertNotIn("https://", self.html)

    def test_required_failure_and_input_states_exist(self) -> None:
        for text in [
            'getContext("webgl2"',
            'typeof WebAssembly',
            "WebGL2 is required",
            "Web build not found",
            "Could not load the game engine",
            "The engine took too long to start",
            "retry-button",
            "Retry",
            "rotate-notice",
            "touch-controls",
            "pointerlockchange",
            "visibilitychange",
            'addEventListener("blur"',
            "checkpoint14:focus-lost",
            "checkpoint14:resume",
            "checkpoint14:restart",
            "DPR_CAP_DESKTOP = 2",
            "DPR_CAP_COARSE = 1.5",
        ]:
            with self.subTest(text=text):
                self.assertIn(text, self.html)

    def test_accessible_controls_and_ids(self) -> None:
        parser = IdCollector()
        parser.feed(self.html)
        self.assertEqual(len(parser.ids), len(set(parser.ids)), "duplicate id in shell")
        referenced = set(re.findall(r'\$\("([a-z0-9-]+)"\)', self.html))
        self.assertTrue(referenced)
        self.assertTrue(referenced.issubset(set(parser.ids)), referenced - set(parser.ids))
        for label in ["Move joystick", "Drag to look", "Fire", "Reload", "Swap weapon", "Aim down sights"]:
            self.assertIn(f'aria-label="{label}"', self.html)
        self.assertNotRegex(self.html, r"\son[a-z]+\s*=", "inline event handler found")

    def test_inline_script_parses(self) -> None:
        scripts = re.findall(r"<script(\s[^>]*)?>([\s\S]*?)</script>", self.html)
        self.assertEqual(len(scripts), 1)
        node = shutil.which("node")
        self.assertIsNotNone(node, "node is required to syntax-check the shell script")
        with tempfile.NamedTemporaryFile("w", suffix=".js", delete=False, encoding="utf-8") as handle:
            handle.write(scripts[0][1])
            script_path = handle.name
        try:
            completed = subprocess.run([node, "--check", script_path], capture_output=True, text=True)
        finally:
            Path(script_path).unlink(missing_ok=True)
        self.assertEqual(completed.returncode, 0, completed.stderr)

    def test_theme_has_design_tokens_and_states(self) -> None:
        for token in [
            "--cp-bg:",
            "--cp-surface:",
            "--cp-text:",
            "--cp-amber:",
            "--cp-danger:",
            "--cp-focus:",
            "--font-heading:",
            "--font-body:",
            "--space-1: 4px;",
            "--space-2: 8px;",
            "--radius-sm: 2px;",
            "--radius-md: 4px;",
            "--shadow-sm:",
            "--shadow-lg:",
            "--motion-fast:",
            "--motion-base:",
        ]:
            with self.subTest(token=token):
                self.assertIn(token, self.css)

    def test_theme_accessibility_and_responsive_rules(self) -> None:
        for rule in [
            ":focus-visible",
            ":disabled",
            "prefers-reduced-motion",
            'html[data-reduced-motion="true"]',
            "min-height: 44px",
            "min-width: 44px",
            "overflow: hidden",
            "@media (max-width: 480px)",
            "@media (max-height: 480px) and (orientation: landscape)",
            "@media (pointer: coarse) and (orientation: landscape)",
            "(orientation: portrait)",
            "touch-action: none",
            "font-variant-numeric: tabular-nums",
        ]:
            with self.subTest(rule=rule):
                self.assertIn(rule, self.css)
        self.assertNotIn("@import", self.css)
        self.assertNotIn("url(", self.css)
        self.assertNotIn("http://", self.css)
        self.assertNotIn("https://", self.css)
        self.assertEqual(self.css.count("{"), self.css.count("}"), "unbalanced CSS braces")


if __name__ == "__main__":
    unittest.main()
