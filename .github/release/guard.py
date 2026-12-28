"""Read-only release checks. Fail closed on missing data or authorization."""
import json
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = "jojo-shenanigans/yen"


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def api(path):
    return json.loads(subprocess.check_output(["gh", "api", f"repos/{REPO}/{path}".rstrip("/")]))


def check_main(sha):
    require(api("")["visibility"] == "public", "Unexpected repository visibility")
    require(api("commits/main")["sha"] == sha, "main moved")
    for workflow in ("ci", "codeql"):
        runs = api(f"actions/workflows/{workflow}.yml/runs?branch=main&event=push&head_sha={sha}&per_page=1")
        latest = runs["workflow_runs"]
        require(latest and latest[0]["head_sha"] == sha and latest[0]["conclusion"] == "success",
                f"Missing successful {workflow} push run for main")
    analyses = api("code-scanning/analyses?ref=refs/heads/main&tool_name=CodeQL&per_page=1")
    require(analyses and analyses[0]["commit_sha"] == sha and not analyses[0]["error"]
            and analyses[0]["category"] == ".github/workflows/codeql.yml:analyze"
            and analyses[0]["rules_count"] > 0 and analyses[0]["results_count"] == 0,
            "Expected a clean CodeQL analysis of main")


def check_tag(name, sha, expected=None):
    # checkout can resolve an annotated tag to its commit. Read the remote object instead.
    ref = api(f"git/ref/tags/{name}")["object"]
    oid = ref["sha"]
    require(ref["type"] == "tag" and re.fullmatch("[0-9a-f]{40}", oid), "Expected an annotated tag")
    require(expected is None or expected == oid, "Tag object changed during approval")
    tag = api(f"git/tags/{oid}")
    require(tag["sha"] == oid and tag["tag"] == name and tag["verification"]["verified"] is True
            and (tag["verification"]["signature"] or "").startswith("-----BEGIN SSH SIGNATURE-----")
            and tag["object"]["type"] == "commit" and tag["object"]["sha"] == sha,
            "Expected a verified tag pointing directly to main")
    # Independently restrict the signing key. A verified GitHub identity alone is insufficient.
    subprocess.run(["git", "fetch", "--no-tags", "--depth=1", "origin", f"refs/tags/{name}"], check=True)
    signers = Path(__file__).with_name("allowed_signers").resolve()
    subprocess.run(["git", "-c", f"gpg.ssh.allowedSignersFile={signers}", "verify-tag", oid], check=True)
    return oid


def main():
    mode = sys.argv[1]
    sha = os.environ["GITHUB_SHA"]
    require(os.environ["GITHUB_REPOSITORY"] == REPO and re.fullmatch("[0-9a-f]{40}", sha),
            "Unexpected release context")
    require(subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip() == sha,
            "Unexpected checkout")
    check_main(sha)
    if mode == "rehearse":
        require(os.environ["GITHUB_REF"] == "refs/heads/main", "Rehearse on main")
        return
    require(mode in ("authorize", "publish"), "Invalid operation")
    version = subprocess.check_output([sys.executable, "tests/version.py"], text=True).strip()
    name = f"v{version}"
    require(os.environ["GITHUB_REF"] == f"refs/tags/{name}" and os.environ["GITHUB_REF_PROTECTED"] == "true",
            "Expected a protected version tag")
    oid = check_tag(name, sha, os.environ["APPROVED_TAG"] if mode == "publish" else None)
    if mode == "authorize":
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="ascii") as output:
            print(f"tag_oid={oid}", file=output)


if __name__ == "__main__":
    main()
