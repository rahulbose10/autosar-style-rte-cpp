add_library(rte_codegen STATIC
  name_mangler.cpp
  code_writer.cpp
  rte_generator.cpp
)
target_link_libraries(rte_codegen PUBLIC rte_model)
target_compile_options(rte_codegen PRIVATE -Wall -Wextra)
