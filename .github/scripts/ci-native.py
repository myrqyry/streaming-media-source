"""Streaming Media Source requirements; common infrastructure is in shared CI."""
from pathlib import Path
import subprocess
import sys
import native_caller as caller
import native_sdk as sdk
import native_ctest

MODULE = "obs-streaming-media"
SOURCE_PACKAGE = True
# Consumed by shared native_caller.py on Windows/macOS; Linux uses 60s.
NATIVE_TEST_TIMEOUT = 90
WEBSOCKET_REVISIONS = {"32.2.0": "1ef34bf48110c2a18184e50e41cd0b1a855e2147",
                       "33.0.3": "e28f84975984340e84fc4879cfc05741cc0afde1"}
WEBSOCKET_SHA256 = "c29e8e38ee66c36db79cae86217ab0f270aad39f97e82090809d087c281b7948"
NOTICE_SOURCES = {"LICENSE": "LICENSE", "licensing.md": "docs/licensing.md",
                  "MINGCUTE-LICENSE.txt": "MINGCUTE-LICENSE.txt", "MINGCUTE-NOTICE.md": "MINGCUTE-NOTICE.md"}


def websocket_header_pin(version):
    sdk.sdk_pin(version)
    return (f"https://raw.githubusercontent.com/obsproject/obs-websocket/{WEBSOCKET_REVISIONS[version]}/lib/obs-websocket-api.h", WEBSOCKET_SHA256)


def configure(root, work, target, version):
    url, digest = websocket_header_pin(version)
    header = work / "obs-websocket-api.h"
    sdk.download(url, header, digest)
    return [f"-DOBS_WEBSOCKET_INCLUDE_DIR={work.as_posix()}", "-DSTREAMING_MEDIA_RUNTIME_DIR=",
            "-DSTREAMING_MEDIA_PACKAGE_LAYOUT=" + ("legacy" if version == "32.2.0" else "modern")]


def stage(root, installed, payload, target, version):
    assets = {}
    for name, source in NOTICE_SOURCES.items():
        path = root / source
        if not path.is_file():
            raise ValueError(f"Source notice missing from repository: {path}")
        assets["licenses/" + name] = path.read_bytes()
    return caller.stage_standard_install(installed, payload, MODULE, target, version, None, assets=assets)


def verify_linux_receipt(observed):
    passed = observed.get("passed") if isinstance(observed, dict) else None
    if not isinstance(passed, list) or any(not isinstance(name, str) for name in passed):
        raise ValueError("Invalid shared CTest receipt: expected passed test names")
    if "async-image-source-test" not in passed:
        raise ValueError("Missing Linux async image runtime test")


def linux_test(root, work, build, binary, prefix, env, minimum, config):
    sdk.run("xvfb-run", "-a", sys.executable, Path(native_ctest.__file__), "run", "--build", build,
            "--output", work / "ctest-evidence", "--config", config, "--minimum-tests", minimum,
            "--test-timeout", 60, env=env)
    import json
    observed = json.loads((work / "ctest-evidence/CTEST.json").read_text())
    verify_linux_receipt(observed)
    dynamic = subprocess.check_output(["readelf", "-d", str(binary)], text=True, env=env)
    if "(RPATH)" in dynamic or "(RUNPATH)" in dynamic:
        raise ValueError("Unexpected embedded runtime search path")
