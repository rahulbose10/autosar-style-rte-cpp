add_library(rte_parser STATIC
  xml_file.cpp
  arxml_index.cpp
  arxml_parser.cpp
  mapping_reader.cpp
)

# PUBLIC: code that uses the parser also needs the model types, and the
# parser headers include pugixml.hpp.
target_link_libraries(rte_parser PUBLIC rte_model pugixml::pugixml)

target_compile_options(rte_parser PRIVATE -Wall -Wextra)
