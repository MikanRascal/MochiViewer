# -*- cmake -*-
#
# pnj2k (ParanoidJ2K): Rust JPEG 2000 Part 1 / HTJ2K codec (MIT OR Apache-2.0),
# statically linked via pnj2k-capi (no external runtime DLL / .so).
#
# Upstream source tarball is fetched and SHA256-verified into SL_3P_CACHE_DIR so
# offline rebuilds reuse the cache. Set -DPNJ2K_SOURCE_DIR=<path> to build against
# a local checkout or PR branch instead of the pinned tarball.
include_guard(GLOBAL)

include(Prebuilt)   # SL_3P_CACHE_DIR

set(PNJ2K_COMMIT "e79617a678e11445a1482fab83eb5327a3dafc55")
set(PNJ2K_SHA256 "63ad015216764e44a878b0b94410f79d506b8386da7cbfcde357b8fb4501dcfc")
set(PNJ2K_SOURCE_URL "https://codeload.github.com/AlchemyViewer/pnj2k/tar.gz/${PNJ2K_COMMIT}"
    CACHE STRING "pnj2k source archive URL (a mirror must serve the same bytes)")
set(PNJ2K_SOURCE_DIR "" CACHE PATH
    "Optional local checkout of pnj2k (bypasses pinned tarball download)")

find_program(CARGO_EXECUTABLE cargo
  HINTS
    "$ENV{CARGO_HOME}/bin"
    "$ENV{USERPROFILE}/.cargo/bin"
    "$ENV{HOME}/.cargo/bin"
  REQUIRED)

if (PNJ2K_SOURCE_DIR)
  file(TO_CMAKE_PATH "${PNJ2K_SOURCE_DIR}" PNJ2K_ROOT)
  if (NOT EXISTS "${PNJ2K_ROOT}/crates/pnj2k-capi/include/pnj2k.h")
    message(FATAL_ERROR "pnj2k: PNJ2K_SOURCE_DIR='${PNJ2K_ROOT}' does not contain crates/pnj2k-capi/include/pnj2k.h")
  endif ()
  set(_pnj2k_cargo_extra_flags "")
else ()
  set(_pnj2k_src_parent "${CMAKE_BINARY_DIR}/3p-src")
  set(PNJ2K_ROOT "${_pnj2k_src_parent}/pnj2k-${PNJ2K_COMMIT}")
  set(_pnj2k_stamp "${_pnj2k_src_parent}/pnj2k.extracted")
  string(SUBSTRING "${PNJ2K_COMMIT}" 0 12 _pnj2k_short)
  set(_pnj2k_archive "${SL_3P_CACHE_DIR}/pnj2k-${_pnj2k_short}.tar.gz")

  set(_pnj2k_have "")
  if (EXISTS "${_pnj2k_stamp}")
    file(READ "${_pnj2k_stamp}" _pnj2k_have)
    string(STRIP "${_pnj2k_have}" _pnj2k_have)
  endif ()
  if (NOT _pnj2k_have STREQUAL "${PNJ2K_SHA256}" OR NOT EXISTS "${PNJ2K_ROOT}/crates/pnj2k-capi/include/pnj2k.h")
    set(_pnj2k_ok FALSE)
    if (EXISTS "${_pnj2k_archive}")
      file(SHA256 "${_pnj2k_archive}" _pnj2k_got)
      if (_pnj2k_got STREQUAL "${PNJ2K_SHA256}")
        set(_pnj2k_ok TRUE)
      else ()
        message(WARNING "pnj2k: ${_pnj2k_archive} does not match its SHA256; downloading again")
        file(REMOVE "${_pnj2k_archive}")
      endif ()
    endif ()
    if (NOT _pnj2k_ok)
      file(MAKE_DIRECTORY "${SL_3P_CACHE_DIR}")
      string(RANDOM LENGTH 8 _rnd)
      set(_part "${_pnj2k_archive}.part-${_rnd}")
      message(STATUS "pnj2k: downloading ${_pnj2k_short} <- ${PNJ2K_SOURCE_URL}")
      file(DOWNLOAD "${PNJ2K_SOURCE_URL}" "${_part}"
           STATUS _status
           TLS_VERIFY ON
           INACTIVITY_TIMEOUT 120
           EXPECTED_HASH SHA256=${PNJ2K_SHA256})
      list(GET _status 0 _code)
      if (NOT _code EQUAL 0)
        list(GET _status 1 _msg)
        file(REMOVE "${_part}")
        message(FATAL_ERROR "pnj2k: failed to download ${PNJ2K_SOURCE_URL}: ${_msg} "
                            "(or configure with -DUSE_PNJ2K=OFF to fall back to OpenJPEG)")
      endif ()
      file(RENAME "${_part}" "${_pnj2k_archive}")
    endif ()
    message(STATUS "pnj2k: unpacking ${_pnj2k_short}")
    file(REMOVE_RECURSE "${PNJ2K_ROOT}")
    file(REMOVE "${_pnj2k_stamp}")
    file(ARCHIVE_EXTRACT INPUT "${_pnj2k_archive}" DESTINATION "${_pnj2k_src_parent}")
    if (NOT EXISTS "${PNJ2K_ROOT}/crates/pnj2k-capi/include/pnj2k.h")
      message(FATAL_ERROR "pnj2k: ${_pnj2k_archive} did not unpack to ${PNJ2K_ROOT}")
    endif ()
    file(WRITE "${_pnj2k_stamp}" "${PNJ2K_SHA256}\n")
  endif ()
  set(_pnj2k_cargo_extra_flags "--locked")
endif ()

set(PNJ2K_TARGET_DIR "${CMAKE_BINARY_DIR}/pnj2k-target")
if (WINDOWS)
  set(_pnj2k_lib "${PNJ2K_TARGET_DIR}/release/pnj2k_capi.lib")
else ()
  set(_pnj2k_lib "${PNJ2K_TARGET_DIR}/release/libpnj2k_capi.a")
endif ()

# Track core Cargo / C-API sources so local edits or commit bumps rebuild the staticlib.
file(GLOB_RECURSE _pnj2k_sources CONFIGURE_DEPENDS
  "${PNJ2K_ROOT}/Cargo.toml"
  "${PNJ2K_ROOT}/Cargo.lock"
  "${PNJ2K_ROOT}/crates/pnj2k/Cargo.toml"
  "${PNJ2K_ROOT}/crates/pnj2k/src/*.rs"
  "${PNJ2K_ROOT}/crates/pnj2k-capi/Cargo.toml"
  "${PNJ2K_ROOT}/crates/pnj2k-capi/src/*.rs"
  "${PNJ2K_ROOT}/crates/pnj2k-capi/include/pnj2k.h"
)

add_custom_command(
  OUTPUT "${_pnj2k_lib}"
  COMMAND "${CARGO_EXECUTABLE}" rustc
    --manifest-path "${PNJ2K_ROOT}/Cargo.toml"
    --package pnj2k-capi
    --release
    ${_pnj2k_cargo_extra_flags}
    --lib
    --crate-type staticlib
    --target-dir "${PNJ2K_TARGET_DIR}"
  DEPENDS ${_pnj2k_sources}
  WORKING_DIRECTORY "${PNJ2K_ROOT}"
  COMMENT "Building pnj2k-capi static library (cargo rustc --release)"
  VERBATIM
)

add_custom_target(pnj2k_capi_build DEPENDS "${_pnj2k_lib}")

add_library(ll::pnj2k STATIC IMPORTED GLOBAL)
set_target_properties(ll::pnj2k PROPERTIES
  IMPORTED_LOCATION "${_pnj2k_lib}"
)
add_dependencies(ll::pnj2k pnj2k_capi_build)
target_include_directories(ll::pnj2k SYSTEM INTERFACE
  "${PNJ2K_ROOT}/crates/pnj2k-capi/include"
)

if (WINDOWS)
  # Native static libraries required by Rust std on x86_64-pc-windows-msvc
  # (verified with rustc --crate-type=staticlib --print=native-static-libs).
  target_link_libraries(ll::pnj2k INTERFACE
    kernel32
    ntdll
    userenv
    ws2_32
    dbghelp
    synchronization
  )
elseif (LINUX)
  target_link_libraries(ll::pnj2k INTERFACE
    pthread
    ${CMAKE_DL_LIBS}
    m
  )
elseif (DARWIN)
  target_link_libraries(ll::pnj2k INTERFACE
    System
    resolv
    c
    m
  )
endif ()
