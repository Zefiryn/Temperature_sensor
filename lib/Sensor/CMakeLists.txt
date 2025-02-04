# Find all source files in a single current directory
# Save the name to DIR_Sensor_SRCS
aux_source_directory(. DIR_Sensor_SRCS)

include_directories(../Config)

# Generate the link library
add_library(Sensor ${DIR_Sensor_SRCS})
target_link_libraries(Sensor PUBLIC pico_stdlib hardware_spi hardware_adc pico_binary_info Config)