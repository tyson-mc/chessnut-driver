# CMakeLists.txt -- Chessnut -> scidCommunity driver
#
# Build options
#   -DUSE_FAKE_BOARD=ON   Build without the SDK, using FakeBoardSource. Lets you
#                         build and test the whole pipeline before the real
#                         board / SDK is in the tree. (Default OFF.)
#   -DBUILD_TESTS=ON      Build the unit / cross-validation tests. (Default ON.)
#
# Real build (needs the SDK):
#   cmake -S . -B build -G Ninja
#   cmake --build build
#
# Hardware-free build + tests (no SDK needed):
#   cmake -S . -B build -G Ninja -DUSE_FAKE_BOARD=ON
#   cmake --build build
#   ctest --test-dir build --output-on-failure
#
# Source layout (all include paths are qualified from src/):
#   src/board/  board sources + debouncer (hardware -> clean frames)
#   src/chess/  Position + MoveDetector (pure chess logic)
#   src/scid/   ScidBridge (the scid GUI protocol)

cmake_minimum_required(VERSION 3.16)
project(chessnut_scid_driver LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json so clangd (VS Code) gets accurate intellisense.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(USE_FAKE_BOARD "Build with FakeBoardSource instead of the real SDK" OFF)
option(BUILD_TESTS "Build the test suite" ON)

# --- core library: the pure logic, shared by the driver and the tests -------
add_library(driver_core STATIC
    src/chess/Position.cpp
    src/chess/MoveDetector.cpp
    src/board/Debouncer.cpp
    src/scid/ScidBridge.cpp
)
# src/ on the include path is what makes "chess/Position.h" etc. resolve.
target_include_directories(driver_core PUBLIC src)

find_package(Threads REQUIRED)
target_link_libraries(driver_core PUBLIC Threads::Threads)

if(MSVC)
    target_compile_options(driver_core PRIVATE /W4)
else()
    target_compile_options(driver_core PRIVATE -Wall -Wextra)
endif()

# --- the driver executable --------------------------------------------------
add_executable(driver src/main.cpp)
target_link_libraries(driver PRIVATE driver_core)

if(USE_FAKE_BOARD)
    # No SDK: FakeBoardSource is header-only, nothing extra to compile.
    target_compile_definitions(driver PRIVATE USE_FAKE_BOARD)
else()
    # Real build: compile the SDK-backed source and link the SDK + spdlog.
    target_sources(driver PRIVATE src/board/EasyLinkSource.cpp)

    # The SDK header (easy_link_c.h). Adjust to where the SDK lives in your tree.
    target_include_directories(driver PRIVATE
        ${CMAKE_SOURCE_DIR}/lib/include
        ${CMAKE_SOURCE_DIR}/lib/spdlog/include
    )

    # spdlog header-only avoids building/linking its library.
    target_compile_definitions(driver PRIVATE SPDLOG_HEADER_ONLY)

    # The compiled SDK import library. On Windows this is typically easylink.lib
    # (with easylink.dll at runtime). Point this at the real artifact.
    find_library(EASYLINK_LIB
        NAMES easylink EasyLinkSDK
        PATHS ${CMAKE_SOURCE_DIR}/lib
        PATH_SUFFIXES lib bin
    )
    if(EASYLINK_LIB)
        target_link_libraries(driver PRIVATE ${EASYLINK_LIB})
    else()
        message(WARNING
            "EasyLink SDK library not found. Set EASYLINK_LIB or build with "
            "-DUSE_FAKE_BOARD=ON for a hardware-free build.")
    endif()
endif()

# --- tests ------------------------------------------------------------------
if(BUILD_TESTS)
    enable_testing()

    # board_sim: the fixture generator (standalone, no driver deps).
    add_executable(board_sim test/cpp/board_sim.cpp)

    # The cross-validation test links the core and reads board_sim output.
    add_executable(test_detector test/cpp/test_detector.cpp)
    target_link_libraries(test_detector PRIVATE driver_core)

    add_test(
        NAME detector_crossvalidation
        COMMAND ${CMAKE_COMMAND}
            -DSIM=$<TARGET_FILE:board_sim>
            -DTESTER=$<TARGET_FILE:test_detector>
            -P ${CMAKE_SOURCE_DIR}/test/cpp/run_piped.cmake
    )
endif()
