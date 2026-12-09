add_library(rte_os STATIC os.cpp)
# Code includes "os/os.h", so the repo root is on the include path.
target_include_directories(rte_os PUBLIC ${PROJECT_SOURCE_DIR})
target_compile_options(rte_os PRIVATE -Wall -Wextra)

# Connects the OS to a generated RTE. The tables it reads are defined in a
# generated Rte.c, so only programs that link one can use it.
add_library(rte_glue STATIC rte_glue.cpp)
target_link_libraries(rte_glue PUBLIC rte_os rte_runtime)
target_compile_options(rte_glue PRIVATE -Wall -Wextra)
