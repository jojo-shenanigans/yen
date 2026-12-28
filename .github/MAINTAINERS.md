# Maintainer checks

## Before changing visibility

Obtain separate owner approval for visibility and for distribution. Review the
exact main SHA, signatures, all refs, Actions logs and artifacts. Let private
artifacts expire. Run `gitleaks git --log-opts='--all --full-history' --redact`.
Check the MIT attribution, Spleen notice, linked DLLs and MinGW and GCC notices.
Confirm the security mailbox works. Keep the organization’s private settings
until the owner authorizes the transition.

## Public repository settings

After approval and the visibility change, an organization administrator can run
`bash .github/public-settings.sh` to require approval for external workflows and
assign the organization's Public baseline to yen only. The script cannot change
visibility. The [fork policy](https://docs.github.com/en/rest/actions/permissions)
and [organization configuration](https://docs.github.com/en/rest/code-security/configurations)
require separate permissions. Confirm private reporting,
secret scanning, push protection, dependency graph and Dependabot alerts and
updates. Require approval for workflows from all outside collaborators. Keep
fork tokens read-only and secrets unavailable. Check CodeQL after the first
public validation. Use the advanced workflow in this repository without enabling
a second default configuration. Review the rules on main and v* after any plan
or visibility change. Keep Actions pinned and all runners on Linux.

## Rehearsing a release

After a signed PR lands, wait for the validation and CodeQL push runs on that
exact main commit. Dispatch the release workflow on main with **publish unchecked**.
The default path checks main and CodeQL, runs the full Linux validation suite,
then rebuilds both archives in a fresh Ubuntu job. It needs no tag, release
environment, secret or write access. PR validation also exercises the rebuild.

Only the SHA-256 digest of the tested manifest passes between jobs. The validation
summary lists the archive hashes. No packages are uploaded to Actions. If the
rebuild differs, check the runner image and compiler and distribution license
files. Investigate before starting another run. Never replace the expected hash.

## Authorizing a release

Use a lowercase v followed by the exact SemVer in src/version.h (up to
128 ASCII characters excluding v). A stable tag such as v1.2.3 becomes
Latest. A prerelease such as v1.2.3-rc.1 is marked as a prerelease.
Build metadata such as +build.7 does not affect the channel. Both channels
use generated notes. Check the channel locally with
`python3 tests/version.py --channel "v$(python3 tests/version.py)"`.
The [reviewed v0.3.0 notes](v0.3.0.md) remain historical.

1. Update src/version.h, skill compatibility and CHANGELOG.md through a signed
   PR. Rehearse the merged revision. Confirm that the main ruleset requires CodeQL
   and that v* updates and deletions are blocked even for administrators.
2. Check the release environment. Only the owner should approve, administrator
   bypass must be disabled and deployment must be limited to v* tags. For the
   approved window, supply YEN_VARIABLES_READER only as a release environment
   secret. Use a short-lived token scoped to yen with repository Variables read
   and no write access. The live [variable endpoint](https://docs.github.com/en/rest/actions/variables#get-a-repository-variable)
   needs this permission. Missing or revoked access blocks distribution.
3. Only with explicit owner approval, sign an annotated version tag at the
   reviewed main SHA using the SSH key in .github/release/allowed_signers.
   Verify the local tag and version before pushing. Verify the remote signature.
   A key rotation requires a separate reviewed change before signing.
4. Set the repository variable YEN_RELEASES to enabled. Manually dispatch release
   on the protected tag with publish checked. Verify the revision and hashes
   in validation before approving the release environment. The job verifies
   the same tag object and current main again, rebuilds the archives and checks
   live authorization before attesting and again before publishing.
5. To revoke approval, remove YEN_RELEASES and cancel the run immediately.
   Remove the variable and revoke the temporary reader after each window,
   including failures. Check for existing attestations or a partial release
   before retrying. Never move a published tag.
6. Verify each ZIP with `gh attestation verify FILE --repo jojo-shenanigans/yen`
   and check the manifest with `sha256sum -c yen-X.Y.Z-checksums.txt`.
