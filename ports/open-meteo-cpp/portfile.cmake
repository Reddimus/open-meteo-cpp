vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO Reddimus/open-meteo-cpp
    REF "v${VERSION}"
    SHA512 5992bc1a005c37349b37e8d1e613efd87829c89896761d87528e997fb46cc1ebc0b303e5e0b3517cd94a70061f0f89a49493cb6ff5ad95c3afe85f2a7f40b9e9
    HEAD_REF main
)

vcpkg_from_github(
    OUT_SOURCE_PATH GLAZE_SOURCE_PATH
    REPO stephenberry/glaze
    REF v9.1.0
    SHA512 220c4648ffe06959f3a524df632f972c92c5cf419edf5e71b17201b49bda339730cb3c33b8d07b042c4e7917c1d221d212e7ca640dc1f666acf8b4138a6e3f7d
    HEAD_REF main
)

vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        "-DFETCHCONTENT_SOURCE_DIR_GLAZE=${GLAZE_SOURCE_PATH}"
        -DOPEN_METEO_BUILD_TESTS=OFF
        -DOPEN_METEO_BUILD_EXAMPLES=OFF
        -DOPEN_METEO_BUILD_CLI=OFF
        -DOPEN_METEO_BUILD_BENCHMARKS=OFF
        -DOPEN_METEO_BUILD_FUZZERS=OFF
        -DOPEN_METEO_ENABLE_LTO=OFF
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME open_meteo CONFIG_PATH lib/cmake/open_meteo)

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE.md")
