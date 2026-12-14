cmake_minimum_required(VERSION 3.31)
project(open-meteo-cpp VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CheckCXXSourceCompiles)
include(CMakePushCheckState)

# Options
option(OPEN_METEO_BUILD_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
option(OPEN_METEO_BUILD_EXAMPLES "Build examples" ${PROJECT_IS_TOP_LEVEL})
option(OPEN_METEO_BUILD_CLI "Build open-meteo-fetch CLI" OFF)
option(OPEN_METEO_BUILD_BENCHMARKS "Build Google Benchmark suite" OFF)
option(OPEN_METEO_BUILD_FUZZERS "Build LLVM libFuzzer targets" OFF)
option(OPEN_METEO_ENABLE_LTO "Enable Link Time Optimization" ${PROJECT_IS_TOP_LEVEL})
option(OPEN_METEO_NATIVE_ARCH "Use -march=native for CPU-specific tuning" OFF)
option(OPEN_METEO_WARNINGS_AS_ERRORS "Treat compiler warnings as errors on SDK targets" OFF)
option(OPEN_METEO_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(OPEN_METEO_ENABLE_THREAD_SANITIZER "Enable ThreadSanitizer" OFF)
option(OPEN_METEO_ENABLE_COVERAGE "Enable code coverage instrumentation (gcov)" OFF)

set(_open_meteo_default_install ${PROJECT_IS_TOP_LEVEL})
if(OPEN_METEO_BUILD_FUZZERS)
    set(_open_meteo_default_install OFF)
endif()
option(OPEN_METEO_ENABLE_INSTALL "Install SDK libraries, headers, and CMake config" ${_open_meteo_default_install})

# Validate mutually exclusive instrumentation options
if(OPEN_METEO_ENABLE_SANITIZERS AND OPEN_METEO_ENABLE_THREAD_SANITIZER)
    message(FATAL_ERROR "OPEN_METEO_ENABLE_SANITIZERS and OPEN_METEO_ENABLE_THREAD_SANITIZER cannot be enabled together")
endif()

if(OPEN_METEO_ENABLE_THREAD_SANITIZER AND MSVC)
    message(FATAL_ERROR "OPEN_METEO_ENABLE_THREAD_SANITIZER is not supported with MSVC")
endif()

if(OPEN_METEO_ENABLE_COVERAGE AND MSVC)
    message(FATAL_ERROR "OPEN_METEO_ENABLE_COVERAGE is not supported with MSVC")
endif()

if(OPEN_METEO_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR MSVC)
        message(FATAL_ERROR "OPEN_METEO_BUILD_FUZZERS requires LLVM Clang (not AppleClang, GCC, or MSVC)")
    endif()
    if(OPEN_METEO_ENABLE_THREAD_SANITIZER)
        message(FATAL_ERROR "OPEN_METEO_BUILD_FUZZERS cannot be combined with OPEN_METEO_ENABLE_THREAD_SANITIZER")
    endif()
    if(OPEN_METEO_BUILD_BENCHMARKS)
        message(FATAL_ERROR "OPEN_METEO_BUILD_FUZZERS cannot be combined with OPEN_METEO_BUILD_BENCHMARKS")
    endif()
    if(OPEN_METEO_ENABLE_INSTALL)
        message(FATAL_ERROR "OPEN_METEO_BUILD_FUZZERS cannot be combined with OPEN_METEO_ENABLE_INSTALL=ON")
    endif()

    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all")
    set(CMAKE_REQUIRED_LINK_OPTIONS -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all)
    check_cxx_source_compiles("
        #include <cstddef>
        #include <cstdint>
        extern \"C\" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t) { return 0; }
    " OPEN_METEO_HAS_LIBFUZZER)
    cmake_pop_check_state()
    if(NOT OPEN_METEO_HAS_LIBFUZZER)
        message(FATAL_ERROR "Compiler does not support -fsanitize=fuzzer,address,undefined runtime linkage")
    endif()
endif()

# Per-target strict warning helper so third-party FetchContent dependencies
# are not broken by -Werror while every maintained SDK target is checked.
function(open_meteo_apply_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
        if(OPEN_METEO_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(OPEN_METEO_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Enable LTO if requested and supported (skipped under fuzzer instrumentation)
if(OPEN_METEO_ENABLE_LTO AND NOT OPEN_METEO_BUILD_FUZZERS)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT LTO_SUPPORTED OUTPUT LTO_ERROR)
    if(LTO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
        message(STATUS "LTO enabled for Release builds")
    else()
        message(WARNING "LTO not supported: ${LTO_ERROR}")
    endif()
endif()

# Portable defaults; native tuning is explicit.
if(OPEN_METEO_NATIVE_ARCH AND NOT MSVC)
    add_compile_options($<$<CONFIG:Release>:-march=native>)
endif()

# Sanitizer / fuzzer instrumentation
if(OPEN_METEO_BUILD_FUZZERS)
    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
    message(STATUS "Fuzzers enabled (libFuzzer + ASan + UBSan)")
elseif(OPEN_METEO_ENABLE_SANITIZERS)
    if(MSVC)
        add_compile_options(/fsanitize=address)
        message(STATUS "Sanitizers enabled (MSVC ASan)")
    else()
        add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
        message(STATUS "Sanitizers enabled (ASan + UBSan, -fno-sanitize-recover=all)")
    endif()
elseif(OPEN_METEO_ENABLE_THREAD_SANITIZER)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
    message(STATUS "ThreadSanitizer enabled (TSan)")
endif()

# Code coverage support
if(OPEN_METEO_ENABLE_COVERAGE)
    add_compile_options(--coverage -fprofile-arcs -ftest-coverage)
    add_link_options(--coverage)
    message(STATUS "Code coverage enabled")
endif()

# Find dependencies
find_package(CURL 7.85 REQUIRED)

include(FetchContent)

# Glaze — JSON library (compile-time reflection + fast generic tree for dynamic
# Open-Meteo timeseries keys). License: MIT.
FetchContent_Declare(
    glaze
    URL https://github.com/stephenberry/glaze/archive/refs/tags/v9.1.0.tar.gz
    URL_HASH SHA256=55f8a675397c505f9bee6c160e1c26b0085868f185d04d7a7727531fdbff4bd4
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL
)
set(GLAZE_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glaze)

# Add subdirectories
add_subdirectory(src)

if(OPEN_METEO_BUILD_TESTS)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
        URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        EXCLUDE_FROM_ALL
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    enable_testing()
    add_subdirectory(tests)
endif()

if(OPEN_METEO_BUILD_FUZZERS)
    add_subdirectory(tests/fuzz)
endif()

if(OPEN_METEO_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(OPEN_METEO_BUILD_CLI)
    add_executable(open-meteo-fetch examples/open_meteo_fetch.cpp)
    target_link_libraries(open-meteo-fetch PRIVATE open_meteo::open_meteo)
    target_compile_features(open-meteo-fetch PRIVATE cxx_std_23)
    open_meteo_apply_warnings(open-meteo-fetch)
endif()

if(OPEN_METEO_BUILD_BENCHMARKS)
    FetchContent_Declare(
        benchmark
        URL https://github.com/google/benchmark/archive/refs/tags/v1.10.0.tar.gz
        URL_HASH SHA256=acc5c7c0fbed855c4aaa2d7c3c36fb82b0c15c28f4e151e3f679c2fc0aa404af
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        EXCLUDE_FROM_ALL
    )
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(benchmark)
    add_subdirectory(benchmarks)
endif()

# Install targets (disabled for fuzzer-instrumented builds)
if(OPEN_METEO_ENABLE_INSTALL)
    set(OPEN_METEO_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/open_meteo")

    install(TARGETS open_meteo_core open_meteo_http open_meteo_models open_meteo_api open_meteo
        EXPORT open_meteoTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(DIRECTORY include/open_meteo DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

    configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/open_meteoConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/open_meteoConfig.cmake
        INSTALL_DESTINATION ${OPEN_METEO_INSTALL_CMAKEDIR}
    )
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/open_meteoConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )
    export(EXPORT open_meteoTargets
        FILE ${CMAKE_CURRENT_BINARY_DIR}/open_meteoTargets.cmake
        NAMESPACE open_meteo::
    )
    install(EXPORT open_meteoTargets
        FILE open_meteoTargets.cmake
        NAMESPACE open_meteo::
        DESTINATION ${OPEN_METEO_INSTALL_CMAKEDIR}
    )
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/open_meteoConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/open_meteoConfigVersion.cmake
        DESTINATION ${OPEN_METEO_INSTALL_CMAKEDIR}
    )
endif()
