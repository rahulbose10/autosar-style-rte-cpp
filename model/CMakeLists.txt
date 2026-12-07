add_library(rte_model STATIC model_dump.cpp)

# Code includes "model/metamodel.h", so the repo root must be on the
# include path, for this library and for everything that links to it.
target_include_directories(rte_model PUBLIC ${PROJECT_SOURCE_DIR})

target_compile_options(rte_model PRIVATE -Wall -Wextra)
