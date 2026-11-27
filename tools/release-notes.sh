#!/usr/bin/env bash
# Prints the CHANGELOG.md section for a release, the text under its
# "## <tag>" heading, and fails if there's none or it's empty, so that a
# release can't go out without notes.
#
# Usage: tools/release-notes.sh <tag> [CHANGELOG.md]
set -euo pipefail

tag="${1:?usage: $0 <tag> [changelog]}"
changelog="${2:-CHANGELOG.md}"

notes=$(awk -v heading="## $tag" '
  { line = $0; sub(/[ \t\r]+$/, "", line) }
  line == heading { capture = 1; next }
  capture && /^## / { exit }
  capture { print }
' "$changelog")

if ! grep -q '[^[:space:]]' <<< "$notes"; then
  echo "No notes for $tag in $changelog: add a \"## $tag\" section to it before tagging." >&2
  exit 1
fi

printf '%s\n' "$notes"
