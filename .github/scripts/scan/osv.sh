#!/usr/bin/env bash
# Scan the dependency manifests and write SARIF for the Security
# tab; findings and scanner errors both fail.
set -euo pipefail
source .github/scripts/lib/scan-verdict.sh

output="${1:-osv.sarif}"

status=0
osv-scanner scan --recursive --config osv-scanner.toml --format sarif --output-file "$output" ./ || status=$?

scan_verdict osv-scanner "$status" "$output" "found no known vulnerabilities" "reported known vulnerabilities" \
  "a false positive or an accepted risk belongs in osv-scanner.toml, with a reason and an expiry"
