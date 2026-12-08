#pragma once

#include <string>

#include "model/metamodel.h"

namespace rte::parser {

// Reads an ARXML file and its project mapping file into one SystemModel.
// The mapping file's system= attribute names the composition to read.
// Paths in the mapping file must exist in the ARXML; tasks are referred to
// by name. Throws ParseError with file and line on any problem.
model::SystemModel load_system(const std::string& arxml_path,
                               const std::string& mapping_path);


// The mapping file that goes with an ARXML file when none is given:
// examples/engine.arxml -> examples/engine_mapping.xml
std::string default_mapping_path(const std::string& arxml_path);

}  // namespace rte::parser
