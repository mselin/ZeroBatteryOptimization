# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/sbom-add-pinned.py.

The pins are read from this repository's own CMake files, and the SBOM the
script adds them to is a small made-up file in a temporary directory.
"""

import importlib.machinery
import importlib.util
import json
import os
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRIPT = os.path.join(ROOT, "tools", "sbom-add-pinned.py")

loader = importlib.machinery.SourceFileLoader("sbom_add_pinned", SCRIPT)
spec = importlib.util.spec_from_loader("sbom_add_pinned", loader)
sbom_add_pinned = importlib.util.module_from_spec(spec)
loader.exec_module(sbom_add_pinned)


def sbom_file(directory, content):
    """A stand-in for syft's output: a JSON file with the given content."""
    path = os.path.join(directory, "sbom.json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(content, handle)
    return path


class PinnedComponentsTest(unittest.TestCase):
    def test_every_fetchcontent_pin_is_listed(self):
        with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as handle:
            pins = handle.read().count("GIT_TAG")
        components = sbom_add_pinned.pinned_components(ROOT)
        # One per GIT_TAG, plus the SDK archive.
        self.assertEqual(len(components), pins + 1)
        by_name = {component["name"]: component for component in components}
        self.assertEqual(set(by_name), {"lvgl", "fmt", "cardputerzero-sdk-bsp"})
        self.assertRegex(by_name["lvgl"]["cpe"], r"^cpe:2\.3:a:lvgl:lvgl:\d+\.\d+\.\d+:")
        self.assertRegex(by_name["fmt"]["cpe"], r"^cpe:2\.3:a:fmt:fmt:\d+\.\d+\.\d+:")
        sdk = by_name["cardputerzero-sdk-bsp"]
        self.assertRegex(sdk["hashes"][0]["content"], r"^[0-9a-f]{64}$")
        self.assertNotIn("${", sdk["externalReferences"][0]["url"])

    def test_components_are_added_once(self):
        with tempfile.TemporaryDirectory() as scratch:
            path = sbom_file(scratch, {"bomFormat": "CycloneDX", "components": [{"name": "kept"}]})
            for _ in range(2):
                sbom_add_pinned.main(["sbom-add-pinned.py", path, ROOT])
            with open(path, encoding="utf-8") as handle:
                names = [component["name"] for component in json.load(handle)["components"]]
        self.assertEqual(sorted(names), ["cardputerzero-sdk-bsp", "fmt", "kept", "lvgl"])

    def test_other_formats_are_refused(self):
        with tempfile.TemporaryDirectory() as scratch:
            path = sbom_file(scratch, {"spdxVersion": "SPDX-2.3"})
            with self.assertRaises(SystemExit):
                sbom_add_pinned.main(["sbom-add-pinned.py", path, ROOT])


if __name__ == "__main__":
    unittest.main()
