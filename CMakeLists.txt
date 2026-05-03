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
set(sdkVersion 2.1.0)
set(toolchainVersion 13_3_Rel1)
set(picotoolVersion 2.1.0)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2 CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)
include(pico_extras_import.cmake)

project(Fen C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# add a compilation subdirectory
add_subdirectory(lib/Config)
add_subdirectory(lib/Fonts)
add_subdirectory(lib/GUI)
add_subdirectory(lib/Sensor)
add_subdirectory(lib/e-Paper)
add_subdirectory(lib/RTC)
add_subdirectory(lib/AT24C)

# add a header directory
include_directories(./lib/Config)
include_directories(./lib/GUI)
include_directories(./lib/Fonts)
include_directories(./lib/Sensor)
include_directories(./lib/e-Paper)
include_directories(./lib/RTC)
include_directories(./lib/AT24C)

# Add executable. Default name is the project name, version 0.1

add_executable(Fen Fen.c)

pico_set_program_name(Fen "Fen")
pico_set_program_version(Fen "0.1")

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(Fen 0)
pico_enable_stdio_usb(Fen 1)

# Add the standard library to the build
target_link_libraries(Fen
        pico_stdlib
        pico_multicore
        hardware_sleep
)

# Add the standard include files to the build
target_include_directories(Fen PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}
  ${CMAKE_CURRENT_LIST_DIR}/.. # for our common lwipopts or any other standard includes, if required
)

# Add any user requested libraries
target_link_libraries(Fen 
        hardware_spi
        hardware_adc
        hardware_sleep
        ePaper
		GUI
		Fonts
        Sensor
		Config
        RTC
        AT24C
        )

pico_add_extra_outputs(Fen)

