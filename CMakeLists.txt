cmake_minimum_required(VERSION 3.20)
project(numkit_time VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(NUMKIT_WITH_SIMD "Enable Google Highway SIMD acceleration" ON)
option(NUMKIT_WITH_THREADS "Enable multi-threaded parallel execution" ON)
option(NUMKIT_BUILD_TESTS "Build GoogleTest suite" ON)
option(NUMKIT_TIME_BUILD_TESTS "Build numkit_time C++ unit tests" ON)

include(FetchContent)

if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_KEEL)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../../keelcpp/keel/CMakeLists.txt")
        set(FETCHCONTENT_SOURCE_DIR_KEEL
            "${CMAKE_CURRENT_SOURCE_DIR}/../../../../keelcpp/keel" CACHE PATH "")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../keelcpp/keel/CMakeLists.txt")
        set(FETCHCONTENT_SOURCE_DIR_KEEL
            "${CMAKE_CURRENT_SOURCE_DIR}/../../../keelcpp/keel" CACHE PATH "")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../keelcpp/keel/CMakeLists.txt")
        set(FETCHCONTENT_SOURCE_DIR_KEEL
            "${CMAKE_CURRENT_SOURCE_DIR}/../../keelcpp/keel" CACHE PATH "")
    endif()
endif()

if(NOT TARGET numkit_value)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../value/CMakeLists.txt")
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../value" _deps/numkit_value)
    else()
        FetchContent_Declare(
            numkit_value
            GIT_REPOSITORY https://github.com/numkit/value.git
            GIT_TAG main
        )
        FetchContent_MakeAvailable(numkit_value)
    endif()
endif()

if(NOT TARGET numkit_sys)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../sys/CMakeLists.txt")
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../sys" _deps/numkit_sys)
    else()
        FetchContent_Declare(
            numkit_sys
            GIT_REPOSITORY https://github.com/numkit/sys.git
            GIT_TAG main
        )
        FetchContent_MakeAvailable(numkit_sys)
    endif()
endif()

set(KEEL_BUILD_TESTS OFF CACHE BOOL "" FORCE)

if(NOT TARGET keel::keel)
    find_package(keel QUIET CONFIG)
endif()
if(NOT TARGET keel::keel)
    FetchContent_Declare(keel GIT_REPOSITORY https://github.com/keelcpp/keel.git GIT_TAG 8fe93d397292dd3cb61f788c90e9f77fad3e4608)
    FetchContent_MakeAvailable(keel)
endif()

add_library(numkit_time STATIC
    src/clock_calendar.cpp
    src/date_parse_fmt.cpp
    src/duration_class.cpp
    src/caldur_class.cpp
    src/datetime_ctor.cpp
    src/datetime_components.cpp
    src/datetime_props.cpp
    src/datetime_ops.cpp
    src/datetime_set.cpp
    src/module.cpp
)
add_library(numkit::time ALIAS numkit_time)

target_compile_definitions(numkit_time PUBLIC NUMKIT_TIME_STATIC=1)

target_include_directories(numkit_time
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(numkit_time
    PUBLIC
        numkit_value
        numkit_sys
    PRIVATE
        keel::keel
)

if(MSVC)
    target_compile_options(numkit_time PRIVATE /W4 /MP /bigobj)
else()
    target_compile_options(numkit_time PRIVATE -Wall -Wextra -fPIC)
endif()

if(NUMKIT_TIME_BUILD_TESTS AND NUMKIT_BUILD_TESTS)
    enable_testing()
    if(NOT TARGET GTest::gtest_main)
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.14.0
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(numkit_time_test tests/cpp_api_test.cpp)
    target_link_libraries(numkit_time_test PRIVATE numkit_time GTest::gtest_main)
    if(MSVC)
        target_compile_options(numkit_time_test PRIVATE /W4 /MP /bigobj)
    endif()
    add_test(NAME numkit_time_test COMMAND numkit_time_test)
endif()
