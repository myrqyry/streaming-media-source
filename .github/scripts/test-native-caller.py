"""Exact Streaming Media Source payload and version-specific dependency policy."""
import importlib.util
import os
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, os.environ["OBS_CI_SCRIPTS"])
spec = importlib.util.spec_from_file_location("hook", Path(__file__).with_name("ci-native.py"))
hook = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hook)


class NativeTests(unittest.TestCase):
    def test_version_specific_websocket_pin(self):
        for version, rev in hook.WEBSOCKET_REVISIONS.items():
            with patch.object(hook.sdk, "download") as download:
                args = hook.configure(ROOT, Path("work"), "windows-x64", version)
                download.assert_called_once_with(f"https://raw.githubusercontent.com/obsproject/obs-websocket/{rev}/lib/obs-websocket-api.h", Path("work/obs-websocket-api.h"), hook.WEBSOCKET_SHA256)
                self.assertIn("-DSTREAMING_MEDIA_RUNTIME_DIR=", args)
                self.assertIn("-DSTREAMING_MEDIA_PACKAGE_LAYOUT=" + ("legacy" if version == "32.2.0" else "modern"), args)
        with self.assertRaises(ValueError):
            hook.configure(ROOT, Path("work"), "windows-x64", "33.1.0")

    def test_exact_notice_inventory_all_layouts(self):
        for target in ("linux-x86_64", "windows-x64", "macos-arm64", "macos-x86_64"):
            for version in ("32.2.0", "33.0.3"):
                with self.subTest(target=target, version=version), tempfile.TemporaryDirectory() as tmp:
                    root = Path(tmp); installed = root / "installed"
                    binary, data, _ = hook.caller.layout(root / "expected", hook.MODULE, target, version)
                    base = root / "expected" if target.startswith("macos-") else root / "expected" / hook.MODULE
                    source = installed / binary.relative_to(base)
                    source.parent.mkdir(parents=True)
                    source.write_bytes(b"native")
                    notices = installed / data.relative_to(base) / "licenses"
                    notices.mkdir(parents=True)
                    if target.startswith("macos-"):
                        (source.parent.parent / "Info.plist").write_bytes(plistlib.dumps({"CFBundleExecutable":hook.MODULE, "CFBundlePackageType":"BNDL"}))
                    for name, path in hook.NOTICE_SOURCES.items():
                        (notices / name).write_bytes((ROOT / path).read_bytes())
                    self.assertEqual(hook.stage(ROOT, installed, root / "expected", target, version), binary)
                    extra = notices / "extra.txt"; extra.touch()
                    with self.assertRaises(ValueError): hook.stage(ROOT, installed, root / "extra", target, version)
                    extra.unlink()
                    license_file = notices / "MINGCUTE-LICENSE.txt"
                    original = license_file.read_bytes(); license_file.unlink()
                    with self.assertRaises(ValueError): hook.stage(ROOT, installed, root / "missing", target, version)
                    license_file.write_bytes(b"altered")
                    with self.assertRaises(ValueError): hook.stage(ROOT, installed, root / "altered", target, version)
                    license_file.write_bytes(original)
                    self.assertTrue(hook.stage(ROOT, installed, root / "restored", target, version).is_file())


if __name__ == "__main__": unittest.main()
