cmake_minimum_required(VERSION 3.16)
project(NyrexVJPlugins C)

set(NYREXVJ_INCLUDE "" CACHE PATH "Folder that holds nyrexvj_plugin.h from the NyrexVJ repository")
if(NOT NYREXVJ_INCLUDE OR NOT EXISTS "${NYREXVJ_INCLUDE}/nyrexvj_plugin.h")
    message(FATAL_ERROR "Set NYREXVJ_INCLUDE to the plugins/include folder of NyrexVJ")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

function(nyrexvj_plugin id target)
    add_library(${target} MODULE ${ARGN})
    target_include_directories(${target} PRIVATE "${NYREXVJ_INCLUDE}")
    set_target_properties(${target} PROPERTIES
        PREFIX ""
        OUTPUT_NAME ${target}
        LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/out/${id}>"
        RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/out/${id}>")
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
        target_link_libraries(${target} PRIVATE m)
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/plugins/${id}/plugin.json" "$<TARGET_FILE_DIR:${target}>/plugin.json"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/plugins/${id}/preview.png" "$<TARGET_FILE_DIR:${target}>/preview.png")
endfunction()

nyrexvj_plugin(nyrexvj-beat-patterns nyrexvj_beat_patterns plugins/nyrexvj-beat-patterns/src/beat_patterns.c)
nyrexvj_plugin(nyrexvj-countdown nyrexvj_countdown plugins/nyrexvj-countdown/src/countdown.c)
nyrexvj_plugin(nyrexvj-vhs nyrexvj_vhs plugins/nyrexvj-vhs/src/vhs.c)
nyrexvj_plugin(nyrexvj-heat-map nyrexvj_heat_map plugins/nyrexvj-heat-map/src/heat_map.c)
nyrexvj_plugin(nyrexvj-light-leaks nyrexvj_light_leaks plugins/nyrexvj-light-leaks/src/light_leaks.c)
nyrexvj_plugin(nyrexvj-light-sweep nyrexvj_light_sweep plugins/nyrexvj-light-sweep/src/light_sweep.c)
nyrexvj_plugin(nyrexvj-euclid nyrexvj_euclid plugins/nyrexvj-euclid/src/euclid.c)
nyrexvj_plugin(nyrexvj-bar-counter nyrexvj_bar_counter plugins/nyrexvj-bar-counter/src/bar_counter.c)
