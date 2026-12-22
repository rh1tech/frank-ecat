#
# frank-ecat — eCat3 (github.com/Ptr314/ecat3) on the FRANK boards (RP2350)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
#
# Licensed under the GNU General Public License v3.0 or later.
#

cmake_minimum_required(VERSION 3.19)

# Any frank-sdk board with video and 8 MB of PSRAM: M1 M2 PB NA NB FZ FN Z0 OP AF OL
set(FRANK_BOARD "M2" CACHE STRING "frank-sdk board ID")
string(TOUPPER "${FRANK_BOARD}" FRANK_BOARD)
# The USB ports, as frank-apple has them: where the native port is the only USB
# host it stays the keyboard's; the UART is the console on PB (the Debug
# Probe's), NA, NB and OL, and there is none on M1, M2 and OP, whose UART pins
# are the PS/2 port's. -DFRANK_CONSOLE=usb is a bench build (the console on the
# USB port, no USB keyboard). Z0, FN, FZ and AF keep frank-sdk's choice.
if(NOT DEFINED FRANK_CONSOLE)
    if(FRANK_BOARD MATCHES "^(M1|M2|PB|OP)$")
        set(FRANK_CONSOLE none CACHE STRING "Console: usb, uart or none")
    elseif(FRANK_BOARD MATCHES "^(NA|NB|OL)$")
        set(FRANK_CONSOLE uart CACHE STRING "Console: usb, uart or none")
    endif()
endif()
if(NOT DEFINED FRANK_USB_HOST AND FRANK_BOARD MATCHES "^(M1|M2|PB|OP|NA|NB|OL)$")
    if(FRANK_CONSOLE STREQUAL "usb")
        set(FRANK_USB_HOST none CACHE STRING "USB host: native, pio or none")
    else()
        set(FRANK_USB_HOST native CACHE STRING "USB host: native, pio or none")
    endif()
endif()
set(FRANK_VIDEO_OUT "hdmi" CACHE STRING "Video output: hdmi or vga")
if(NOT FRANK_VIDEO_OUT MATCHES "^(hdmi|vga)$")
    message(FATAL_ERROR "frank-ecat: FRANK_VIDEO_OUT is hdmi or vga: 80 columns do not fit a TV's 320 dots")
endif()
# HDMI is frank-sdk's hstx, or its pio on the boards whose HDMI pins HSTX does
# not reach (M1, Z0; any HDMI board on request). hstx has 1024x768, each line in
# the machine's own scale (a window and a line callback); pio has 640x480 only,
# and platform/ecat_video.c scales the pictures to it.
if(NOT DEFINED FRANK_HDMI_BACKEND AND FRANK_BOARD MATCHES "^(M1|Z0)$")
    set(FRANK_HDMI_BACKEND pio CACHE STRING "HDMI back-end: hstx or pio")
endif()
if(NOT DEFINED FRANK_VGA_BACKEND)
    if(FRANK_BOARD MATCHES "^(M1|Z0)$")
        set(FRANK_VGA_BACKEND pio CACHE STRING "VGA back-end: hstx_pwm or pio")
    else()
        set(FRANK_VGA_BACKEND hstx_pwm CACHE STRING "VGA back-end: hstx_pwm or pio")
    endif()
endif()
if(FRANK_HDMI_BACKEND MATCHES "^(lut|murm)$")
    message(FATAL_ERROR "frank-ecat: FRANK_HDMI_BACKEND is hstx or pio")
endif()

# These processors emulated a cycle at a time need the 504 MHz; the Fruit Jam's
# own default is 252
if(FRANK_BOARD STREQUAL "AF" AND NOT DEFINED FRANK_CPU_MHZ)
    set(FRANK_CPU_MHZ 504)
    set(FRANK_VREG VREG_VOLTAGE_1_65)
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(frank-sdk/cmake/board.cmake)
include(frank-sdk/pico_sdk_import.cmake)

project(frank-ecat C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

file(READ "${CMAKE_CURRENT_LIST_DIR}/version.txt" ECAT_VERSION_RAW)
string(STRIP "${ECAT_VERSION_RAW}" ECAT_VERSION_RAW)
string(REGEX REPLACE "[ \t]+" ";" ECAT_VERSION_PARTS "${ECAT_VERSION_RAW}")
list(GET ECAT_VERSION_PARTS 0 ECAT_VERSION_MAJOR)
list(GET ECAT_VERSION_PARTS 1 ECAT_VERSION_MINOR)
set(FRANK_ECAT_VERSION "${ECAT_VERSION_MAJOR}.${ECAT_VERSION_MINOR}")

# The eCat3 core throws on configuration errors and finds its devices by dynamic_cast
set(PICO_CXX_ENABLE_EXCEPTIONS 1)
set(PICO_CXX_ENABLE_RTTI 1)

pico_sdk_init()
add_subdirectory(frank-sdk)

# ---------------------------------------------------------------------
# The emulator core
# ---------------------------------------------------------------------
find_package(Python3 REQUIRED COMPONENTS Interpreter)
include(cmake/ecat_core.cmake)

# frank-sdk's linker script with one more section, the emulator's hot functions
# (.ram_hot): it has to stand before .text, whose *(.text*) would take them,
# and frank-sdk has no INCLUDE point there. Their flash copy sits at a fixed
# offset, in the last 256 KB of 4 MB (the smallest flash of these boards),
# past the end of the image; platform/ram_hot.c copies it before the
# constructors run.
set(ECAT_HOT_FLASH 0x3C0000)
file(READ ${FRANK_SDK_DIR}/ld/memmap_frank.ld _ld)
set(_text_in "    .text : {
        __logical_binary_start = .;")
string(FIND "${_ld}" "${_text_in}" _at)
if(_at LESS 0)
    message(FATAL_ERROR "frank-ecat: ld/memmap_frank.ld's .text is not where it was")
endif()
# the LUT's window (frank_ram_first.ld) starts on 64 KB: before .ram_hot, or the
# gap between them is lost
string(REPLACE "INCLUDE \"frank_ram_first.ld\"" "" _ld "${_ld}")
string(REPLACE "${_text_in}" "    INCLUDE \"frank_ram_first.ld\"
    .ram_hot : AT(ORIGIN(FLASH) + ${ECAT_HOT_FLASH}) {
        . = ALIGN(4);
        __ram_hot_start__ = .;
        INCLUDE ecat_hot.ld
        . = ALIGN(4);
        __ram_hot_end__ = .;
    } > RAM
    __ram_hot_source__ = LOADADDR(.ram_hot);
    ASSERT(__ram_hot_end__ - __ram_hot_start__ <= 256k, \"frank-ecat: the hot functions outgrew their flash\")

${_text_in}" _ld "${_ld}")
string(REPLACE "PROVIDE(__frank_flash_reserve = LENGTH(FLASH));" "__frank_flash_reserve = ${ECAT_HOT_FLASH};" _ld "${_ld}")
# the RAM vector table after .ram_hot needs an alignment of its own
string(REPLACE "    .ram_vector_table (NOLOAD): {
" "    .ram_vector_table (NOLOAD): {
        . = ALIGN(512);
" _ld "${_ld}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/memmap_ecat.ld "${_ld}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FRANK_SDK_DIR}/ld/memmap_frank.ld)

# ---------------------------------------------------------------------
# The firmware, one per family of machines
# ---------------------------------------------------------------------
# The host console build (ecat3, ENABLE_HEADLESS) flattens the .ext machines
set(ECAT_HOST_HEADLESS "${CMAKE_CURRENT_SOURCE_DIR}/build-host/eCat3-headless" CACHE FILEPATH
    "eCat3-headless of the host, for --print-config")

if(FRANK_VIDEO_OUT STREQUAL "vga")
    set(ECAT_MAX_W 800)
else()
    set(ECAT_MAX_W 1024)
endif()

foreach(_f host/usbh.c common/tusb_fifo.c)
    set_source_files_properties(${FRANK_SDK_DIR}/drivers/input/tinyusb/src/${_f} PROPERTIES
        COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/platform/usb_sram.h")
endforeach()
set_source_files_properties(${PICO_SDK_PATH}/src/common/pico_time/time.c PROPERTIES
    COMPILE_OPTIONS "-DECAT_FOR_TIME_C;-include;${CMAKE_CURRENT_SOURCE_DIR}/platform/usb_sram.h")

# the aperture grille: HSTX's line builder, for 1.5 KB
if(FRANK_VIDEO_OUT STREQUAL "vga" OR FRANK_HDMI_BACKEND STREQUAL "pio")
    set(ECAT_GRILLE 0)
else()
    set(ECAT_GRILLE 1)
endif()
if(FRANK_VIDEO_OUT STREQUAL "hdmi" AND FRANK_HDMI_BACKEND STREQUAL "pio")
    set(ECAT_VIDEO_PIO 1)
else()
    set(ECAT_VIDEO_PIO 0)
endif()

# ecat_add_firmware(<family> SURFACE <w> <h> MACHINES <cfg|ext>...)
# SURFACE: the largest picture of the family's displays (static SRAM: the line
# IRQ reads it, and cannot read 800 dots a line out of the PSRAM in time)
function(ecat_add_firmware family)
    cmake_parse_arguments(F "" "" "MACHINES;SURFACE" ${ARGN})
    list(GET F_SURFACE 0 surface_w)
    list(GET F_SURFACE 1 surface_h)
    set(target frank-ecat-${family})
    set(vfs_dir ${CMAKE_CURRENT_BINARY_DIR}/vfs-${family})
    set(machine_files)
    foreach(m ${F_MACHINES})
        list(APPEND machine_files ${CMAKE_CURRENT_SOURCE_DIR}/ecat3/deploy/computers/${m})
    endforeach()
    add_custom_command(
        OUTPUT ${vfs_dir}/vfs_data.S ${vfs_dir}/vfs_table.c
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_vfs.py
                --deploy ${CMAKE_CURRENT_SOURCE_DIR}/ecat3/deploy
                --headless ${ECAT_HOST_HEADLESS}
                --overrides ${CMAKE_CURRENT_SOURCE_DIR}/platform/machine_overrides.txt
                --out-dir ${vfs_dir} ${F_MACHINES}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_vfs.py ${machine_files}
                ${CMAKE_CURRENT_SOURCE_DIR}/platform/machine_overrides.txt
        COMMENT "Packing the ${family} machines into the flash VFS")
    add_executable(${target}
        platform/ecat_main.cpp platform/ecat_machine.cpp platform/ecat_video.c
        platform/ecat_mem.c platform/ecat_menu.c platform/ecat_settings.c
        platform/ui_hal_pico.c platform/frank_keys.cpp platform/frank_fs.c
        platform/ecat_atomic.c platform/ram_hot.c platform/usb_quiet.c
        ui/gfx.c ui/palette.c ui/fonts.c ui/pixfont.c ui/theme.c ui/ui_core.c
        ui/fileinfo.c ui/browser_view.c ui/browser.c ui/settings_ui.c
        ui/ingame.c ui/models.c ui/wire.c ui/welcome.c
        ${vfs_dir}/vfs_data.S
        ${vfs_dir}/vfs_table.c)
    # read by the line IRQ: no loops turned into calls of flash's memcpy
    set_source_files_properties(platform/ecat_video.c PROPERTIES COMPILE_OPTIONS "-O3;-fno-tree-loop-distribute-patterns")
    target_include_directories(${target} PRIVATE platform ui ui/fonts)
    target_compile_definitions(${target} PRIVATE
        ECAT_FAMILY="${family}" ECAT_FAMILY_${family}=1
        ECAT_VERSION="${FRANK_ECAT_VERSION}" ECAT_BOARD_ID="${FRANK_BOARD}"
        ECAT_VIDEO_PIO=${ECAT_VIDEO_PIO}
        ECAT_SURFACE_W=${surface_w} ECAT_SURFACE_H=${surface_h}
        FRANK_VIDEO_MAX_W=${ECAT_MAX_W} FRANK_VIDEO_GRILLE=${ECAT_GRILLE}
        ECAT_AUDIO_RATE=32000
        PICO_USE_STACK_GUARDS=1 PICO_MALLOC_PANIC=0)
    target_link_libraries(${target} ecat_core
        frank_video frank_audio frank_storage frank_input
        pico_stdlib pico_multicore hardware_dma hardware_clocks)
    # The family's own hot functions (tools/hot_sections.py, from the core's objects)
    set(hot_dir ${CMAKE_CURRENT_BINARY_DIR}/hot-${family})
    file(MAKE_DIRECTORY ${hot_dir})
    if(NOT EXISTS ${hot_dir}/ecat_hot.ld)
        file(WRITE ${hot_dir}/ecat_hot.ld "/* no hot functions */\n")
    endif()
    add_custom_command(
        OUTPUT ${hot_dir}/ecat_hot.stamp
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/hot_sections.py --family ${family}
                ${CMAKE_CURRENT_SOURCE_DIR}/platform/hot_functions.txt
                ${hot_dir}/ecat_hot.ld ${CMAKE_NM} $<TARGET_OBJECTS:ecat_core>
        COMMAND ${CMAKE_COMMAND} -E touch ${hot_dir}/ecat_hot.stamp
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/platform/hot_functions.txt
                ${CMAKE_CURRENT_SOURCE_DIR}/tools/hot_sections.py ecat_core $<TARGET_OBJECTS:ecat_core>
        COMMAND_EXPAND_LISTS
        COMMENT "Listing the ${family} hot functions for SRAM")
    add_custom_target(ecat_hot_${family} DEPENDS ${hot_dir}/ecat_hot.stamp)
    frank_firmware(${target})
    pico_set_linker_script(${target} ${CMAKE_CURRENT_BINARY_DIR}/memmap_ecat.ld)
    target_link_options(${target} PRIVATE -L${hot_dir} -Wl,--no-enum-size-warning
        -Wl,--wrap=__atomic_load_8 -Wl,--wrap=__atomic_store_8 -Wl,--wrap=tuh_task_ext)
    add_dependencies(${target} ecat_hot_${family})
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${hot_dir}/ecat_hot.stamp)
endfunction()

ecat_add_firmware(rk86 SURFACE 480 300 MACHINES
    radio-86rk/Radio-86rk.cfg
    radio-86rk/Spektr001.ext
    mikrosha/Mikrosha.cfg
    apogey/Apogey.cfg)

ecat_add_firmware(agat SURFACE 512 256 MACHINES
    agat/Agat-7.cfg
    agat/Agat-7-840.cfg
    agat/Agat-7-840-pp.ext
    agat/Agat-7-max.ext
    agat/Agat-9.cfg
    agat/Agat-9-pp.ext
    agat/Agat-9-yazs.ext)

ecat_add_firmware(dvk SURFACE 800 286 MACHINES
    dvk/DVK-1.cfg
    dvk/DVK-2.cfg
    dvk/DVK-3.cfg
    dvk/DVK-4.cfg)

ecat_add_firmware(orion SURFACE 384 256 MACHINES
    orion-128/Orion-128-m1.cfg
    orion-128/Orion-128-m3.ext
    orion-128/Orion-128-Z80.cfg)

ecat_add_firmware(irisha SURFACE 640 240 MACHINES
    irisha/Irisha-gmd70.cfg
    irisha/Irisha-kngmd.cfg
    irisha/Dialog.cfg
    irisha/Kaspiy.cfg)

ecat_add_firmware(unior SURFACE 480 300 MACHINES
    unior/Unior.cfg
    unior/Argo.cfg)

ecat_add_firmware(pravetz SURFACE 560 224 MACHINES
    pravetz/Pravetz-82.cfg
    pravetz/Pravetz-8M.ext
    pravetz/Pravetz-8A.cfg
    pravetz/Pravetz-8A-full.ext
    pravetz/Pravetz-8C.cfg
    pravetz/Pravetz-8D.cfg)

ecat_add_firmware(bk SURFACE 512 256 MACHINES
    bk/BK-0010.cfg
    bk/BK-0010-01.cfg
    bk/BK-0010-01-fdd.ext
    bk/BK-0010-01-a16m.ext
    bk/BK-0010-01-smk512.ext
    bk/BK-0011M.cfg
    bk/BK-0011M-fdd.ext
    bk/BK-0011M-a16m.ext
    bk/BK-0011M-smk512.ext
    bk/BK-0011M-mstd.ext)

ecat_add_firmware(uknc SURFACE 640 288 MACHINES
    uknc/UKNC.cfg
    uknc/UKNC-031.ext
    uknc/UKNC-basic.ext)

ecat_add_firmware(e85 SURFACE 1024 256 MACHINES
    e85/MS0585.cfg
    e85/MS0585-1702.ext
    e85/MS0585-NMD.ext)

ecat_add_firmware(poisk SURFACE 640 200 MACHINES
    poisk/Poisk-1.cfg
    poisk/Poisk-1-128k.ext
    poisk/Poisk-1-cart-ram.ext
    poisk/Poisk-1-fdd302.ext)
