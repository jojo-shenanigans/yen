#!/bin/bash
# The queued vars context cannot establish that the switch is still on.
set -euo pipefail
: "${GH_TOKEN:?Missing Variables reader in the release environment}"
gh api repos/jojo-shenanigans/yen/actions/variables/YEN_RELEASES |
  jq -e '.name == "YEN_RELEASES" and .value == "enabled"' >/dev/null
