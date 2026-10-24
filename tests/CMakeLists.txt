add_executable(narrate_tests
  test_main.cpp
  test_audio.cpp
  test_cache.cpp
  test_chapters.cpp
  test_encode.cpp
  test_extract.cpp
  test_html.cpp
  test_normalize.cpp
  test_pipeline.cpp
  test_progress.cpp
  test_segment.cpp
  test_wav.cpp
  ${CMAKE_SOURCE_DIR}/app/progress.cpp)

target_link_libraries(narrate_tests PRIVATE narrate_core doctest::doctest)
target_include_directories(narrate_tests PRIVATE "${CMAKE_SOURCE_DIR}/app")
target_compile_definitions(narrate_tests PRIVATE
  NARRATE_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples")

add_test(NAME unit_tests COMMAND narrate_tests)
