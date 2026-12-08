# -*- cmake -*-

add_subdirectory(base)
add_subdirectory(cef)
add_subdirectory(libvlc)

if (LINUX)
    add_subdirectory(gstreamer10)
endif (LINUX)
