# Core library (error, rate limiting, retry)
#
# Glaze is header-only and pulled in via include-path only. This keeps the
# install export set self-contained and prevents Glaze headers from leaking
# into downstream consumers.
add_library(open_meteo_core STATIC
    core/error.cpp
    core/rate_limit.cpp
    core/retry.cpp
)
target_compile_features(open_meteo_core PUBLIC cxx_std_23)
target_include_directories(open_meteo_core PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
open_meteo_apply_warnings(open_meteo_core)

# HTTP client library
add_library(open_meteo_http STATIC
    http/client.cpp
)
target_link_libraries(open_meteo_http PUBLIC open_meteo_core CURL::libcurl)
target_include_directories(open_meteo_http PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
open_meteo_apply_warnings(open_meteo_http)

# Models library (common types, params, geocoding, elevation, seasonal)
add_library(open_meteo_models STATIC
    models/common.cpp
    models/elevation.cpp
    models/geocoding.cpp
    models/params.cpp
    models/seasonal.cpp
)
target_link_libraries(open_meteo_models PUBLIC open_meteo_core)
target_include_directories(open_meteo_models PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
open_meteo_apply_warnings(open_meteo_models)

# API client library
add_library(open_meteo_api STATIC
    api/client.cpp
)
target_link_libraries(open_meteo_api PUBLIC open_meteo_core open_meteo_http open_meteo_models)
target_include_directories(open_meteo_api PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
open_meteo_apply_warnings(open_meteo_api)

# Main SDK library (combines all)
add_library(open_meteo INTERFACE)
target_link_libraries(open_meteo INTERFACE open_meteo_core open_meteo_http open_meteo_models open_meteo_api)

add_library(open_meteo::open_meteo ALIAS open_meteo)
target_include_directories(open_meteo_models SYSTEM PRIVATE ${glaze_SOURCE_DIR}/include)
target_include_directories(open_meteo_core SYSTEM PRIVATE ${glaze_SOURCE_DIR}/include)

if(WIN32)
    target_compile_definitions(open_meteo_http PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
