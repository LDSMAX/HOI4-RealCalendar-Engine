cmake_minimum_required(VERSION 3.16)
project(HOI4RealCalendarReadOnlyProbe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(hoi4_real_calendar_probe SHARED
    src/probe_dll.cpp
    ../src/real_calendar.cpp
)
target_compile_definitions(hoi4_real_calendar_probe PRIVATE HOI4_PROBE_DLL)
target_include_directories(hoi4_real_calendar_probe PRIVATE ../src)
set_target_properties(hoi4_real_calendar_probe PROPERTIES
    OUTPUT_NAME "hoi4_real_calendar_probe"
    PREFIX ""
)
if(MINGW)
    # The game directory must not depend on MinGW runtime DLLs.
    target_link_options(hoi4_real_calendar_probe PRIVATE
        -static -static-libgcc -static-libstdc++
    )
endif()

add_library(version SHARED proxy/version_proxy.cpp)
set_target_properties(version PROPERTIES
    PREFIX ""
)
if(MINGW)
    # Passing a .def file through an absolute path containing non-ASCII
    # directories can be mangled by the MinGW linker driver. Link against a
    # build-local copy using a relative name instead.
    configure_file(
        proxy/version_proxy.def
        "${CMAKE_CURRENT_BINARY_DIR}/version_proxy.def"
        COPYONLY
    )
    target_link_options(version PRIVATE "version_proxy.def")
    target_link_options(version PRIVATE
        -static -static-libgcc -static-libstdc++
    )
else()
    target_sources(version PRIVATE proxy/version_proxy.def)
endif()
