# -*- cmake -*-

project(llimagej2cpnj2k)

include(00-Common)
include(LLCommon)
include(LLImage)
include(Pnj2k)

set(llimagej2cpnj2k_SOURCE_FILES
    llimagej2cpnj2k.cpp
    )

set(llimagej2cpnj2k_HEADER_FILES
    CMakeLists.txt

    llimagej2cpnj2k.h
    )

list(APPEND llimagej2cpnj2k_SOURCE_FILES ${llimagej2cpnj2k_HEADER_FILES})

add_library(llimagej2cpnj2k ${llimagej2cpnj2k_SOURCE_FILES})

target_link_libraries(llimagej2cpnj2k
        llcommon
        llimage
        ll::pnj2k
    )

if (USE_PRECOMPILED_HEADERS)
  target_precompile_headers(llimagej2cpnj2k REUSE_FROM llprecompiled)
endif ()
