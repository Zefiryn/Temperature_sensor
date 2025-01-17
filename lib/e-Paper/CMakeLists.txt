# Find all source files in a single current directory
# Save the name to DIR_ePaper_SRCS
aux_source_directory(. DIR_ePaper_SRCS)

include_directories(../Config)
include_directories(../Fonts)
include_directories(../Gui)
include_directories(../Sensor)

# Generate the link library
add_library(ePaper ${DIR_ePaper_SRCS})
target_link_libraries(ePaper PUBLIC Config Fonts GUI Sensor)