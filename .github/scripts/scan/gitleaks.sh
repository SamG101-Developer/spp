#!/usr/bin/env bash
# Scan the repository for committed secrets and write SARIF
# for the Security tab.
set -euo pipefail
source .github/scripts/lib/scan-verdict.sh

output="${1:-gitleaks.sarif}"
mode="${2:-dir}"

case "$mode" in
  dir)
    # The working tree at this commit.
    scan=(dir .)
    ;;
  git)
    # Every reachable commit. Nightly only: rewriting history
    # is the only way to clear a finding here, so it cannot
    # gate a push.
    scan=(git . --log-opts=--all)
    ;;
  *)
    echo "::error::unknown scan mode '${mode}'; expected 'dir' or 'git'"
    exit 1
    ;;
esac

status=0
gitleaks "${scan[@]}" --report-format sarif --report-path "$output" --redact --verbose || status=$?

scan_verdict gitleaks "$status" "$output" "found no secrets" "found committed secrets" \
  "treat every match as live: rotate the credential first, then remove it from the tree" \
  "a false positive belongs in .gitleaks.toml as an allowlist entry, with a comment saying why"
