#!/bin/bash
# Run manually after a separately authorized visibility change.
set -euo pipefail
repo=repos/jojo-shenanigans/yen
org=orgs/jojo-shenanigans
if [[ $(gh api "$repo" --jq .visibility) != public ]]; then
  echo "Refusing to apply public settings to a non-public repository." >&2
  exit 1
fi
id=$(gh api "$repo" --jq .id)
baseline=$(gh api "$org/code-security/configurations" --jq '.[] | select(.name == "Public baseline" and .secret_scanning == "enabled" and .secret_scanning_push_protection == "enabled" and .private_vulnerability_reporting == "enabled") | .id')
[[ $id =~ ^[0-9]+$ && $baseline =~ ^[0-9]+$ ]]
gh api -X PUT "$repo/actions/permissions/fork-pr-contributor-approval" -f approval_policy=all_external_contributors
gh api -X POST "$org/code-security/configurations/$baseline/attach" -f scope=selected -F "selected_repository_ids[]=$id"
echo "Configuration queued. Verify the effective controls after GitHub finishes applying it."
