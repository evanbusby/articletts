cmake_minimum_required(VERSION 3.20)
project(narrate
  VERSION 1.0.0
  DESCRIPTION "Turn articles into chaptered audiobooks with offline neural text-to-speech"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(NARRATE_BUILD_TESTS "Build the unit tests" ON)
option(NARRATE_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(NARRATE_WERROR "Treat compiler warnings as errors" OFF)
option(NARRATE_SHERPA_KOKORO "Enable Kokoro models (needs a sherpa-onnx release with Kokoro support)" OFF)
set(NARRATE_SHERPA_DIR "" CACHE PATH
  "Root of a sherpa-onnx release (contains include/ and lib/). Empty builds without the real TTS backend.")

include(FetchContent)

# ---- Dependencies -----------------------------------------------------------------------------
# System packages are preferred; anything missing is fetched at configure time.
find_package(Threads REQUIRED)
find_package(CURL REQUIRED)

if(NOT TARGET CLI11::CLI11)
  find_package(CLI11 CONFIG QUIET)
endif()
if(NOT TARGET CLI11::CLI11)
  message(STATUS "CLI11 not found on the system; fetching it")
  FetchContent_Declare(cli11
    GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
    GIT_TAG v2.4.2)
  FetchContent_MakeAvailable(cli11)
endif()

if(NARRATE_BUILD_TESTS)
  find_package(doctest CONFIG QUIET)
  if(NOT TARGET doctest::doctest)
    message(STATUS "doctest not found on the system; fetching it")
    FetchContent_Declare(doctest
      GIT_REPOSITORY https://github.com/doctest/doctest.git
      GIT_TAG v2.4.11)
    FetchContent_MakeAvailable(doctest)
  endif()
endif()

# ---- Compiler flags (set after third-party code so they only apply to ours) ------------------
if(MSVC)
  add_compile_options(/W4 /permissive-)
  if(NARRATE_WERROR)
    add_compile_options(/WX)
  endif()
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  if(NARRATE_WERROR)
    add_compile_options(-Werror)
  endif()
endif()

if(NARRATE_SANITIZE)
  if(MSVC)
    message(FATAL_ERROR "NARRATE_SANITIZE is only supported with GCC and Clang")
  endif()
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
  message(STATUS "AddressSanitizer + UBSan enabled")
endif()

# ---- Core library ----------------------------------------------------------------------------
set(NARRATE_CORE_SOURCES
  src/audio.cpp
  src/cache.cpp
  src/chapters.cpp
  src/encode.cpp
  src/extract.cpp
  src/fetch.cpp
  src/html.cpp
  src/normalize.cpp
  src/numbers.cpp
  src/pipeline.cpp
  src/plan.cpp
  src/process.cpp
  src/segment.cpp
  src/sha256.cpp
  src/synth.cpp
  src/textutil.cpp
  src/wav.cpp
  src/tts/factory.cpp
  src/tts/fake_backend.cpp)

add_library(narrate_core STATIC ${NARRATE_CORE_SOURCES})
target_include_directories(narrate_core PUBLIC src)
target_link_libraries(narrate_core PUBLIC Threads::Threads CURL::libcurl)

if(NARRATE_SHERPA_DIR)
  find_path(NARRATE_SHERPA_INCLUDE sherpa-onnx/c-api/c-api.h
    HINTS "${NARRATE_SHERPA_DIR}/include" NO_DEFAULT_PATH REQUIRED)
  find_library(NARRATE_SHERPA_C_API sherpa-onnx-c-api
    HINTS "${NARRATE_SHERPA_DIR}/lib" NO_DEFAULT_PATH REQUIRED)
  find_library(NARRATE_ONNXRUNTIME onnxruntime
    HINTS "${NARRATE_SHERPA_DIR}/lib" NO_DEFAULT_PATH REQUIRED)
  target_sources(narrate_core PRIVATE src/tts/sherpa_backend.cpp)
  target_include_directories(narrate_core PUBLIC "${NARRATE_SHERPA_INCLUDE}")
  target_link_libraries(narrate_core PUBLIC "${NARRATE_SHERPA_C_API}" "${NARRATE_ONNXRUNTIME}")
  target_compile_definitions(narrate_core PUBLIC NARRATE_HAVE_SHERPA=1)
  if(NARRATE_SHERPA_KOKORO)
    target_compile_definitions(narrate_core PUBLIC NARRATE_SHERPA_KOKORO=1)
  endif()
  set(CMAKE_BUILD_RPATH "${NARRATE_SHERPA_DIR}/lib")
  set(CMAKE_INSTALL_RPATH "${NARRATE_SHERPA_DIR}/lib")
  message(STATUS "sherpa-onnx backend enabled (${NARRATE_SHERPA_DIR})")
else()
  message(STATUS "sherpa-onnx backend disabled (set -DNARRATE_SHERPA_DIR=... to enable)")
endif()

# ---- Command-line tool -----------------------------------------------------------------------
add_executable(narrate app/main.cpp app/cli.cpp app/progress.cpp)
target_include_directories(narrate PRIVATE app)
target_link_libraries(narrate PRIVATE narrate_core CLI11::CLI11)

install(TARGETS narrate RUNTIME DESTINATION bin)

# ---- Tests -----------------------------------------------------------------------------------
if(NARRATE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)

  add_test(NAME demo_fake_backend
    COMMAND narrate "${CMAKE_SOURCE_DIR}/examples/sample_article.html"
            -o "${CMAKE_BINARY_DIR}/demo.wav" --backend fake --no-cache)
  add_test(NAME dry_run
    COMMAND narrate "${CMAKE_SOURCE_DIR}/examples/sample_article.html" --dry-run)
endif()
