function(open_meteo_add_gtest target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE gtest_main ${ARGN})
    open_meteo_apply_warnings(${target})
    add_test(NAME ${target} COMMAND ${target})
endfunction()

open_meteo_add_gtest(open_meteo_params_test params_test.cpp open_meteo_models)
open_meteo_add_gtest(open_meteo_glaze_test glaze_test.cpp open_meteo_models)
open_meteo_add_gtest(open_meteo_regression_test regression_test.cpp open_meteo)
open_meteo_add_gtest(open_meteo_property_test property_test.cpp open_meteo_models open_meteo_core)

open_meteo_add_gtest(open_meteo_corpus_replay_test corpus_replay_test.cpp open_meteo_models open_meteo_core)
target_compile_definitions(open_meteo_corpus_replay_test PRIVATE
    OPEN_METEO_FUZZ_CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus"
)

open_meteo_add_gtest(open_meteo_http_test http_test.cpp open_meteo)
set_tests_properties(open_meteo_http_test PROPERTIES TIMEOUT 30)
if(WIN32)
    target_link_libraries(open_meteo_http_test PRIVATE ws2_32)
    target_compile_definitions(open_meteo_http_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Glaze parse-throughput regression guard.
add_executable(open_meteo_parse_benchmark parse_benchmark.cpp)
target_link_libraries(open_meteo_parse_benchmark PRIVATE open_meteo_models)
open_meteo_apply_warnings(open_meteo_parse_benchmark)
if(WIN32)
    target_compile_definitions(open_meteo_parse_benchmark PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(OPEN_METEO_ENABLE_SANITIZERS OR OPEN_METEO_ENABLE_THREAD_SANITIZER OR OPEN_METEO_ENABLE_COVERAGE OR OPEN_METEO_BUILD_FUZZERS)
    add_test(NAME open_meteo_parse_benchmark COMMAND open_meteo_parse_benchmark --no-timing)
else()
    add_test(NAME open_meteo_parse_benchmark
        COMMAND open_meteo_parse_benchmark $<$<NOT:$<CONFIG:Release>>:--no-timing>)
endif()
# Keep other tests off the runner while measuring the release throughput limit.
set_tests_properties(open_meteo_parse_benchmark PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
