cmake_minimum_required(VERSION 3.20)
project(potad_kbd CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(potad-kbd potad-kbd.cpp)
target_compile_options(potad-kbd PRIVATE -Wall -Wextra -O2)
install(TARGETS potad-kbd DESTINATION sbin)
