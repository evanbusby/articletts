#!/usr/bin/env bash
# Demo that needs no model and no network: narrates the sample article with the fake backend.
#
#   ./examples/run_demo.sh [path-to-narrate-binary]
#
# The fake backend produces tones instead of speech, so the output is only useful for checking
# the pipeline (extraction, chapters, pauses, WAV/MP3/M4B writing).
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
narrate="${1:-$root/build/narrate}"
out="$root/build/demo"
mkdir -p "$out"

echo "--- plan (no audio) ---"
"$narrate" "$root/examples/sample_article.html" --dry-run | sed -n '1,12p'
echo "..."

echo
echo "--- WAV ---"
"$narrate" "$root/examples/sample_article.html" -o "$out/demo.wav" --backend fake --no-cache

echo
echo "--- M4B with chapters (needs ffmpeg; falls back to WAV with a warning) ---"
"$narrate" "$root/examples/sample_article.html" -o "$out/demo.m4b" --backend fake \
  --title "Lighthouse Keeping" --author "Narrate Demo" --no-cache

ls -l "$out"
