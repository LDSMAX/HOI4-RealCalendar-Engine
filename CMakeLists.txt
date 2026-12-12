cmake_minimum_required(VERSION 3.16)
project(HOI4RealCalendarEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(real_calendar STATIC
    src/real_calendar.cpp
    src/calendar_probe.cpp
    src/engine_date_probe.cpp
)

add_executable(real_calendar_test tests/test_real_calendar.cpp)
target_include_directories(real_calendar_test PRIVATE src)
target_link_libraries(real_calendar_test PRIVATE real_calendar)

add_executable(engine_date_probe_test src/engine_date_probe_test.cpp)
target_include_directories(engine_date_probe_test PRIVATE src)
target_link_libraries(engine_date_probe_test PRIVATE real_calendar)

enable_testing()
add_test(NAME real_calendar_test COMMAND real_calendar_test)
add_test(NAME engine_date_probe_test COMMAND engine_date_probe_test)

add_executable(pe_calendar_report tools/pe_calendar_report.cpp)
target_include_directories(pe_calendar_report PRIVATE src)

if(WIN32)
    add_executable(process_date_diag tools/process_date_diag.cpp)
    target_link_libraries(process_date_diag PRIVATE psapi)
endif()

if(WIN32)
    add_library(hoirc_read_probe SHARED
        src/engine_date_probe.cpp
    )
    target_include_directories(hoirc_read_probe PRIVATE src)
    target_compile_definitions(hoirc_read_probe PRIVATE HOIRC_READ_PROBE_DLL=1)
endif()
