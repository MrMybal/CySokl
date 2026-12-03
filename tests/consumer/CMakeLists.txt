# Out-of-tree consumer of an INSTALLED CySokl package (used by scripts/validate.py):
#   cmake -S tests/consumer -B build/consumer -DCMAKE_PREFIX_PATH=<prefix>
cmake_minimum_required(VERSION 3.24)
project(CySoklConsumer LANGUAGES CXX)

find_package(CySokl 0.3 CONFIG REQUIRED)
if(NOT TARGET CySokl::CySokl)
    message(FATAL_ERROR "CySokl::CySokl target missing from the installed package")
endif()
message(STATUS "Found CySokl ${CySokl_VERSION} at ${CySokl_DIR}")

add_executable(cysokl_consumer main.cpp)
target_link_libraries(cysokl_consumer PRIVATE CySokl::CySokl) # brings C++20 + include dirs
# The installed headers must stay warning-free in demanding consumer projects.
if(MSVC)
    target_compile_options(cysokl_consumer PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(cysokl_consumer PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
endif()
