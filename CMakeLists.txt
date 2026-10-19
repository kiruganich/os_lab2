cmake_minimum_required(VERSION 3.16)

project(lab2 C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
# _GNU_SOURCE makes pipe2() and O_CLOEXEC visible under strict C17
# (see man 2 pipe2: "_GNU_SOURCE" is required for these declarations).
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -D_GNU_SOURCE")

add_subdirectory(common)
add_subdirectory(os)

# Two programs of the lab: the parent and the child.
add_executable(parent src/parent/main.c)
target_link_libraries(parent PRIVATE os)

add_executable(child src/child/main.c)
target_link_libraries(child PRIVATE os)
