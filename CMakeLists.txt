cmake_minimum_required(VERSION 3.20)
project(blackbox_edr_core VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(EDR_SANITIZE "Enable ASan, plus UBSan where supported" OFF)

function(edr_options target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /permissive-)
        if(EDR_SANITIZE)
            target_compile_options(${target} PRIVATE /fsanitize=address)
            target_link_options(${target} PRIVATE /INCREMENTAL:NO)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(EDR_SANITIZE)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

add_library(edr_core STATIC
    src/impact_fsm.cpp
    src/crash_record.cpp
    src/sim_flash.cpp
    src/journal.cpp)
target_include_directories(edr_core PUBLIC include)
target_compile_features(edr_core PUBLIC cxx_std_17)
edr_options(edr_core)

add_executable(edr src/cli_main.cpp)
target_link_libraries(edr PRIVATE edr_core)
edr_options(edr)

include(CTest)
if(BUILD_TESTING)
    find_package(GTest 1.14 CONFIG QUIET)
    if(NOT GTest_FOUND)
        include(FetchContent)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(googletest
            URL https://codeload.github.com/google/googletest/tar.gz/refs/tags/v1.17.0
            URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c)
        FetchContent_MakeAvailable(googletest)
    endif()
    add_executable(edr_tests tests/test_capture.cpp tests/test_record.cpp tests/test_flash.cpp)
    target_link_libraries(edr_tests PRIVATE edr_core GTest::gtest_main)
    edr_options(edr_tests)
    include(GoogleTest)
    gtest_discover_tests(edr_tests)
endif()
