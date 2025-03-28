# Find all source files in a single current directory
# Save the name to DIR_AT24C_SRCS
aux_source_directory(. DIR_AT24C_SRCS)

include_directories(../Config)

# Generate the link library
add_library(AT24C ${DIR_AT24C_SRCS})
target_link_libraries(AT24C PUBLIC pico_stdlib hardware_i2c hardware_gpio pico_binary_info Config)