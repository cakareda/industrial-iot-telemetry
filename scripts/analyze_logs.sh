#!/usr/bin/env bash
# Summarises problems in log files.
#
# Usage:     ./scripts/analyze_logs.sh [log files...]   (default: logs/*.log)
# Exit code: 0 = no errors, 1 = errors found, 2 = no log files to read

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"

# Use the files given on the command line, or every file in logs/.
if [ "$#" -gt 0 ]; then
    files=("$@")
else
    files=("$REPO_ROOT"/logs/*.log)
fi

for f in "${files[@]}"; do
    if [ ! -f "$f" ]; then
        echo "Log file not found: $f" >&2
        exit 2
    fi
done

# Lines that count as a problem / as an error (case-insensitive).
PROBLEM_PATTERN='error|warning|failed|dropping'
ERROR_PATTERN='error|failed'

echo "== Lines per file"
wc -l "${files[@]}"

echo
echo "== Problem lines per file"
for f in "${files[@]}"; do
    # grep -c counts matching lines; "|| true" because grep exits 1 when it finds nothing.
    count=$(grep -ciE "$PROBLEM_PATTERN" "$f" || true)
    printf '%6d  %s\n' "$count" "$f"
done

echo
echo "== Most frequent problems (top 5)"
# 1. grep:      keep only problem lines (-h: without file names)
# 2. sed:       remove the Python timestamp at the start of the line
# 3. sed:       replace every number with N, so "failed after 3s" and
#               "failed after 5s" are counted as the same problem
# 4. sort|uniq -c|sort -rn: count identical lines, most frequent first
grep -hiE "$PROBLEM_PATTERN" "${files[@]}" \
    | sed -E 's/^[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9:,]+ //' \
    | sed -E 's/[0-9]+/N/g' \
    | sort | uniq -c | sort -rn | head -n 5 \
    || true

errors=$(cat "${files[@]}" | grep -ciE "$ERROR_PATTERN" || true)

echo
if [ "$errors" -eq 0 ]; then
    echo "== Summary: no errors"
    exit 0
else
    echo "== Summary: $errors error line(s)"
    exit 1
fi
