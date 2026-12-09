# Hand-written RTE support code in C, linked into every program that uses a
# generated RTE. PUBLIC include directory: anything linking it finds Rte.h,
# Std_Types.h and Rte_Queue.h.
add_library(rte_runtime STATIC Rte_Queue.c)
target_include_directories(rte_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(rte_runtime PRIVATE -Wall -Wextra)
set_target_properties(rte_runtime PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
)
