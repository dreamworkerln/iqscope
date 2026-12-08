include(FetchContent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFTW3F REQUIRED IMPORTED_TARGET fftw3f)

find_package(spdlog 1.10 CONFIG QUIET)
if(NOT TARGET spdlog::spdlog)
    if(NOT IQSCOPE_FETCH_DEPS)
        message(FATAL_ERROR "spdlog not installed; install libspdlog-dev or enable IQSCOPE_FETCH_DEPS")
    endif()
    set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(spdlog
        GIT_REPOSITORY https://github.com/gabime/spdlog.git
        GIT_TAG v1.14.1 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(spdlog)
endif()

if(BUILD_TESTING)
    find_package(GTest 1.10 CONFIG QUIET)
    if(NOT TARGET GTest::gtest_main)
        if(NOT IQSCOPE_FETCH_DEPS)
            message(FATAL_ERROR "GoogleTest not installed; install libgtest-dev or enable IQSCOPE_FETCH_DEPS")
        endif()
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.15.2 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(googletest)
    endif()
endif()
