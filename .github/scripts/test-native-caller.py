"""Exact Streaming Media Source payload and version-specific dependency policy."""
import importlib.util
import os
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, os.environ["OBS_CI_SCRIPTS"])
spec = importlib.util.spec_from_file_location("hook", Path(__file__).with_name("ci-native.py"))
hook = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hook)


class NativeTests(unittest.TestCase):
    def test_version_specific_websocket_pin(self):
        expected = {"32.2.0": "1ef34bf48110c2a18184e50e41cd0b1a855e2147",
                    "33.0.3": "e28f84975984340e84fc4879cfc05741cc0afde1"}
        for version, rev in expected.items():
            url, digest = hook.websocket_header_pin(version)
            self.assertEqual(url, f"https://raw.githubusercontent.com/obsproject/obs-websocket/{rev}/lib/obs-websocket-api.h")
            self.assertEqual(digest, "c29e8e38ee66c36db79cae86217ab0f270aad39f97e82090809d087c281b7948")
        with self.assertRaises(ValueError):
            hook.websocket_header_pin("33.1.0")

    def test_linux_receipt_requires_actual_async_image_test(self):
        hook.verify_linux_receipt({"passed": ["async-image-source-test"]})
        for result in ({}, {"passed": None}, {"passed": "async-image-source-test"}, {"passed": ["other"]}, [], {"passed": ["async-image-source-test", 7]}):
            with self.subTest(result=result), self.assertRaises(ValueError):
                hook.verify_linux_receipt(result)

    def test_missing_repository_notice(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with self.assertRaisesRegex(ValueError, "Source notice missing from repository"):
                hook.stage(root, root / "installed", root / "stage", "linux-x86_64", "32.2.0")
            self.assertFalse((root / "stage").exists())

    def test_directory_symlink_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp); installed = root / "installed"
            (installed / "data/licenses").mkdir(parents=True)
            (installed / "obs-streaming-media.so").write_bytes(b"native")
            for name, path in hook.NOTICE_SOURCES.items():
                (installed / "data/licenses" / name).write_bytes((ROOT / path).read_bytes())
            outside = root / "outside"; outside.mkdir()
            try:
                (installed / "unexpected-link").symlink_to(outside, target_is_directory=True)
            except OSError as exc:
                if os.name == "nt" and getattr(exc, "winerror", None) == 1314:
                    self.skipTest("Windows runner lacks symlink privilege")
                raise
            with self.assertRaisesRegex(ValueError, "Unexpected symlink"):
                hook.stage(ROOT, installed, root / "stage", "linux-x86_64", "33.0.3")

    def test_unsupported_target(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with self.assertRaisesRegex(ValueError, "Unsupported native target"):
                hook.stage(ROOT, root / "installed", root / "stage", "unknown", "32.2.0")

    def test_exact_notice_inventory_all_layouts(self):
        self.assertEqual(set(hook.NOTICE_SOURCES), {"LICENSE", "licensing.md", "MINGCUTE-LICENSE.txt", "MINGCUTE-NOTICE.md"})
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
