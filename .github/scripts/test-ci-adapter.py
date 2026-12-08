"""Fail closed before SDK provisioning for unsupported pilot configurations."""
import os
import re
import shutil
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PIN = re.search(r"^\s+engine-revision: ([0-9a-f]{40})$", (ROOT / ".github/workflows/ci.yml").read_text(), re.M).group(1)


def shell_executable():
    # Use the same Git Bash that launched the caller on Windows, not WSL bash.
    explicit = os.environ.get("STREAMING_CI_BASH")
    if explicit:
        return explicit
    if os.name == "nt":
        git = shutil.which("git")
        if git:
            candidate = Path(git).resolve().parent.parent / "bin/bash.exe"
            if candidate.is_file():
                return str(candidate)
        raise RuntimeError("Git Bash not found; supply STREAMING_CI_BASH")
    return "bash"

class Adapter(unittest.TestCase):
    def test_rejects_out_of_scope_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            env = {**os.environ, "MODULE":"obs-streaming-media",
                   "PUBLIC_NAME":"streaming-media-source","TARGET":"linux-x86_64",
                   "OBS_VERSION":"32.2.0","ARCHIVE":"obs-streaming-media-linux-x86_64-obs32.2.0-test.tar.gz",
                   "MINIMUM_TESTS":"12", "OBS_CI_NATIVE_MINIMUM_TESTS":"11", "GITHUB_ACTIONS":"false", "OBS_CI_LOCAL_SDK":"", "STREAMING_LOCAL_SDK":"","RUNNER_TEMP":tmp,
                   "OBS_CI_ENGINE_ROOT":str(path/"nonexistent-engine"),
                   "ENGINE_REVISION":PIN, "OBS_CI_LINUX_SDK_CACHE":"false"}
            for override, message in (
                ({"MODULE":"other"}, "Unsupported module"),
                ({"PUBLIC_NAME":"other"}, "Unsupported module"),
                ({"TARGET":"unknown"}, "Unsupported target"),
                ({"OBS_VERSION":"33.1.0"}, "Unsupported OBS version"),
                ({"ARCHIVE":"wrong.tar.gz"}, "Unexpected archive"),
                ({"MINIMUM_TESTS":"11"}, "Minimum test floor"),
                ({"TARGET":"windows-x64", "ARCHIVE":"obs-streaming-media-windows-x64-obs32.2.0-test.zip", "OBS_CI_NATIVE_MINIMUM_TESTS":"10"}, "Native test floor"),
                ({"OBS_CI_LINUX_SDK_CACHE":"true"}, "SDK caching is disabled"),
                ({"ENGINE_REVISION":"a"*40}, "Unexpected engine revision"),
                ({"GITHUB_ACTIONS":"true","STREAMING_LOCAL_SDK":tmp}, "Local SDK forbidden"),
                ({"GITHUB_ACTIONS":"true","OBS_CI_LOCAL_SDK":tmp}, "Local SDK forbidden"),
                ({}, "Missing engine checkout"),
            ):
                with self.subTest(override=override):
                    proc = subprocess.run([shell_executable(), ".github/scripts/ci-verify.sh"], cwd=ROOT,
                                          env={**env,**override},capture_output=True,text=True)
                    self.assertNotEqual(proc.returncode,0)
                    self.assertIn(message,proc.stderr, f"exit={proc.returncode} stdout={proc.stdout!r} stderr={proc.stderr!r}")
                    self.assertFalse((path/"plugin-ci").exists())


if __name__=="__main__":
    unittest.main()
