cmake_minimum_required(VERSION 3.16)
project(autosar_style_rte LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        v1.14.0
)
FetchContent_MakeAvailable(googletest)

enable_testing()
find_package(pugixml REQUIRED)

add_subdirectory(model)
add_subdirectory(parser)
add_subdirectory(generator)
add_subdirectory(rte)
add_subdirectory(os)
add_subdirectory(tools)
add_subdirectory(examples)
add_subdirectory(tests)
