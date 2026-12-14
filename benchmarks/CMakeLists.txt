add_executable(open_meteo_benchmarks
    alloc_counter.cpp
    benchmarks.cpp
)
target_link_libraries(open_meteo_benchmarks PRIVATE
    open_meteo_models
    benchmark::benchmark
    benchmark::benchmark_main
)
target_compile_features(open_meteo_benchmarks PRIVATE cxx_std_23)
open_meteo_apply_warnings(open_meteo_benchmarks)
