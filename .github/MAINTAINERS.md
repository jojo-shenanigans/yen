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

## Authorizing a prerelease

1. Update src/version.h, skill compatibility and CHANGELOG.md through a signed
   PR. Verify docs, native and wine for the merged main revision.
2. Confirm release environment approval is restricted to the owner, administrator
   bypass is disabled and the deployment policy allows only v* tags. Confirm the
   repository variable YEN_RELEASES is absent outside an authorized release window.
3. With explicit approval, create a signed annotated vX.Y.Z tag at the reviewed
   main commit. Verify the tag locally and on GitHub. Set YEN_RELEASES to enabled
   and manually dispatch release on that tag. Review the revision, rebuild and
   checksums before approving the environment. Remove the variable afterward,
   including on failure.
4. Verify each downloaded ZIP with `gh attestation verify FILE --repo jojo-shenanigans/yen`
   and check the manifest with `sha256sum -c yen-X.Y.Z-checksums.txt`.
   Never move a released tag. Correct defects in a new version.
