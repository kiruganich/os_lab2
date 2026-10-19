cmake_minimum_required(VERSION 3.16)

# The component name is the directory name (as in the course base code).
get_filename_component(COMPONENT_NAME ${CMAKE_CURRENT_SOURCE_DIR} NAME)
project(${COMPONENT_NAME} C)

add_library(${COMPONENT_NAME} STATIC common.c)

# The parent directory is the include root, so both programs write
# #include "common/common.h".
target_include_directories(${COMPONENT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
