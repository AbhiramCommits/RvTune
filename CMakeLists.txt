cmake_minimum_required(VERSION 3.16)
project(rvtune LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(RVTUNE_WERROR "Treat compiler warnings as errors" OFF)
option(RVTUNE_SANITIZE "Build with AddressSanitizer + UBSan" OFF)
option(RVTUNE_BUILD_TESTS "Build unit tests (requires network for Catch2)" ON)

add_compile_options(-Wall -Wextra)
if(RVTUNE_WERROR)
  add_compile_options(-Werror)
endif()
if(RVTUNE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
set(RVTUNE_CORE_SOURCES
  src/memory.cpp
  src/elf_loader.cpp
  src/decode.cpp
  src/cpu.cpp
  src/json.cpp
  src/config.cpp
  src/timing.cpp
)

add_library(rvtune_core STATIC ${RVTUNE_CORE_SOURCES})
target_include_directories(rvtune_core
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

# ---------------------------------------------------------------------------
# CLI executable
# ---------------------------------------------------------------------------
add_executable(rvtune src/main.cpp)
target_link_libraries(rvtune PRIVATE rvtune_core)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(RVTUNE_BUILD_TESTS)
  enable_testing()

  include(FetchContent)
  set(FETCHCONTENT_QUIET OFF)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.5.2
    GIT_SHALLOW TRUE)

  FetchContent_MakeAvailable(Catch2)

  file(GLOB RVTUNE_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)

  add_executable(rvtune_tests ${RVTUNE_TEST_SOURCES})
  target_link_libraries(rvtune_tests PRIVATE rvtune_core Catch2::Catch2WithMain)
  target_compile_options(rvtune_tests PRIVATE -Wall -Wextra)
  if(RVTUNE_WERROR)
    target_compile_options(rvtune_tests PRIVATE -Werror)
  endif()
  target_compile_definitions(rvtune_tests PRIVATE
    RVTUNE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

  list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
  include(Catch)
  catch_discover_tests(rvtune_tests)
endif()
