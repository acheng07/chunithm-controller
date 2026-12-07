cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2 CACHE STRING "Board type")

# Include the Pico SDK before the project is defined.
include(${CMAKE_CURRENT_LIST_DIR}/pico_sdk_import.cmake)

project(VGA_Animation_Demo LANGUAGES C CXX ASM)

# initialize the sdk
pico_sdk_init()

add_executable(VGA_Animation_Demo)

target_compile_options(VGA_Animation_Demo PRIVATE -O3)


# must match with pio filename and executable name from above
pico_generate_pio_header(VGA_Animation_Demo ${CMAKE_CURRENT_LIST_DIR}/VGA/hsync.pio)
pico_generate_pio_header(VGA_Animation_Demo ${CMAKE_CURRENT_LIST_DIR}/VGA/vsync.pio)
pico_generate_pio_header(VGA_Animation_Demo ${CMAKE_CURRENT_LIST_DIR}/VGA/rgb.pio)

# must match with executable name and source file names
target_sources(VGA_Animation_Demo PRIVATE animation.c VGA/vga16_graphics_v3.c mpr121.c usb_descriptors.c)

# must match with executable name
target_link_libraries(VGA_Animation_Demo
    PRIVATE
        pico_stdlib
        tinyusb_device
        pico_divider
        pico_multicore
        pico_sync
        pico_bootsel_via_double_reset
        hardware_pio
        hardware_dma
        hardware_spi
        hardware_adc
        hardware_irq
        hardware_i2c
        hardware_clocks
        hardware_pll)

target_include_directories(VGA_Animation_Demo PRIVATE ${CMAKE_CURRENT_LIST_DIR})

# printf over UART (Debug Probe) only
pico_enable_stdio_usb(VGA_Animation_Demo 0)
pico_enable_stdio_uart(VGA_Animation_Demo 1)

# must match with executable name
pico_add_extra_outputs(VGA_Animation_Demo)
