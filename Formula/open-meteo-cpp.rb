class OpenMeteoCpp < Formula
  desc "C++23 SDK for the Open-Meteo weather API"
  homepage "https://github.com/Reddimus/open-meteo-cpp"
  url "https://github.com/Reddimus/open-meteo-cpp/archive/refs/tags/v0.5.0.tar.gz"
  sha256 "0000000000000000000000000000000000000000000000000000000000000000"
  license "MIT"
  head "https://github.com/Reddimus/open-meteo-cpp.git", branch: "main"

  depends_on "cmake" => [:build, :test]
  depends_on "curl"

  resource "glaze" do
    url "https://github.com/stephenberry/glaze/archive/refs/tags/v9.1.0.tar.gz"
    sha256 "55f8a675397c505f9bee6c160e1c26b0085868f185d04d7a7727531fdbff4bd4"
  end

  def install
    (buildpath/"third_party/glaze").install resource("glaze")
    args = %W[
      -DFETCHCONTENT_SOURCE_DIR_GLAZE=#{buildpath}/third_party/glaze
      -DOPEN_METEO_BUILD_TESTS=OFF
      -DOPEN_METEO_BUILD_EXAMPLES=OFF
      -DOPEN_METEO_BUILD_BENCHMARKS=OFF
      -DOPEN_METEO_BUILD_FUZZERS=OFF
      -DOPEN_METEO_ENABLE_LTO=OFF
    ]
    system "cmake", "-S", ".", "-B", "build", *args, *std_cmake_args
    system "cmake", "--build", "build"
    system "cmake", "--install", "build"
  end

  test do
    (testpath/"smoke.cpp").write <<~CPP
      #include <open_meteo/open_meteo.hpp>
      int main() {
        open_meteo::WeatherResponse resp;
        const open_meteo::Result<void> r = open_meteo::deserialize_weather_response(
          R"({"current":{"time":"2026-12-14T12:00","temperature_2m":12.5}})", resp);
        return r && resp.current && resp.current->values.at("temperature_2m").front() == 12.5 ? 0 : 1;
      }
    CPP
    (testpath/"CMakeLists.txt").write <<~CMAKE
      cmake_minimum_required(VERSION 3.31)
      project(smoke LANGUAGES CXX)
      set(CMAKE_CXX_STANDARD 23)
      find_package(open_meteo CONFIG REQUIRED)
      add_executable(smoke smoke.cpp)
      target_link_libraries(smoke PRIVATE open_meteo::open_meteo)
    CMAKE
    system "cmake", "-S", testpath, "-B", testpath/"build", "-DCMAKE_PREFIX_PATH=#{prefix}"
    system "cmake", "--build", testpath/"build"
    system testpath/"build/smoke"
  end
end
