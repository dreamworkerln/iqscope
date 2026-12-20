#!/usr/bin/env bash
set -euo pipefail

repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
ref=$(git -C "$repo" rev-parse --verify "${1:-HEAD}^{commit}")
repetitions=${2:-12}
mode=()
if (( $# == 3 )) && [[ $3 == --fast-drag ]]; then
    mode=("$3")
elif (( $# > 2 )); then
    printf 'Usage: %s [ref] [repetitions] [--fast-drag]\n' "$0" >&2
    exit 2
fi
scratch=$(mktemp -d)
tag="iqscope-waveform-measure:$(basename "$scratch" | tr '[:upper:]' '[:lower:]' | tr -d '.')"
cleanup() {
    docker image rm "$tag" >/dev/null 2>&1 || true
    rm -rf -- "$scratch"
}
trap cleanup EXIT

git -C "$repo" archive "$ref" -- include src ci/Dockerfile.ubuntu-22.04-release | tar -x -C "$scratch"
cp -- "$repo/tools/perf/waveform_response.cpp" "$scratch/"
# Reuse the release image's toolchain and Qt for both archived Viewer implementations.
sed '/^WORKDIR /,$d' "$scratch/ci/Dockerfile.ubuntu-22.04-release" > "$scratch/Dockerfile"
cat > "$scratch/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.24)
project(WaveformResponse LANGUAGES CXX)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
add_executable(waveform_response waveform_response.cpp
    src/app/WaveformPrototype.cpp src/app/WaveformTiles.cpp src/core/io/IqWaveform.cpp
    src/core/io/IqSynthesizer.cpp src/core/io/SampleBlock.cpp)
# Wrap the production reduction call to measure it with its normal input data.
set_source_files_properties(src/core/io/IqWaveform.cpp PROPERTIES
    COMPILE_DEFINITIONS readWaveform=readWaveformForProbe)
target_compile_features(waveform_response PRIVATE cxx_std_20)
target_include_directories(waveform_response PRIVATE include src/app)
target_link_libraries(waveform_response PRIVATE Qt6::Widgets)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/app/ViewerCompute.cpp")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FFTW3F REQUIRED IMPORTED_TARGET fftw3f)
    target_sources(waveform_response PRIVATE
        src/app/ViewerCompute.cpp src/app/TaskScheduler.cpp
        src/core/resources/ResourceBudget.cpp
        src/core/fft/FftContext.cpp src/core/fft/FftContextPool.cpp
        src/core/fft/StftTile.cpp src/core/fft/StftLod.cpp src/core/fft/StftEngine.cpp
        src/core/fft/StftGrid.cpp src/core/fft/FrequencyGrid.cpp src/core/fft/Window.cpp src/core/fft/Spectrum.cpp
        src/core/coordinates/FrequencyCoordinates.cpp)
    target_compile_definitions(waveform_response PRIVATE IQSCOPE_SHARED_VIEWER)
    target_link_libraries(waveform_response PRIVATE PkgConfig::FFTW3F)
endif()
CMAKE
cat >> "$scratch/Dockerfile" <<'DOCKER'
WORKDIR /probe
COPY include/ include/
COPY src/ src/
COPY CMakeLists.txt waveform_response.cpp ./
RUN --network=none cmake -S . -B /work -G Ninja -DCMAKE_BUILD_TYPE=Release \
    && cmake --build /work --parallel 4
DOCKER

docker build --pull=false --platform linux/amd64 --tag "$tag" "$scratch" >&2
printf 'Measured source revision: %s\n' "$ref" >&2
docker run --rm --pull=never --network=none --user "$(id -u):$(id -g)" \
    -e HOME=/tmp -e QT_QPA_PLATFORM=offscreen -e QT_SCALE_FACTOR=1 -e LC_ALL=C \
    "$tag" /work/waveform_response "$repetitions" "${mode[@]}"
