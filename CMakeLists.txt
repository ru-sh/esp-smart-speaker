# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

# Set custom partition table
set(PARTITION_CSV_PATH ${CMAKE_SOURCE_DIR}/partitions.csv)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# "Trim" the build. Include the minimal set of components, main, and anything it depends on.
idf_build_set_property(MINIMAL_BUILD ON)

project(esp-smart-speaker)

# Create SPIFFS partition image from the spiffs directory
spiffs_create_partition_image(storage spiffs FLASH_IN_PROJECT)
