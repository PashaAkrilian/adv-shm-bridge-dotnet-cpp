cmake_minimum_required(VERSION 3.16)
project(shm_bridge LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(shm_bridge SHARED
	src/shm_ring_buffer.cpp
)
target_include_directories(shm_bridge PUBLIC 
	include
	${CMAKE_CURRENT_SOURCE_DIR}/../contracts
)
target_compile_options(shm_bridge PRIVATE -O2 -Wall -Wextra)

add_executable(shm_daemon
	src/daemon_main.cpp
)
target_link_libraries(shm_daemon PRIVATE shm_bridge pthread rt)
