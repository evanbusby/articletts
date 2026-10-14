# Narrate

Turn an article URL, text file, or stdin into a chaptered audiobook (WAV, MP3 or M4B) using fully offline neural text-to-speech.

## Features

- **Any text source**: web URL (libcurl), `.html`, `.md`, `.txt`, or `-` for stdin.
- **Readability-style extraction** written from scratch: strips navigation, ads, sidebars, scripts and footers, scores blocks by text density and paragraph count, and keeps headings.
- **Speech-ready text**: abbreviations, numbers, years, decades, percentages, currency, times, ranges, URLs, footnote markers, smart quotes and dashes are all normalized by table-driven rules.
- **Chapters** from headings (or by length when there are none), written into M4B/MP3 chapter markers.
- **Offline neural voices** through [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) (Piper/VITS models; Kokoro behind a build option).
- **Resumable**: every synthesized chunk is cached on disk by a hash of (text, model, voice, speed); an interrupted run continues where it stopped.
- **Parallel** chunk synthesis with order-preserving assembly, a progress bar with ETA, and a real-time-factor report.
- **Model-free demo/testing path**: a deterministic `fake` backend runs the whole pipeline without a model or network.

> **Demo:** _not recorded yet_. See [`docs/README.md`](docs/README.md) for how to record a terminal GIF and an audio sample, then link them here.

## Prerequisites

| | Linux (Debian/Ubuntu) | macOS (Homebrew) | Windows |
|---|---|---|---|
| Compiler (C++17) | `sudo apt install build-essential` | `xcode-select --install` | not supported yet (see below) |
| CMake ≥ 3.20 | `sudo apt install cmake` | `brew install cmake` | |
| libcurl (dev files) | `sudo apt install libcurl4-openssl-dev` | ships with macOS / `brew install curl` | |
| ffmpeg (optional, MP3/M4B) | `sudo apt install ffmpeg` | `brew install ffmpeg` | |
| CLI11, doctest (optional) | `sudo apt install libcli11-dev doctest-dev` | `brew install cli11 doctest` | |

CLI11 (argument parsing) and doctest (tests) are used from the system when installed and otherwise downloaded by CMake `FetchContent` at **configure** time, which needs network access once. Nothing else is downloaded during the build. HTML parsing and everything else is implemented in this repository.

**Windows status:** the code is written to be portable (standard C++17, `std::filesystem`), but it has not been built or tested on Windows, and launching ffmpeg is implemented for POSIX only. On Windows you would currently get WAV output at best. WSL works as a Linux environment.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Sanitizer build (AddressSanitizer + UndefinedBehaviorSanitizer, GCC or Clang):

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DNARRATE_SANITIZE=ON
cmake --build build-asan -j
ctest --test-dir build-asan --output-on-failure
```

CMake options: `NARRATE_BUILD_TESTS` (ON), `NARRATE_SANITIZE` (OFF), `NARRATE_WERROR` (OFF), `NARRATE_SHERPA_DIR` (empty), `NARRATE_SHERPA_KOKORO` (OFF). The code compiles with `-Wall -Wextra -Wpedantic`.

### Enabling the real voice (sherpa-onnx)

Without `NARRATE_SHERPA_DIR` the build contains the `fake` backend only, and `--backend sherpa` explains how to enable the real one. To enable it, download a **prebuilt shared-library release** of sherpa-onnx for your platform from <https://github.com/k2-fsa/sherpa-onnx/releases> (an archive such as `sherpa-onnx-v<version>-linux-x64-shared.tar.bz2`), unpack it, and point CMake at the folder that contains `include/` and `lib/`:

```bash
cmake -S . -B build -DNARRATE_SHERPA_DIR=/path/to/sherpa-onnx-v<version>-linux-x64-shared
cmake --build build -j
```

Narrate uses sherpa-onnx's stable C API (`sherpa-onnx/c-api/c-api.h`) and sets an rpath to the release's `lib/` folder. A prebuilt release is the recommended route; building sherpa-onnx from source also works if you install it into a prefix with the same `include/` + `lib/` layout.

## Model setup

```bash
scripts/download_model.sh                 # default: Piper en_US-amy-low, ~60 MB, into models/
scripts/download_model.sh <archive-url>   # any sherpa-onnx TTS archive (.tar.bz2)
```

Find other voices on the [sherpa-onnx `tts-models` release page](https://github.com/k2-fsa/sherpa-onnx/releases/tag/tts-models) (archives named `vits-piper-<lang>-<voice>-<quality>.tar.bz2`). The default URL follows that naming scheme; if it ever 404s, pass a link from the release page. `models/` is git-ignored. The script prints license notes for the voice (read them).

Narrate expects the model folder to contain a `*.onnx` file, `tokens.txt` and `espeak-ng-data/`. `--model-dir models` also works when `models/` holds exactly one unpacked model. Set `NARRATE_MODEL_DIR` to avoid repeating the flag.

Kokoro: `-DNARRATE_SHERPA_KOKORO=ON` plus `--model-type kokoro` selects sherpa-onnx's Kokoro model config (needs `voices.bin` in the folder and a sherpa-onnx release that supports Kokoro). This path is provided but has not been exercised by the author.

## Quickstart

Without any model (fake tones, proves the pipeline works):

```bash
build/narrate examples/sample_article.html --dry-run                    # extracted text, chapters, chunk plan
build/narrate examples/sample_article.html -o demo.wav --backend fake   # tone "speech", real timing
./examples/run_demo.sh                                                  # same, plus an M4B if ffmpeg exists
```

With a real voice:

```bash
scripts/download_model.sh
build/narrate https://example.com/some-article -o article.m4b --title "Some Article" --author "Me"
build/narrate notes.md -o notes.mp3 --speed 1.1 --threads 4
cat essay.txt | build/narrate - -o essay.wav
build/narrate --list-voices
```

If a long run is interrupted (Ctrl-C), run the same command again with `--resume`.

### Options

| Option | Default | Meaning |
|---|---|---|
| `<url \| file \| ->` | | Article source |
| `-o, --output` | `narration.wav` | `.wav`, `.mp3` or `.m4b` |
| `--backend sherpa\|fake` | `sherpa` | TTS engine |
| `--model-dir` | `$NARRATE_MODEL_DIR` or `models` | Voice model folder |
| `--model-type vits\|kokoro` | `vits` | Model family (sherpa) |
| `--voice`, `--speaker` | `0` | Speaker id |
| `--speed` | `1.0` | 0.5 – 2.0 |
| `--max-chunk-chars` | `400` | Max bytes of text per synthesis call |
| `--threads` | `2` | Chunk workers (fake) / ONNX threads (sherpa) |
| `--pause-sentence-ms` / `--pause-paragraph-ms` / `--pause-chapter-ms` | `200` / `600` / `1500` | Silences |
| `--title`, `--author` | article title / none | Metadata |
| `--format auto\|html\|markdown\|text` | `auto` | Input format |
| `--no-cache`, `--cache-dir`, `--resume` | cache on | Chunk cache control |
| `--dry-run` | | Print extraction, chapters and chunks; no audio |
| `--list-voices`, `--verbose`, `--version` | | |

Defaults and assumptions worth knowing:

- If `-o` is omitted the output is `narration.wav`.
- MP3/M4B need `ffmpeg`. If it is missing (or `NARRATE_FFMPEG` doesn't point to one) Narrate saves a WAV next to the requested path and says so; nothing is lost.
- The cache is on by default, so re-running the same command skips finished chunks automatically. `--resume` additionally reports how many chunks are reusable and refuses to combine with `--no-cache`.
- `--pause-sentence-ms` applies between chunks of the same paragraph. Sentences packed into one chunk are separated by whatever pause the voice model itself produces.
- Plain text without blank lines is treated as one paragraph per line; with blank lines, wrapped lines are re-joined. Lines like "Chapter 3" or "Epilogue" become chapter headings.
- Four-digit numbers from 1100 to 2099 are read as years ("1984" → "nineteen eighty-four"); this is a heuristic and will misread an occasional plain quantity such as "1500 items".

## How it works

```mermaid
flowchart LR
    A[URL / file / stdin] --> B[fetch]
    B --> C[extract<br/>readability scoring]
    C --> D[chapters<br/>split at headings]
    D --> E[normalize<br/>numbers, abbreviations]
    E --> F[segment<br/>sentences, chunks]
    F --> G{cache hit?}
    G -- yes --> I[assemble]
    G -- no --> H[tts backend<br/>sherpa-onnx / fake]
    H --> J[(chunk cache)]
    H --> I
    I --> K[audio<br/>pauses, peak limit, WAV]
    K --> L[encode<br/>ffmpeg: MP3 / M4B + chapters]
```

1. **fetch** downloads with libcurl (timeouts, redirects, size limit, descriptive User-Agent, content-type check) or reads a file/stdin.
2. **extract** parses HTML with a small tolerant parser, drops boilerplate by tag and class/id tokens, scores paragraph-bearing containers (commas, length, link density), climbs to the best container, and emits headings and paragraphs. Markdown and plain text have their own readers.
3. **chapters** splits at the shallowest heading level (a leading `<h1>` is the book title) or, with no headings, into parts of similar length.
4. **normalize** and **segment** make the text speakable and cut it into sentences, then pack sentences into chunks that never exceed `--max-chunk-chars` and never split a sentence unless that sentence alone is too long (then at clauses, words, finally UTF-8 characters). Chunks never cross paragraph boundaries.
5. **synth** runs chunks through the backend on a small thread pool with a bounded look-ahead window, consults the cache first, and hands finished audio to the assembler strictly in order.
6. **audio / encode** insert pauses, record chapter timestamps, attenuate (never amplify) if the peak exceeds 0.95, write the WAV, and optionally call ffmpeg with an ffmetadata file to produce chaptered MP3/M4B.

## Project structure

```text
.
├── CMakeLists.txt
├── app/                  command-line front end
│   ├── main.cpp
│   ├── cli.{hpp,cpp}     option parsing, orchestration, summary
│   └── progress.{hpp,cpp} progress bar / ETA
├── src/                  library (narrate_core)
│   ├── fetch.*           libcurl download, file and stdin reading
│   ├── html.*            tolerant HTML parser and entity decoder
│   ├── extract.*         readability heuristic; Markdown and plain-text readers
│   ├── normalize.*       text-to-speech normalization passes
│   ├── numbers.*         number, ordinal and year verbalization
│   ├── segment.*         sentence splitting and chunk packing
│   ├── chapters.*        chapter splitting
│   ├── plan.*            document -> chapters -> speakable chunks
│   ├── tts/              TtsBackend interface, fake, sherpa-onnx, factory
│   ├── synth.*           thread pool, cache lookups, ordered assembly
│   ├── audio.*           pauses, chapter marks, peak limiting
│   ├── wav.*             WAV writer
│   ├── encode.*          ffmetadata, ffmpeg arguments and invocation
│   ├── process.*         exec-style subprocess (no shell)
│   ├── cache.*, sha256.* chunk cache and its keys
│   └── pipeline.*        synthesize + write output
├── tests/                doctest unit and end-to-end tests
├── examples/             sample_article.html, run_demo.sh
├── scripts/download_model.sh
└── docs/                 demo media placeholder
```

## Adding a TTS backend

1. Derive from `TtsBackend` (`src/tts/backend.hpp`) and implement `name()`, `modelId()` (anything that changes the audio must change this string, because it feeds the cache key), `threadSafe()`, `voices()` and `synthesize(text, voice, speed)`, which returns mono float PCM plus its sample rate or an `Error`.
2. Return `threadSafe() == true` only if concurrent `synthesize` calls are safe and faster; the engine then runs `--threads` workers, otherwise it runs one.
3. Add the source file to `NARRATE_CORE_SOURCES` in `CMakeLists.txt` and a branch for your name in `createBackend` (`src/tts/factory.cpp`); add the name to the `--backend` list in `app/cli.cpp`.
4. Tests can use your backend exactly like `FakeBackend` does in `tests/test_pipeline.cpp`.

## Performance notes

- The report at the end prints the **real-time factor** (RTF) = synthesis wall time ÷ audio duration. RTF 0.1 means ten times faster than real time. It covers the whole synthesis phase, including cache reads.
- For sherpa-onnx, `--threads` becomes onnxruntime's intra-op thread count; the engine itself is called serially. Start with the number of physical cores and measure; more threads help little on small Piper models.
- Backends that report `threadSafe()` (the fake one) run `--threads` chunks in parallel. Memory is bounded by a look-ahead window of about three chunks per worker.
- Assembled audio is held in memory as 32-bit floats before writing: roughly 5 MB per minute at 22.05 kHz. A one-hour book needs about 300 MB.
- Smaller `--max-chunk-chars` improves progress granularity and cache reuse; larger values give slightly more natural flow across sentences.
- Cache entries are 16-bit PCM; a one-hour book is about 160 MB of cache. The default location is `~/.cache/narrate` (override with `--cache-dir` or `NARRATE_CACHE_DIR`).

## Licenses

- Narrate's own code: MIT (see `LICENSE`).
- **sherpa-onnx** is Apache-2.0 licensed. It bundles/links onnxruntime (MIT).
- **Voice models** have their own licenses, set by the model authors and the datasets they were trained on. Some are permissive, some require attribution, some restrict commercial use. **Check the license of each model you use** (for Piper voices see the model cards at <https://huggingface.co/rhasspy/piper-voices>) before sharing or selling audio.
- **Phonemization** in Piper-style models goes through data derived from **espeak-ng**, which is GPL-3.0-or-later. The `espeak-ng-data` folder ships inside the model archives. Narrate does not copy it into this repository, but if you redistribute a model directory or a binary that bundles it, the GPL's terms can apply. When in doubt, read the licenses shipped with the archive and ask a lawyer rather than relying on this README.
- Build-time dependencies fetched on demand: CLI11 (BSD-3-Clause), doctest (MIT). libcurl uses its own permissive license. ffmpeg is invoked as a separate program; its license depends on how your copy was built.

## Privacy

Synthesis is fully offline: text never leaves your machine, there are no API keys and no telemetry. The only network traffic is fetching the article URL you ask for (a plain GET with the User-Agent `Narrate/1.0`) and, at setup time, downloading CLI11/doctest during configure and the voice model through the download script. Local files and stdin never touch the network. The chunk cache stores synthesized audio (not text) under hashed file names; delete the cache directory to remove it.

## Design decisions and tradeoffs

- **Why C++?** One small native binary with fast startup, no Python environment, and direct access to the sherpa-onnx C API. The pipeline stages are pure functions over strings and vectors, which keeps them easy to test.
- **Why sherpa-onnx?** It runs Piper and other neural voices through onnxruntime on CPU with a stable C API and prebuilt releases for Linux, macOS and Windows, so there is no Python or GPU requirement. Narrate talks to it through a narrow `TtsBackend` interface, so swapping engines is a one-file change.
- **Why shell out to ffmpeg?** MP3 and AAC encoders and chapter muxing are large, patent- and license-sensitive libraries. Linking them would bloat the project and complicate licensing; ffmpeg already does this well. Arguments are passed as an exec-style array (no shell), and the WAV fallback keeps the tool useful without it.
- **Own HTML parser and readability scoring** instead of a parsing library: fewer dependencies, offline builds that need nothing beyond libcurl, and behavior that is easy to adjust. The trade-off is that it is a heuristic parser: unusual pages (heavy JavaScript rendering, paywalls) will not extract well. Use `--dry-run` to inspect the result, or save the rendered page to a file.
- **No global mutable state** beyond one atomic flag set by the Ctrl-C handler; errors are values (`Result<T>`), not exceptions.
- **Cache = resume.** Keying chunks by content hash means resuming needs no journal file and survives edits to unrelated parts of an article.
- **Chunks never cross paragraphs**, so paragraph and chapter pauses are exact; the price is that very short paragraphs become their own synthesis calls.
