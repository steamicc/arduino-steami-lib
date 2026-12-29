#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Compares tests/vectors/*.json with their reference in a clone of micropython-steami-lib:
#
#     scripts/check-shared-vectors.sh ../micropython-steami-lib
#
# Lists the copies that differ, and exits 1. In GitHub Actions, it opens or closes the issue named
# by TITLE instead, and exits 0.

set -euo pipefail

reference=${1:?usage: check-shared-vectors.sh <clone of micropython-steami-lib>}
cd "$(dirname "$0")/.."

# "_origin", in a copy only, says where it comes from.
content() { jq -S 'del(._origin)' "$1"; }

stale=()
for copy in tests/vectors/*.json; do
    name=$(basename "$copy")
    source="$reference/tests/vectors/$name"
    [ -f "$source" ] || source="$reference/tests/golden/$name"
    if [ ! -f "$source" ]; then
        stale+=("- \`$name\`: no longer in micropython-steami-lib")
    elif [ "$(content "$copy")" != "$(content "$source")" ]; then
        stale+=("- \`$name\`: differs")
    fi
done
for source in "$reference"/tests/vectors/*.json; do
    name=$(basename "$source")
    [ -f "tests/vectors/$name" ] || stale+=("- \`$name\`: not copied yet")
done

if [ ${#stale[@]} -gt 0 ]; then
    printf '%s\n' "${stale[@]}"
else
    echo "The copies are up to date."
fi
if [ -z "${GITHUB_ACTIONS:-}" ]; then
    [ ${#stale[@]} -eq 0 ]
    exit
fi

issue=$(gh issue list --state open --author 'app/github-actions' --limit 100 --json number,title \
    --jq "[.[] | select(.title == env.TITLE) | .number][0] // empty")
if [ ${#stale[@]} -eq 0 ]; then
    [ -z "$issue" ] || gh issue close "$issue" --comment "The copies are up to date."
elif [ -z "$issue" ]; then
    gh issue create --title "$TITLE" --body "$(printf '%s\n' \
        "These copies of \`tests/vectors/\` are not those of the \`main\` branch of micropython-steami-lib:" \
        "" "${stale[@]}" "" \
        "Copy the files, then follow \`tests/TESTING.md\` to rewrite the C++ headers.")"
fi
