# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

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
set(PICO_BOARD pico CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(lights C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Add executable. Default name is the project name, version 0.1

add_executable(lights lights.c audio_input.c audio_analysis.c music_mode.c mode2_flavors.c volume_bar.c addressable.c display_status.c lcd1602_protocol.c lcd1602.c)
target_compile_options(lights PRIVATE -Wall -Wextra)

pico_set_program_name(lights "lights")
pico_set_program_version(lights "0.1")

# Generate PIO header
pico_generate_pio_header(lights ${CMAKE_CURRENT_LIST_DIR}/blink.pio)
pico_generate_pio_header(lights ${CMAKE_CURRENT_LIST_DIR}/addressable.pio)

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(lights 0)
pico_enable_stdio_usb(lights 1)

# Add the standard library to the build
target_link_libraries(lights
        pico_stdlib)

# Add the standard include files to the build
target_include_directories(lights PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
)

# Add any user requested libraries
target_link_libraries(lights 
        hardware_i2c
        hardware_pio
        hardware_timer
        hardware_pwm
        hardware_adc
        hardware_dma
        )

pico_add_extra_outputs(lights)
