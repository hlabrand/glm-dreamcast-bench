cmake_minimum_required(VERSION 3.14)
project(glm_dc_pvr_smoke LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(glm 1.1.0 CONFIG REQUIRED)

add_executable(smoke-cmake-header-only main.cpp)
target_compile_options(smoke-cmake-header-only PRIVATE -Wall -Wextra -Werror)
target_link_libraries(smoke-cmake-header-only PRIVATE glm::glm-header-only)

add_executable(smoke-cmake-static main.cpp)
target_compile_options(smoke-cmake-static PRIVATE -Wall -Wextra -Werror)
target_link_libraries(smoke-cmake-static PRIVATE glm::glm)
