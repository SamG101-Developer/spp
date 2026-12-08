# shellcheck shell=bash
# scan_verdict <tool> <status> <report> <clean> <found> [hint...]:
# report a SARIF scanner's exit status, then exit with it. 0 is
# clean and 1 is findings; anything else means the scan did not
# finish, so the result is unknown, not clean. Clean and findings
# alike must have written the report.
scan_verdict() {
  local tool="$1" status="$2" report="$3" clean="$4" found="$5" hint
  shift 5
  case "$status" in
    0) echo "${tool} ${clean}" ;;
    1)
      echo "::error::${tool} ${found}; see the SARIF results in the Security tab"
      for hint in "$@"; do echo "  ${hint}"; done
      ;;
    *)
      echo "::error::${tool} failed to complete (exit ${status}); the scan result is unknown, not clean"
      exit "$status"
      ;;
  esac
  if ! [ -f "$report" ]; then
    echo "::error::${tool} exited ${status} but wrote no report to ${report}"
    exit 1
  fi
  exit "$status"
}
