cmake_minimum_required(VERSION 3.28)

project(network-basics LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)

add_subdirectory(server-tcp-plain-c)
add_subdirectory(client-tcp-nonblocking)

