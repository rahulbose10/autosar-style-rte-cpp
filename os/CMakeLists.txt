add_library(rte_os STATIC os.cpp)
# Code includes "os/os.h", so the repo root is on the include path.
target_include_directories(rte_os PUBLIC ${PROJECT_SOURCE_DIR})
target_compile_options(rte_os PRIVATE -Wall -Wextra)
