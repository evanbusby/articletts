#!/usr/bin/env bash
# Downloads a free English Piper voice, packaged for sherpa-onnx, into models/.
#
#   scripts/download_model.sh                  # default voice (en_US-amy-low)
#   scripts/download_model.sh <archive-url>    # any sherpa-onnx TTS model archive (.tar.bz2)
#
# Where to find other voices: the "tts-models" release of the sherpa-onnx project,
#   https://github.com/k2-fsa/sherpa-onnx/releases/tag/tts-models
# Archives named vits-piper-<language>-<voice>-<quality>.tar.bz2 work with `--model-type vits`.
# The default URL below follows that release's naming scheme; if it ever returns 404, open the
# page above, copy the link of a vits-piper archive and pass it as the argument.
set -euo pipefail

DEFAULT_URL="https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/vits-piper-en_US-amy-low.tar.bz2"
url="${1:-$DEFAULT_URL}"

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
models="$root/models"
mkdir -p "$models"

archive_name="$(basename "${url%%\?*}")"
case "$archive_name" in
  *.tar.bz2) ;;
  *) echo "error: expected a .tar.bz2 archive URL, got: $url" >&2; exit 1 ;;
esac

for tool in curl tar; do
  command -v "$tool" >/dev/null 2>&1 || { echo "error: '$tool' is required" >&2; exit 1; }
done

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

echo "Downloading $url"
curl --fail --location --progress-bar --output "$tmp/$archive_name" "$url"

echo "Unpacking into $models"
tar -xjf "$tmp/$archive_name" -C "$models"

voice_dir="$models/${archive_name%.tar.bz2}"
cat <<EOF

Done. Model directory: $voice_dir

Try it:
  build/narrate examples/sample_article.html -o demo.wav --model-dir "$voice_dir"

License and attribution notes (please read):
  * Piper voices are trained by the Piper project (https://github.com/rhasspy/piper) on public
    datasets. Each voice has its own license, which depends on the dataset it was trained on
    (some are public domain or CC0, some CC BY, some carry restrictions such as non-commercial
    use). Check the model card for your voice at
    https://huggingface.co/rhasspy/piper-voices and any LICENSE/MODEL_CARD file inside
    $voice_dir before redistributing audio or using it commercially.
  * The espeak-ng-data folder inside the archive is data from espeak-ng, which is licensed under
    the GNU GPL v3 or later. It is used for phonemization; keep this in mind if you redistribute
    the model directory.
  * sherpa-onnx itself is licensed under Apache 2.0.
  * Audio produced by Narrate is synthetic speech; disclose that where appropriate.
EOF
