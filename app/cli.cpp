#include "cli.hpp"

#include <CLI/CLI.hpp>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "extract.hpp"
#include "fetch.hpp"
#include "pipeline.hpp"
#include "plan.hpp"
#include "progress.hpp"
#include "textutil.hpp"
#include "tts/factory.hpp"

#ifdef _WIN32
#include <io.h>
#define NARRATE_ISATTY _isatty
#define NARRATE_FILENO _fileno
#else
#include <unistd.h>
#define NARRATE_ISATTY isatty
#define NARRATE_FILENO fileno
#endif

namespace narrate {
namespace {

namespace fs = std::filesystem;

constexpr const char* kVersion = "narrate 1.0.0";
constexpr std::size_t kMinArticleChars = 40;
constexpr double kSpeechCharsPerSecond = 15.0;  // rough figure used only for dry-run estimates

// The one piece of process-wide state: set by the SIGINT handler, polled by the pipeline.
std::atomic<bool> gInterrupted{false};

extern "C" void onInterrupt(int) {
  gInterrupted.store(true);
}

struct Args {
  std::string input;
  std::string output;
  std::string backend = "sherpa";
  std::string modelDir;
  std::string modelType = "vits";
  int voice = 0;
  double speed = 1.0;
  int maxChunkChars = 400;
  int threads = 2;
  int pauseSentenceMs = 200;
  int pauseParagraphMs = 600;
  int pauseChapterMs = 1500;
  std::string title;
  std::string author;
  std::string format = "auto";
  std::string cacheDir;
  bool noCache = false;
  bool resume = false;
  bool dryRun = false;
  bool listVoices = false;
  bool verbose = false;
};

int fail(const std::string& message) {
  std::cerr << "narrate: error: " << message << "\n";
  return 1;
}

std::string defaultModelDir() {
  if (const char* env = std::getenv("NARRATE_MODEL_DIR")) {
    if (*env != '\0') return env;
  }
  return "models";
}

const char* pauseName(Pause pause) {
  switch (pause) {
    case Pause::Sentence:
      return "sentence";
    case Pause::Paragraph:
      return "paragraph";
    case Pause::Chapter:
      return "chapter";
  }
  return "";
}

void printDryRun(const Document& doc, const Plan& plan) {
  std::cout << "Title: " << (doc.title.empty() ? "(none)" : doc.title) << "\n\n";

  std::cout << "== Extracted text (" << doc.charCount() << " characters, " << doc.blocks.size()
            << " blocks) ==\n";
  for (const Block& block : doc.blocks) {
    if (block.kind == BlockKind::Heading) {
      std::cout << "\n"
                << std::string(static_cast<std::size_t>(block.level), '#') << " " << block.text
                << "\n";
    } else {
      std::cout << block.text << "\n\n";
    }
  }

  std::cout << "\n== Chapters (" << plan.chapters.size() << ") ==\n";
  for (std::size_t i = 0; i < plan.chapters.size(); ++i) {
    std::size_t chars = 0;
    for (const PlannedChunk& chunk : plan.chapters[i].chunks) chars += chunk.text.size();
    std::cout << "  " << (i + 1) << ". " << plan.chapters[i].title << "  ("
              << plan.chapters[i].chunks.size() << " chunks, " << chars << " characters)\n";
  }

  std::cout << "\n== Chunk plan (" << plan.chunkCount() << " chunks) ==\n";
  std::size_t number = 0;
  for (std::size_t i = 0; i < plan.chapters.size(); ++i) {
    std::cout << "\n-- Chapter " << (i + 1) << ": " << plan.chapters[i].title << " --\n";
    for (const PlannedChunk& chunk : plan.chapters[i].chunks) {
      char label[32];
      std::snprintf(label, sizeof label, "[%03zu]", ++number);
      std::cout << label << " (" << chunk.text.size()
                << " chars, pause: " << pauseName(chunk.pauseAfter) << ") " << chunk.text << "\n";
    }
  }
  std::cout << "\nEstimated narration length: about "
            << text::formatDuration(static_cast<double>(plan.charCount()) / kSpeechCharsPerSecond)
            << " (rough guess; depends on the voice and speed).\n";
}

void printSummary(const PipelineReport& report, const Args& args) {
  std::cout << "Wrote " << report.outputPath.string() << "\n";
  std::cout << "  Audio length : " << text::formatDuration(report.audioSeconds) << " ("
            << report.chapters.size() << " chapter" << (report.chapters.size() == 1 ? "" : "s")
            << ")\n";

  const SynthResult& s = report.synthesis;
  if (s.chunksSynthesized == 0) {
    std::cout << "  Synthesis    : nothing to do; all " << s.chunksFromCache
              << " chunks came from the cache\n";
    return;
  }
  const double rtf = report.audioSeconds > 0 ? s.wallSeconds / report.audioSeconds : 0.0;
  char line[160];
  if (rtf > 0) {
    std::snprintf(line, sizeof line,
                  "  Synthesis    : %s for %s of audio, real-time factor %.2f (%.1fx faster than "
                  "real time)\n",
                  text::formatDuration(s.wallSeconds).c_str(),
                  text::formatDuration(report.audioSeconds).c_str(), rtf, 1.0 / rtf);
  } else {
    std::snprintf(line, sizeof line, "  Synthesis    : %s\n",
                  text::formatDuration(s.wallSeconds).c_str());
  }
  std::cout << line;
  if (s.chunksFromCache > 0) {
    std::cout << "  Cache        : " << s.chunksFromCache << " of "
              << (s.chunksFromCache + s.chunksSynthesized)
              << " chunks reused (the real-time factor covers the whole run, including cache "
                 "reads)\n";
  }
  if (args.verbose) std::cout << "  Threads      : " << args.threads << "\n";
}

}  // namespace

int runCli(int argc, char** argv) {
  Args args;
  args.modelDir = defaultModelDir();

  CLI::App app{
      "Narrate: turn an article URL, text file or stdin into a chaptered audiobook using offline "
      "neural text-to-speech."};
  app.set_version_flag("--version", kVersion);
  app.footer(
      "Examples:\n"
      "  narrate https://example.com/post -o post.m4b\n"
      "  narrate notes.md -o notes.mp3 --voice 3 --speed 1.1\n"
      "  narrate examples/sample_article.html -o demo.wav --backend fake\n"
      "  cat article.txt | narrate - -o article.wav --dry-run");

  app.add_option("input", args.input,
                 "Article URL, path to an .html/.md/.txt file, or '-' for stdin");
  app.add_option("-o,--output", args.output, "Output file (.wav, .mp3 or .m4b) [narration.wav]");
  app.add_option("--backend", args.backend, "TTS backend")
      ->check(CLI::IsMember({"sherpa", "fake"}))
      ->capture_default_str();
  app.add_option("--model-dir", args.modelDir,
                 "Directory with the sherpa-onnx voice model [$NARRATE_MODEL_DIR or models/]");
  app.add_option("--model-type", args.modelType, "Model family for --backend sherpa")
      ->check(CLI::IsMember({"vits", "kokoro"}))
      ->capture_default_str();
  app.add_option("--voice,--speaker", args.voice, "Speaker id (see --list-voices)")
      ->check(CLI::NonNegativeNumber)
      ->capture_default_str();
  app.add_option("--speed", args.speed, "Speaking speed, 1.0 = normal")
      ->check(CLI::Range(0.5, 2.0))
      ->capture_default_str();
  app.add_option("--max-chunk-chars", args.maxChunkChars,
                 "Largest piece of text sent to the TTS at once")
      ->check(CLI::Range(50, 5000))
      ->capture_default_str();
  app.add_option("--threads", args.threads, "Worker threads (parallel chunks, or ONNX threads)")
      ->check(CLI::Range(1, 64))
      ->capture_default_str();
  app.add_option("--pause-sentence-ms", args.pauseSentenceMs,
                 "Silence between chunks of a paragraph")
      ->check(CLI::Range(0, 10000))
      ->capture_default_str();
  app.add_option("--pause-paragraph-ms", args.pauseParagraphMs, "Silence between paragraphs")
      ->check(CLI::Range(0, 10000))
      ->capture_default_str();
  app.add_option("--pause-chapter-ms", args.pauseChapterMs, "Silence between chapters")
      ->check(CLI::Range(0, 20000))
      ->capture_default_str();
  app.add_option("--title", args.title, "Book title (default: the article's title)");
  app.add_option("--author", args.author, "Author metadata for MP3/M4B");
  app.add_option("--format", args.format, "Input format")
      ->check(CLI::IsMember({"auto", "html", "markdown", "text"}))
      ->capture_default_str();
  app.add_option("--cache-dir", args.cacheDir, "Chunk cache directory [~/.cache/narrate]");
  app.add_flag("--no-cache", args.noCache, "Do not read or write the chunk cache");
  app.add_flag("--resume", args.resume,
               "Continue an interrupted run, reusing chunks already in the cache");
  app.add_flag("--dry-run", args.dryRun, "Print extracted text, chapters and chunks; no audio");
  app.add_flag("--list-voices", args.listVoices, "List the backend's voices and exit");
  app.add_flag("--verbose", args.verbose, "Print extra diagnostic information");

  CLI11_PARSE(app, argc, argv);

  if (args.noCache && args.resume) return fail("--resume needs the cache; remove --no-cache.");

  BackendOptions backendOptions;
  backendOptions.name = args.backend;
  backendOptions.modelDir = args.modelDir;
  backendOptions.modelType = args.modelType;
  backendOptions.threads = args.threads;

  if (args.listVoices) {
    auto backend = createBackend(backendOptions);
    if (!backend.ok()) return fail(backend.error().message);
    for (const VoiceInfo& voice : backend.value()->voices()) {
      std::cout << voice.id << "\t" << voice.name << "\n";
    }
    return 0;
  }

  if (args.input.empty()) {
    std::cerr << "narrate: error: no input given. Pass a URL, a file, or '-' for stdin.\n"
              << "Try: narrate --help\n";
    return 2;
  }

  // --- Read ---------------------------------------------------------------------------------
  Result<std::string> content = Error{"unreachable"};
  std::string nameHint;
  if (args.input == "-") {
    content = readStdin();
  } else if (looksLikeUrl(args.input)) {
    std::cerr << "Fetching " << args.input << " ...\n";
    nameHint = args.input;
    content = fetchUrl(args.input);
  } else {
    nameHint = args.input;
    content = readTextFile(args.input);
  }
  if (!content.ok()) return fail(content.error().message);

  // --- Extract and plan ---------------------------------------------------------------------
  const InputFormat format = parseFormatName(args.format).value_or(InputFormat::Auto);
  Document doc = extractDocument(content.value(), format, nameHint);
  if (!args.title.empty()) doc.title = args.title;
  if (doc.charCount() < kMinArticleChars) {
    return fail("No usable article text found (extracted " + std::to_string(doc.charCount()) +
                " characters). If this is a web page that builds its content with JavaScript, "
                "save the rendered page as HTML or paste the text into a file. "
                "Try --dry-run to see what was extracted.");
  }

  PlanOptions planOptions;
  planOptions.maxChunkChars = static_cast<std::size_t>(args.maxChunkChars);
  const Plan plan = buildPlan(doc, planOptions);
  if (plan.chunkCount() == 0) return fail("The text contains nothing that can be spoken.");

  if (args.verbose) {
    std::cerr << "Extracted " << doc.charCount() << " characters in " << doc.blocks.size()
              << " blocks; " << plan.chapters.size() << " chapter(s), " << plan.chunkCount()
              << " chunk(s).\n";
  }

  if (args.dryRun) {
    printDryRun(doc, plan);
    return 0;
  }

  // --- Synthesize ---------------------------------------------------------------------------
  auto backend = createBackend(backendOptions);
  if (!backend.ok()) return fail(backend.error().message);
  if (args.verbose) {
    std::cerr << "Backend: " << backend.value()->name() << " (" << backend.value()->modelId()
              << "), threads: " << args.threads << "\n";
  }

  PipelineConfig config;
  config.output = args.output.empty() ? fs::path("narration.wav") : fs::path(args.output);
  config.metadata.title = !doc.title.empty() ? doc.title : plan.chapters.front().title;
  config.metadata.author = args.author;
  config.synth.voice = args.voice;
  config.synth.speed = static_cast<float>(args.speed);
  config.synth.threads = args.threads;
  config.synth.pauses.sentenceMs = args.pauseSentenceMs;
  config.synth.pauses.paragraphMs = args.pauseParagraphMs;
  config.synth.pauses.chapterMs = args.pauseChapterMs;
  if (!args.noCache) {
    config.cacheDir = args.cacheDir.empty() ? defaultCacheDir() : fs::path(args.cacheDir);
  }

  if (args.resume && config.cacheDir) {
    const ChunkCache probe(*config.cacheDir);
    std::size_t reusable = 0;
    for (const PlannedChapter& chapter : plan.chapters) {
      for (const PlannedChunk& chunk : chapter.chunks) {
        const std::string key =
            makeCacheKey(chunk.text, backend.value()->modelId(), args.voice, config.synth.speed);
        if (probe.load(key)) ++reusable;
      }
    }
    std::cerr << "Resuming: " << reusable << " of " << plan.chunkCount()
              << " chunks are already synthesized.\n";
  }

  std::signal(SIGINT, onInterrupt);
  ProgressDisplay display(stderr, NARRATE_ISATTY(NARRATE_FILENO(stderr)) != 0);
  const auto started = std::chrono::steady_clock::now();

  const Result<PipelineReport> report = runPipeline(
      plan, *backend.value(), config,
      [&display](const ProgressInfo& info) { display.update(info); }, &gInterrupted);
  display.finish();

  if (!report.ok()) {
    if (gInterrupted.load()) {
      std::cerr
          << "Interrupted after "
          << text::formatDuration(
                 std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count())
          << ". Finished chunks are saved in the cache; run the same command with --resume "
             "to continue.\n";
      return 130;
    }
    return fail(report.error().message);
  }

  for (const std::string& warning : report.value().warnings) {
    std::cerr << "narrate: warning: " << warning << "\n";
  }
  printSummary(report.value(), args);
  return 0;
}

}  // namespace narrate
