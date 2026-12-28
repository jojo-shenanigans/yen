"""Exercise release refusals without a tag, an API token or network access."""
import hashlib
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import guard

HERE = Path(__file__).resolve().parent
SHA = "a" * 40
OID = "b" * 40
NAME = "v1.2.3"


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.ref = {"object": {"type": "tag", "sha": OID}}
        self.tag = {"tag": NAME, "sha": OID, "object": {"type": "commit", "sha": SHA},
                    "verification": {"verified": True, "signature": "-----BEGIN SSH SIGNATURE-----"}}
        self.run_record = {"head_sha": SHA, "conclusion": "success"}
        self.analysis = {"category": ".github/workflows/codeql.yml:analyze", "commit_sha": SHA,
                         "results_count": 0, "rules_count": 58, "error": ""}

    def check(self, expect_success=False):
        responses = [{"visibility": "public"}, {"sha": SHA},
                     {"workflow_runs": [self.run_record]}, {"workflow_runs": [self.run_record]},
                     [self.analysis], self.ref, self.tag]
        env = dict(GITHUB_REPOSITORY=guard.REPO, GITHUB_SHA=SHA, GITHUB_REF=f"refs/tags/{NAME}",
                   GITHUB_REF_PROTECTED="true", APPROVED_TAG=OID)
        with patch.dict(os.environ, env), patch("sys.argv", ["guard.py", "publish"]), \
                patch.object(guard, "api", side_effect=responses) as api, \
                patch("subprocess.check_output", side_effect=[SHA, NAME[1:]]), \
                patch("subprocess.run") as command:
            if expect_success:
                guard.main()
                self.assertEqual(api.call_args.args[0], f"git/tags/{OID}")
                self.assertEqual(command.call_args.args[0][-2:], ["verify-tag", OID])
                self.assertTrue(command.call_args.kwargs["check"])
            else:
                with self.assertRaises(SystemExit):
                    guard.main()
                command.assert_not_called()

    def test_version_channels(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "src").mkdir()
            (root / "tests").mkdir()
            script = root / "tests/version.py"
            script.write_bytes((HERE.parents[1] / "tests/version.py").read_bytes())

            def check(value, tag):
                (root / "src/version.h").write_text(f'#define YEN_VERSION "{value}"\n')
                return subprocess.run(["python3", script, "--channel", tag], capture_output=True, text=True)

            for value, channel in [("1.2.3", "stable"), ("0.0.0+linux-x64.001", "stable"),
                                   ("1.2.3-beta.1", "prerelease"), ("1.2.3-rc.0+build.01", "prerelease"),
                                   ("1.2.3-01a", "prerelease")]:
                result = check(value, "v" + value)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.strip(), channel)
                self.assertEqual(subprocess.check_output(["python3", script], text=True).strip(), value)
            self.assertNotEqual(check("1.2.3-rc.1", "v1.2.3").returncode, 0)
            for value in ("01.2.3", "1.02.3", "1.2.03", "1.2", "1.2.3-", "1.2.3-rc.01",
                          "1.2.3-rc..1", "1.2.3+a/b", "1.2.3+", "1.2.3-rc_1", "1.2.3-" + "a" * 123):
                self.assertNotEqual(check(value, "v" + value).returncode, 0, value)

    def test_verified_tag(self):
        self.check(True)

    def test_rejections(self):
        for obj, key, value in [
            (self.ref["object"], "type", "commit"), (self.ref["object"], "sha", SHA),
            (self.tag, "tag", "v9.9.9"), (self.tag["object"], "sha", OID),
            (self.tag["object"], "type", "tag"), (self.tag["verification"], "verified", False),
            (self.tag["verification"], "signature", None), (self.run_record, "head_sha", OID),
            (self.run_record, "conclusion", "skipped"), (self.run_record, "conclusion", "failure"),
            (self.analysis, "commit_sha", OID), (self.analysis, "rules_count", 0),
            (self.analysis, "results_count", 1), (self.analysis, "error", "incomplete")
        ]:
            with self.subTest(key=key, value=value), patch.dict(obj, {key: value}):
                self.check()

    def test_wrong_signer(self):
        with patch.object(guard, "api", side_effect=[self.ref, self.tag]), \
                patch("subprocess.run", side_effect=[None, subprocess.CalledProcessError(1, "git")]):
            with self.assertRaises(subprocess.CalledProcessError):
                guard.check_tag(NAME, SHA)

    def test_moved_main(self):
        with patch.object(guard, "api", side_effect=[{"visibility": "public"}, {"sha": OID}]):
            with self.assertRaises(SystemExit):
                guard.check_main(SHA)

    def test_live_switch(self):
        # Export a shell function only in this subprocess to stand in for gh.
        for flag, success in [("enabled", True), ("disabled", False), ("", False)]:
            command = 'gh() { echo "$RESPONSE"; }; export -f gh; bash "$1"'
            response = '{"name":"YEN_RELEASES","value":"' + flag + '"}'
            result = subprocess.run(["bash", "-c", command, "test", HERE / "authorized.sh"],
                                    env=dict(os.environ, RESPONSE=response, GH_TOKEN="fixture"),
                                    capture_output=True)
            self.assertEqual(result.returncode == 0, success)

    def test_only_reviewed_assets(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dist = root / "dist"
            dist.mkdir()
            (root / "tests").mkdir()
            (root / "tests/version.py").write_text('print("1.2.3")')
            prefix = "yen-1.2.3-"
            names = [prefix + suffix for suffix in ("windows-x64.zip", "skill.zip")]
            manifest = dist / (prefix + "checksums.txt")
            for name in names:
                (dist / name).write_bytes(b"fixture")
            digest = hashlib.sha256(b"fixture").hexdigest()
            manifest.write_text("".join(f"{digest}  {name}\n" for name in names))
            expected = hashlib.sha256(manifest.read_bytes()).hexdigest()

            def verify(value):
                return subprocess.run(["bash", HERE / "verify.sh"], cwd=root, capture_output=True,
                                      env=dict(os.environ, EXPECTED_DIGEST=value)).returncode

            self.assertEqual(verify(expected), 0)
            self.assertNotEqual(verify("0" * 64), 0)
            (dist / ".extra").touch()
            self.assertNotEqual(verify(expected), 0)
            (dist / ".extra").unlink()
            (dist / names[0]).write_bytes(b"changed")
            self.assertNotEqual(verify(expected), 0)


if __name__ == "__main__":
    unittest.main()
