# -*- coding: utf-8 -*-
# @brief Build file for Audacious Discord RPC plugin
#
# @author onegen <onegen@onegen.dev>
# @author Derzsi Dániel <daniel@tohka.us>
# @author Sturmlilie
#
# @code{.sh}
# cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
# cmake --build build -j$(nproc)
# @endcode
#

cmake_minimum_required(VERSION 3.20)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF)

include(FetchContent)
include(ExternalProject)
find_package(Git REQUIRED)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# === DEFINITION === #

project(
  audacious-discord-rpc
    VERSION 2.4.1
    HOMEPAGE_URL https://github.com/huss2342/audacious-discord-rpc
    LANGUAGES CXX
)

if(WIN32 AND (NOT MINGW OR NOT "$ENV{MSYSTEM}" STREQUAL "UCRT64"))
  message(FATAL_ERROR "Build Windows binaries from the MSYS2 UCRT64 shell.")
endif()

include(CTest)
find_package(Threads REQUIRED)
option(ENABLE_COVERAGE "Instrument core unit tests with gcov" OFF)
option(DISABLE_RPC_CAF "Disable remote album cover lookup" OFF)

add_library(audacious-discord-rpc MODULE "src/audacious-discord-rpc.cpp")
target_compile_features(audacious-discord-rpc PUBLIC cxx_std_23)
target_include_directories(audacious-discord-rpc PRIVATE "include")

# == Compilation Options == #
target_compile_options(audacious-discord-rpc
  PRIVATE
    # Warnings
    -Wall
    -Wextra
    -Wpedantic

    # Generic x86_64_v2 microarchitecture as minimum (#10#issuecomment-4596109645)
    -march=x86-64-v2
    -mtune=generic

    # Release
    # @note Safety hardening flags from systemshardening.com
    # @see https://www.systemshardening.com/articles/linux/linux-memory-protections
    $<$<CONFIG:Release>:
      -DNDEBUG                    # Do Not DEBUG?
      -Ofast                      # Gotta go fast!
      -fstack-protector-strong    # Protecting stacks with buffers
      -fstack-clash-protection    # Probing stacks to prevent clashes
      -fcf-protection=full        # Intel CET control-flow integrity
      # This should remove paths from the source code
      -fdebug-prefix-map=${CMAKE_SOURCE_DIR}=..
      -ffile-prefix-map=${CMAKE_SOURCE_DIR}=..
      $<$<NOT:$<BOOL:${WIN32}>>:  # Linux-only flags
        -D_FORTIFY_SOURCE=2       # Safety-hardened libc bounds in buffers
      >
    >

    # Debug (all the debug symbols!)
    $<$<CONFIG:Debug>:
      -g
      -Og                   # Optimise for debugging
      $<$<NOT:$<BOOL:${WIN32}>>:  # Linux-only flags
        -D_GLIBCXX_ASSERTIONS     # C++ STL boundary checks
        -fsanitize=undefined      # UBSan
      >
    >

  -fPIC # Position-independent code
)

target_link_options(audacious-discord-rpc
  PRIVATE
    $<$<NOT:$<BOOL:${WIN32}>>:  # Linux-only
      $<$<CONFIG:Release>:      # Release builds
        -Wl,-z,relro,-z,now   # Full RELRO
        -Wl,-z,noexecstack    # Non-executable stack
        -Wl,-z,separate-code  # Separate data and code
      >

      $<$<CONFIG:Debug>: # Debug builds
        -fsanitize=undefined  # UBSan
      >
    >

    $<$<BOOL:${WIN32}>: # Windows-only
      -Wl,--exclude-all-symbols
    >
)

# === DEPENDENCIES === #

# == Audacious (audcore) == #
#
# If this fails, make sure your system has the Audacious
# development package installed, e.g. `audacious-dev` (DEB)
# or `audacious-devel` (RPM).
#
# There is no such package on Windows, so this process involves
# compiling Audacious for its headers and linkage.
# The whole process is somewhat experimental.
#

if(WIN32)
  find_program(MESON_EXECUTABLE meson REQUIRED)
  set(audacious_VERSION "4.6.2")
  set(AUDACIOUS_INSTALL_DIR "${CMAKE_BINARY_DIR}/_deps/audacious-install")
  set(AUDACIOUS_SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/audacious/audacious-${audacious_VERSION}")
  if(NOT EXISTS "${AUDACIOUS_SOURCE_DIR}/meson.build")
    set(audacious_archive "${CMAKE_BINARY_DIR}/_deps/audacious-${audacious_VERSION}.tar.bz2")
    file(DOWNLOAD "https://distfiles.audacious-media-player.org/audacious-${audacious_VERSION}.tar.bz2"
      "${audacious_archive}"
      EXPECTED_HASH SHA256=af4c68b7dd09304d382df18616aecd843c8efa4e4eef31bfc76abce465271c83
      TLS_VERIFY ON
      TIMEOUT 120
    )
    # Use the extracted tree directly. Copying its symlinks can fail on Windows.
    file(ARCHIVE_EXTRACT
      INPUT "${audacious_archive}"
      DESTINATION "${CMAKE_BINARY_DIR}/_deps/audacious"
    )
  endif()
  ExternalProject_Add(audacious
    SOURCE_DIR "${AUDACIOUS_SOURCE_DIR}"
    BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/audacious-build"
    CONFIGURE_COMMAND "${MESON_EXECUTABLE}" setup <BINARY_DIR> <SOURCE_DIR>
      --prefix=${AUDACIOUS_INSTALL_DIR}
      --libdir=lib
      --includedir=include
      -Dqt=false
      -Dgtk=false
      -Ddbus=false
    BUILD_COMMAND "${MESON_EXECUTABLE}" compile -C <BINARY_DIR>
    INSTALL_COMMAND "${MESON_EXECUTABLE}" install -C <BINARY_DIR>
  )
else()
  find_package(PkgConfig REQUIRED)
  PKG_SEARCH_MODULE(AUDACIOUS REQUIRED audacious>=4.6)
  PKG_GET_VARIABLE(AUDACIOUS_PLUGIN_DIR audacious plugin_dir)
endif()

# == Glaze (for JSON deserialization) == #

FetchContent_Declare(
  glaze
    GIT_REPOSITORY https://github.com/stephenberry/glaze.git
    GIT_TAG "v7.8.1"
    GIT_PROGRESS TRUE
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(glaze)

# == O. Nemeš’s Discord RPC == #

if(WIN32)
  # NOMINMAX is defined by MinGW libstdc++ headers
  # and Discord RPC library redefines it in windows.hpp.
  # This is a patch that lets it compile anyway.
  add_definitions("-DNOMINMAX")
endif()

FetchContent_Declare(
  discord-rpc
    GIT_REPOSITORY https://github.com/onegen-dev/discord-presence.git
    GIT_TAG 03919f625e076f6c17e62de1a5aa3a2406874c63
    GIT_PROGRESS TRUE
    UPDATE_DISCONNECTED ON
)

FetchContent_MakeAvailable(discord-rpc)

if(IS_DIRECTORY "${discord-rpc_SOURCE_DIR}")
  set_property(
    DIRECTORY ${discord-rpc_SOURCE_DIR}
    PROPERTY EXCLUDE_FROM_ALL YES
  )
endif()

# == cURL / WinHTTP == #
#
# This plugin uses cURL to fetch remote content on Linux et sim,
# and WinHTTP (OS built-in interface) on Windows. As of now,
# the cover fetching is still considered unstable so people
# can disable cover art fetching (CAF) with DISABLE_RPC_CAF.
# If system fails to find cURL, the build doesn’t fail, only warning
# CAF is implicitly disabled and it moves on without it.
#
# @note Cover art fetching is opt-in in the plugin settings.
#       Release pre-builds have cover art fetching enabled as such.
#       Disabling them at build-time means this feature won’t even
#       appear there. Omitting the feature logically results
#       in a smaller binary.
#
# @todo Make an `option` for disabling CAF and drop the arbitrary
#             abbreviation.
#

if(NOT DISABLE_RPC_CAF)
  if(WIN32)
    set(DISABLE_RPC_CAF FALSE)
    set(CURL_FOUND FALSE)
    target_sources(audacious-discord-rpc PRIVATE "src/fetch-winhttp.cpp")
    message(STATUS "WIN build: WinHTTP will be used for cover art fetching.")
  else()
    find_package(CURL QUIET)
    if(NOT CURL_FOUND)
      set(DISABLE_RPC_CAF TRUE)
      target_sources(audacious-discord-rpc PRIVATE "src/fetch-noop.cpp")
      message(WARNING "LIN build, no cURL: cover art fetching disabled.")
    else()
      set(DISABLE_RPC_CAF FALSE)
      target_sources(audacious-discord-rpc PRIVATE "src/fetch-curl.cpp")
      message(STATUS "LIN build, found cURL: cURL will be used for cover art fetching.")
    endif()
  endif()
else()
  message(STATUS "DISABLE_RPC_CAF acknowledged, cover art fetching manually disabled.")
endif()

if(BUILD_TESTING)
  add_executable(audacious-discord-rpc-tests "tests/test_core.cpp")
  target_compile_features(audacious-discord-rpc-tests PRIVATE cxx_std_23)
  target_compile_definitions(audacious-discord-rpc-tests PRIVATE
    AUDRPC_FETCH_DEBOUNCE_MS=0
    AUDRPC_FETCH_MAX_RETRIES=4
  )
  target_include_directories(audacious-discord-rpc-tests PRIVATE
    "include"
    "${glaze_SOURCE_DIR}/include"
  )
  target_link_libraries(audacious-discord-rpc-tests PRIVATE
    glaze::glaze
    Threads::Threads
  )
  if(ENABLE_COVERAGE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(audacious-discord-rpc-tests PRIVATE --coverage -O0 -g)
    target_link_options(audacious-discord-rpc-tests PRIVATE --coverage)
  endif()
  add_test(NAME core-unit-tests COMMAND audacious-discord-rpc-tests)

  if(WIN32 OR CURL_FOUND)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    if(WIN32)
      add_executable(audacious-discord-rpc-fetch-tests
        "tests/test_fetch.cpp"
        "src/fetch-winhttp.cpp"
      )
      target_link_libraries(audacious-discord-rpc-fetch-tests PRIVATE winhttp)
    else()
      add_executable(audacious-discord-rpc-fetch-tests
        "tests/test_fetch.cpp"
        "src/fetch-curl.cpp"
      )
      target_link_libraries(audacious-discord-rpc-fetch-tests PRIVATE CURL::libcurl)
    endif()
    target_compile_features(audacious-discord-rpc-fetch-tests PRIVATE cxx_std_23)
    target_include_directories(audacious-discord-rpc-fetch-tests PRIVATE "include")
    if(ENABLE_COVERAGE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      target_compile_options(audacious-discord-rpc-fetch-tests PRIVATE --coverage -O0 -g)
      target_link_options(audacious-discord-rpc-fetch-tests PRIVATE --coverage)
    endif()
    add_test(NAME http-transport-tests
      COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_http_fixture.py"
        --executable "$<TARGET_FILE:audacious-discord-rpc-fetch-tests>"
    )
    set_tests_properties(http-transport-tests PROPERTIES TIMEOUT 30)
  endif()
endif()

# Once determined in the decision tree above, set the compile flag:
if(DISABLE_RPC_CAF)
  target_compile_definitions(audacious-discord-rpc PRIVATE DISABLE_RPC_CAF=1)
endif()

# === LINKING === #

if(WIN32)
  # Self-built Audacious on Windows
  add_dependencies(audacious-discord-rpc audacious)
  target_include_directories(audacious-discord-rpc PRIVATE "${AUDACIOUS_INSTALL_DIR}/include")
  target_link_directories(audacious-discord-rpc PRIVATE "${AUDACIOUS_INSTALL_DIR}/lib")
endif()

target_include_directories(audacious-discord-rpc PRIVATE
  ${AUDACIOUS_INCLUDE_DIRS}
  "${discord-rpc_SOURCE_DIR}/include"
  "${glaze_SOURCE_DIR}/include"
)

if(NOT WIN32)
  target_link_directories(audacious-discord-rpc PRIVATE ${AUDACIOUS_LIBRARY_DIRS})
endif()

target_link_libraries(audacious-discord-rpc PRIVATE
  audcore
  glaze::glaze
  discord-rpc
)

if(NOT DISABLE_RPC_CAF)
  if(WIN32)
    target_link_libraries(audacious-discord-rpc PRIVATE winhttp)
  elseif(CURL_FOUND)
    target_link_libraries(audacious-discord-rpc PRIVATE CURL::libcurl)
  endif()
endif()

set_target_properties(audacious-discord-rpc
  PROPERTIES
    PREFIX ""
    OUTPUT_NAME "discord-rpc"
)

# === INSTALL OPTIONS === #

if(WIN32)
  # Use Audacious's conventional path by default, but permit custom installs.
  if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "C:/Program Files (x86)/Audacious" CACHE PATH "Audacious install root" FORCE)
  endif()
  set(INSTALL_DIR "${CMAKE_INSTALL_PREFIX}/lib/audacious/General")
else()
  # Plugin location determined by pkg-config
  set(INSTALL_DIR "${AUDACIOUS_PLUGIN_DIR}/General")
endif()

set(AUDRPC_INSTALL_PLUGIN_DIR "${INSTALL_DIR}" CACHE STRING "Audacious General plugin install directory")
install(
  TARGETS audacious-discord-rpc
  LIBRARY DESTINATION "${AUDRPC_INSTALL_PLUGIN_DIR}"
  RUNTIME DESTINATION "${AUDRPC_INSTALL_PLUGIN_DIR}"
)
