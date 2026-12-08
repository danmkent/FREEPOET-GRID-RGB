cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico CACHE STRING "Board type")
include(pico_sdk_import.cmake)

project(freepoet-iii C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Keep absolute paths out of the binary.
#
# __FILE__ and the SDK's assert macros embed the path of every source file in
# .rodata, so the same tree built from two different directories produced
# binaries that differed by the length of those paths. Rewrite the three roots
# to stable names, which makes the output depend only on the sources.
#
# Applied before pico_sdk_init() so the SDK subdirectories inherit it too.
add_compile_options(
    -ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=.
    -ffile-prefix-map=${CMAKE_CURRENT_BINARY_DIR}=./build
    -ffile-prefix-map=${PICO_SDK_PATH}=/pico-sdk
)

pico_sdk_init()

add_compile_definitions(
    PICO_MALLOC_PANIC=0
    PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64
)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_custom_command(
    OUTPUT
        ${CMAKE_SOURCE_DIR}/iii/resource/lib_lua.h
        ${CMAKE_SOURCE_DIR}/iii/resource/lib_lua.c
    COMMAND
        ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/embed.py
        ${CMAKE_SOURCE_DIR}/iii/lua/lib.lua
        ${CMAKE_SOURCE_DIR}/iii/resource
    DEPENDS
        ${CMAKE_SOURCE_DIR}/iii/lua/lib.lua
        ${CMAKE_SOURCE_DIR}/tools/embed.py
)

add_custom_target(embedded_resources
    DEPENDS
        ${CMAKE_SOURCE_DIR}/iii/resource/lib_lua.h
        ${CMAKE_SOURCE_DIR}/iii/resource/lib_lua.c
)

add_executable(freepoet-iii
    src/main.cpp
    src/freepoet_trellis.cpp
    src/device_freepoet.cpp
    src/device_lua.c
    src/newlib_locks.c
    src/syscalls_compat.c
    src/usb/usb_descriptors.cpp

    iii/flash.c
    iii/fs.c
    iii/iii.c
    iii/metro.c
    iii/midi.c
    iii/repl.c
    iii/serial.c
    iii/util.c
    iii/vm.c
    iii/resource/lib_lua.c
)

target_compile_definitions(freepoet-iii PRIVATE PICO_DIVIDER_IN_RAM=1)

add_dependencies(freepoet-iii embedded_resources)
pico_generate_pio_header(freepoet-iii ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

target_include_directories(freepoet-iii PUBLIC
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/usb
    ${CMAKE_SOURCE_DIR}/iii
    ${CMAKE_SOURCE_DIR}/lua
    ${CMAKE_SOURCE_DIR}/littlefs
)

add_library(lfs STATIC
    littlefs/lfs.c
    littlefs/lfs_util.c
)
target_include_directories(lfs PUBLIC ${CMAKE_SOURCE_DIR}/littlefs)
target_compile_options(lfs PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-function)
target_link_libraries(freepoet-iii PRIVATE lfs)

add_subdirectory(lua)
target_link_libraries(freepoet-iii PRIVATE lua)

target_link_libraries(freepoet-iii PUBLIC
    pico_stdlib
    pico_multicore
    pico_unique_id
    pico_printf
    hardware_clocks
    hardware_dma
    hardware_flash
    hardware_pio
    hardware_spi
    hardware_sync
    tinyusb_board
    tinyusb_device
)

pico_enable_stdio_usb(freepoet-iii 0)
pico_enable_stdio_uart(freepoet-iii 0)
pico_add_extra_outputs(freepoet-iii)

if(PICO_NO_PICOTOOL)
    set(FREEPOET_ELF2UF2 "" CACHE FILEPATH "Path to elf2uf2 for offline UF2 generation")

    if(NOT FREEPOET_ELF2UF2 AND DEFINED ENV{FREEPOET_ELF2UF2})
        set(FREEPOET_ELF2UF2 "$ENV{FREEPOET_ELF2UF2}" CACHE FILEPATH "Path to elf2uf2 for offline UF2 generation" FORCE)
    endif()

    if(NOT FREEPOET_ELF2UF2)
        find_program(FREEPOET_ELF2UF2_FOUND
            NAMES elf2uf2
            HINTS
                "$ENV{HOME}/.platformio/packages/tool-rp2040tools"
                "$ENV{HOME}/.platformio/packages/framework-arduinopico/tools"
        )

        if(FREEPOET_ELF2UF2_FOUND)
            set(FREEPOET_ELF2UF2 "${FREEPOET_ELF2UF2_FOUND}" CACHE FILEPATH "Path to elf2uf2 for offline UF2 generation" FORCE)
        endif()
    endif()

    if(FREEPOET_ELF2UF2)
        add_custom_command(TARGET freepoet-iii POST_BUILD
            COMMAND ${FREEPOET_ELF2UF2} $<TARGET_FILE:freepoet-iii> ${CMAKE_CURRENT_BINARY_DIR}/freepoet-iii.uf2
            BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/freepoet-iii.uf2
            COMMENT "Generating UF2 with elf2uf2"
            VERBATIM
        )
    else()
        message(WARNING "PICO_NO_PICOTOOL is enabled, but elf2uf2 was not found; UF2 output will not be generated.")
    endif()
endif()
