#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mselin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Add the sources that CMake downloads to a CycloneDX SBOM.

syft reads package manifests, so it does not see what the build fetches by
itself: LVGL and fmt (FetchContent, pinned by commit) and the CardputerZero
SDK archive (pinned by SHA-256). This script reads those pins from the CMake
files and adds them as components, so the SBOM lists them and grype can match
LVGL and fmt against known vulnerabilities through their CPE names.

Usage: sbom-add-pinned.py SBOM.cdx.json [SOURCE_DIR]
"""

import json
import os
import re
import sys


def main(argv):
    if len(argv) not in (2, 3):
        raise SystemExit(__doc__.strip().splitlines()[-1])
    sbom_path = argv[1]
    source_dir = argv[2] if len(argv) == 3 else "."
    with open(sbom_path, encoding="utf-8") as handle:
        sbom = json.load(handle)
    if sbom.get("bomFormat") != "CycloneDX":
        raise SystemExit(f"error: {sbom_path} is not a CycloneDX JSON SBOM")
    added = pinned_components(source_dir)
    names = {component["name"] for component in added}
    # The build cannot work without LVGL: if it is missing here, the pin was
    # reworded and this script no longer reads it.
    if "lvgl" not in names:
        raise SystemExit("error: the LVGL pin was not found in CMakeLists.txt")
    known = {component.get("bom-ref") for component in sbom.get("components", [])}
    sbom.setdefault("components", []).extend(c for c in added if c["bom-ref"] not in known)
    with open(sbom_path, "w", encoding="utf-8") as handle:
        json.dump(sbom, handle, indent=2)
        handle.write("\n")
    for component in added:
        print(f"{component['name']} {component['version']}")


def pinned_components(source_dir):
    with open(os.path.join(source_dir, "CMakeLists.txt"), encoding="utf-8") as handle:
        components = git_components(handle.read())
    toolchain = os.path.join(source_dir, "cmake", "toolchains", "cp0-aarch64-linux-gnu.cmake")
    with open(toolchain, encoding="utf-8") as handle:
        components.append(sdk_component(handle.read()))
    return components


# A FetchContent block as this project writes it: the repository, a comment
# that starts with the release the commit belongs to, then the commit.
GIT_PIN = re.compile(
    r"GIT_REPOSITORY\s+https://github\.com/(?P<owner>[\w.-]+)/(?P<repo>[\w.-]+?)\.git\s+"
    r"#\s*v?(?P<version>\d+(?:\.\d+)+)[^\n]*\n\s*"
    r"GIT_TAG\s+(?P<commit>[0-9a-f]{40})\b"
)

# CPE vendor and product, where they differ from the GitHub names.
CPE_NAMES = {("fmtlib", "fmt"): ("fmt", "fmt")}

def git_components(cmake_text):
    components = []
    for pin in GIT_PIN.finditer(cmake_text):
        owner, repo = pin["owner"], pin["repo"]
        vendor, product = CPE_NAMES.get((owner, repo), (owner, repo))
        version, commit = pin["version"], pin["commit"]
        url = f"https://github.com/{owner}/{repo}"
        components.append(
            {
                "type": "library",
                "bom-ref": f"pinned-{repo}-{commit}",
                "name": repo,
                "version": version,
                "cpe": f"cpe:2.3:a:{vendor}:{product}:{version}:*:*:*:*:*:*:*",
                "purl": f"pkg:generic/{repo}@{version}?vcs_url=git%2B{url}.git%40{commit}",
                "externalReferences": [{"type": "vcs", "url": f"{url}/tree/{commit}"}],
            }
        )
    return components


# The SDK archive is one download, named by three cache variables of the
# cross toolchain file.
SDK_VERSION = re.compile(r'set\(CM0_SDK_VERSION\s+"v?([^"]+)"')
SDK_URL = re.compile(r'set\(CM0_SDK_URL\s+"([^"]+)"')
SDK_SHA256 = re.compile(r'set\(CM0_SDK_SHA256\s+"([0-9a-f]{64})"')


def sdk_component(toolchain_text):
    version = SDK_VERSION.search(toolchain_text)
    url = SDK_URL.search(toolchain_text)
    sha256 = SDK_SHA256.search(toolchain_text)
    if not (version and url and sha256):
        raise SystemExit("error: SDK version, URL or SHA-256 not found in the toolchain file")
    download = url[1].replace("${CM0_SDK_VERSION}", "v" + version[1])
    return {
        "type": "library",
        "bom-ref": f"pinned-sdk-{sha256[1]}",
        "name": "cardputerzero-sdk-bsp",
        "version": version[1],
        "purl": f"pkg:generic/cardputerzero-sdk-bsp@{version[1]}?checksum=sha256:{sha256[1]}",
        "hashes": [{"alg": "SHA-256", "content": sha256[1]}],
        "externalReferences": [{"type": "distribution", "url": download}],
    }


if __name__ == "__main__":
    main(sys.argv)
