"""Fail closed before SDK provisioning for unsupported pilot configurations."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PIN = "82f5fd2fd93769d415d9450017ffea1ada2a7486"


class Adapter(unittest.TestCase):
    def test_rejects_out_of_scope_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            env = {**os.environ, "MODULE":"obs-streaming-media",
                   "PUBLIC_NAME":"streaming-media-source","TARGET":"linux-x86_64",
                   "OBS_VERSION":"32.2.0","ARCHIVE":"obs-streaming-media-linux-x86_64-obs32.2.0-test.tar.gz",
                   "MINIMUM_TESTS":"10","RUNNER_TEMP":tmp,
                   "OBS_CI_ENGINE_ROOT":str(path/"nonexistent-engine"),
                   "ENGINE_REVISION":PIN, "OBS_CI_LINUX_SDK_CACHE":"false"}
            for override, message in (
                ({"MODULE":"other"}, "Unsupported pilot module"),
                ({"PUBLIC_NAME":"other"}, "Unsupported pilot module"),
                ({"TARGET":"windows-x64"}, "Unsupported pilot target"),
                ({"OBS_VERSION":"33.0.3"}, "Unsupported pilot target"),
                ({"ARCHIVE":"wrong.tar.gz"}, "Unexpected archive"),
                ({"MINIMUM_TESTS":"9"}, "Minimum test floor"),
                ({"OBS_CI_LINUX_SDK_CACHE":"true"}, "SDK caching is disabled"),
                ({"ENGINE_REVISION":"a"*40}, "Unexpected engine revision"),
                ({"GITHUB_ACTIONS":"true","STREAMING_LOCAL_SDK":tmp}, "Local SDK forbidden"),
                ({}, "Missing engine checkout"),
            ):
                with self.subTest(override=override):
                    proc = subprocess.run(["bash", str(ROOT/".github/scripts/ci-verify.sh")],
                                          env={**env,**override},capture_output=True,text=True)
                    self.assertNotEqual(proc.returncode,0)
                    self.assertIn(message,proc.stderr)
                    self.assertFalse((path/"plugin-ci").exists())


if __name__=="__main__":
    unittest.main()
