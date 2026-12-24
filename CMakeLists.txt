cmake_minimum_required(VERSION 3.24)
project(IQScope VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(IQSCOPE_BUILD_GUI "Build the Qt viewer" ON)
option(IQSCOPE_ENABLE_PROFILING "Compile optional probes in RelWithDebInfo" OFF)
option(IQSCOPE_FETCH_DEPS "Fetch pinned missing project dependencies" ON)
set(IQSCOPE_SANITIZER "none" CACHE STRING "none, address-undefined, or thread")
set_property(CACHE IQSCOPE_SANITIZER PROPERTY STRINGS none address-undefined thread)

include(CTest)
include(cmake/Dependencies.cmake)
find_package(Threads REQUIRED)

function(iqscope_target_options target)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
    if(IQSCOPE_SANITIZER STREQUAL "address-undefined")
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    elseif(IQSCOPE_SANITIZER STREQUAL "thread")
        target_compile_options(${target} PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=thread)
    elseif(NOT IQSCOPE_SANITIZER STREQUAL "none")
        message(FATAL_ERROR "Unsupported IQSCOPE_SANITIZER: ${IQSCOPE_SANITIZER}")
    endif()
endfunction()

add_library(iqscope_core STATIC
    src/core/Version.cpp
    src/core/resources/ResourceBudget.cpp
    src/core/resources/ProcessMemoryStats.cpp
    src/core/fft/FftContext.cpp
    src/core/fft/FftContextPool.cpp
    src/core/fft/Window.cpp
    src/core/fft/Spectrum.cpp
    src/core/fft/FrequencyGrid.cpp
    src/core/fft/SpectrumResult.cpp
    src/core/fft/StftGrid.cpp
    src/core/fft/StftEngine.cpp
    src/core/fft/StftTile.cpp
    src/core/fft/StftLod.cpp
    src/core/fft/FullSpanSpectrum.cpp
    src/core/fft/SelectionFft.cpp
    src/core/coordinates/SampleCoordinates.cpp
    src/core/coordinates/TimeCoordinates.cpp
    src/core/coordinates/FrequencyCoordinates.cpp
    src/core/coordinates/PhysicalRoi.cpp
    src/core/io/SampleBlock.cpp
    src/core/io/IqSynthesizer.cpp
    src/core/io/IqWaveform.cpp
    src/core/io/RawIqFile.cpp
    src/core/io/PacedIqSource.cpp
    src/core/io/GqrxFilename.cpp
    src/core/io/SidecarRecording.cpp
    src/core/logging/LogQueue.cpp
    src/core/logging/Logger.cpp
)
target_include_directories(iqscope_core PUBLIC include)
if(IQSCOPE_ENABLE_PROFILING)
    target_compile_definitions(iqscope_core PUBLIC "$<$<CONFIG:RelWithDebInfo>:IQSCOPE_PROFILING=1>")
endif()
target_link_libraries(iqscope_core PRIVATE PkgConfig::FFTW3F spdlog::spdlog Threads::Threads)
iqscope_target_options(iqscope_core)

if(IQSCOPE_BUILD_GUI)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets OpenGLWidgets)
    find_package(OpenGL REQUIRED)
    add_executable(iqscope
        src/app/main.cpp
        src/app/AnritsuMetadata.cpp
        src/app/BenchmarkDialog.cpp
        src/app/BenchmarkRunner.cpp
        src/app/BenchmarkSpectral.cpp
        src/app/BenchmarkContention.cpp
        src/app/BenchmarkCore.cpp
        src/app/BenchmarkReport.cpp
        src/app/PerformanceMonitorDock.cpp
        src/app/SystemInfo.cpp
        src/app/SystemInfoDialog.cpp
        src/app/Technodrama.cpp
        src/app/TaskScheduler.cpp
        src/app/StftTilePipeline.cpp
        src/app/StftPrefetch.cpp
        src/app/SpectrogramPrototype.cpp
        src/app/SpectrogramSurface.cpp
        src/app/FullSpanPrototype.cpp
        src/app/WaveformPrototype.cpp
        src/app/WaveformTiles.cpp
        src/app/ViewerCompute.cpp
        src/app/QtLogBridge.cpp
        src/app/LoggingSettings.cpp
        src/app/SidecarCodec.cpp
        src/app/SidecarFile.cpp
        src/app/RecordingMetadataStore.cpp
    )
    qt_add_resources(iqscope about_assets
        PREFIX "/iqscope"
        BASE src/app/resources
        FILES src/app/resources/femme-soule-drunken-goddess-reflux-transparent.gif
    )
    target_link_libraries(iqscope PRIVATE iqscope_core Qt6::Widgets Qt6::OpenGLWidgets OpenGL::GL)
    # Native wheel input is optional on platforms without XCB development files.
    find_path(IQSCOPE_XCB_INCLUDE xcb/xcb.h)
    find_library(IQSCOPE_XCB_LIBRARY xcb)
    if(IQSCOPE_XCB_INCLUDE AND IQSCOPE_XCB_LIBRARY)
        target_include_directories(iqscope PRIVATE ${IQSCOPE_XCB_INCLUDE})
        target_link_libraries(iqscope PRIVATE ${IQSCOPE_XCB_LIBRARY})
        target_compile_definitions(iqscope PRIVATE IQSCOPE_HAVE_XCB=1)
    endif()
    iqscope_target_options(iqscope)
endif()

find_package(Git QUIET)
set(IQSCOPE_ARCHIVE_GIT_SHA "" CACHE STRING "Full Git object ID for a verified source archive")
set(IQSCOPE_ARCHIVE_GIT_BRANCH "" CACHE STRING "Branch or detached state for a verified source archive")
set(iqscope_build_info_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/$<CONFIG>")
set(iqscope_build_info "${iqscope_build_info_dir}/BuildInfoGenerated.hpp")
add_custom_target(iqscope_build_info
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}" "-DOUTPUT=${iqscope_build_info}"
        "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}" "-DARCHIVE_SHA=${IQSCOPE_ARCHIVE_GIT_SHA}"
        "-DARCHIVE_BRANCH=${IQSCOPE_ARCHIVE_GIT_BRANCH}" "-DAPP_VERSION=${PROJECT_VERSION}"
        "-DCONFIGURATION=$<CONFIG>" "-DCOMPILER=${CMAKE_CXX_COMPILER_ID}"
        "-DCOMPILER_VERSION=${CMAKE_CXX_COMPILER_VERSION}" "-DCPP_STANDARD=${CMAKE_CXX_STANDARD}"
        "-DQT_VERSION=${Qt6_VERSION}" "-DFFTW_VERSION=${FFTW3F_VERSION}"
        "-DSANITIZER=${IQSCOPE_SANITIZER}" "-DARCHITECTURE=${CMAKE_SYSTEM_PROCESSOR}"
        "-DBUILD_GUI=${IQSCOPE_BUILD_GUI}" "-DBUILD_TESTS=${BUILD_TESTING}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteBuildInfo.cmake"
    BYPRODUCTS "${iqscope_build_info}"
    VERBATIM
)
add_dependencies(iqscope_core iqscope_build_info)
target_include_directories(iqscope_core PRIVATE "${iqscope_build_info_dir}")

if(BUILD_TESTING)
    if(Git_FOUND)
        add_test(NAME BuildInfo.GitMetadata
            COMMAND "${CMAKE_COMMAND}" "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
                "-DGENERATOR=${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteBuildInfo.cmake"
                "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/build-info-test"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/BuildInfoGit.cmake"
        )
    endif()
    add_executable(iqscope_tests
        tests/unit/BuildSmokeTest.cpp
        tests/unit/resources/ResourceBudgetTest.cpp
        tests/unit/cache/TypedCacheTest.cpp
        tests/unit/resources/ProcessMemoryStatsTest.cpp
        tests/unit/fft/FftContextTest.cpp
        tests/unit/fft/WindowTest.cpp
        tests/unit/fft/SpectrumTest.cpp
        tests/unit/fft/SpectrumResultTest.cpp
        tests/unit/fft/StftGridTest.cpp
        tests/unit/fft/StftEngineTest.cpp
        tests/unit/fft/StftTileSchedulingTest.cpp
        tests/unit/fft/StftLodTest.cpp
        tests/integration/FftStftIntegrationTest.cpp
        tests/unit/coordinates/SampleCoordinatesTest.cpp
        tests/unit/coordinates/TimeCoordinatesTest.cpp
        tests/unit/coordinates/FrequencyCoordinatesTest.cpp
        tests/unit/coordinates/PhysicalRoiTest.cpp
        tests/unit/io/RawIqFileTest.cpp
        tests/unit/io/SyntheticIqSourceTest.cpp
        tests/unit/io/IqWaveformTest.cpp
        tests/unit/io/GqrxFilenameTest.cpp
        tests/unit/io/SidecarRecordingTest.cpp
        tests/unit/logging/LogQueueTest.cpp
        tests/unit/logging/LoggerTest.cpp
    )
    target_include_directories(iqscope_tests PRIVATE src/core/logging)
    target_link_libraries(iqscope_tests PRIVATE iqscope_core GTest::gtest_main PkgConfig::FFTW3F spdlog::spdlog Threads::Threads)
    iqscope_target_options(iqscope_tests)
    # Run discovery at test time, avoiding instrumented binaries during build.
    include(GoogleTest)
    gtest_discover_tests(iqscope_tests DISCOVERY_MODE PRE_TEST)
    if(IQSCOPE_BUILD_GUI)
        target_sources(iqscope_tests PRIVATE
            src/app/QtLogBridge.cpp
            src/app/LoggingSettings.cpp
            tests/unit/app/QtLoggingTest.cpp
            src/app/TaskScheduler.cpp
            tests/unit/app/TaskSchedulerTest.cpp
            src/app/StftTilePipeline.cpp
            tests/unit/app/StftInFlightTest.cpp
            src/app/StftPrefetch.cpp
            tests/unit/app/StftPrefetchTest.cpp
            src/app/WaveformTiles.cpp
            src/app/ViewerCompute.cpp
            tests/unit/app/WaveformTilesTest.cpp
            src/app/SidecarCodec.cpp
            src/app/SidecarFile.cpp
            src/app/RecordingMetadataStore.cpp
            tests/unit/app/SidecarCodecTest.cpp
            tests/unit/app/SidecarFileTest.cpp
            tests/unit/app/RecordingMetadataStoreTest.cpp
        )
        target_include_directories(iqscope_tests PRIVATE src/app)
        target_link_libraries(iqscope_tests PRIVATE Qt6::Core)
        add_test(NAME Viewer.Startup COMMAND iqscope --smoke-test)
        set_tests_properties(Viewer.Startup PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 15)
    endif()
endif()
