#pragma once

#include <map>
#include <string>

#include "parser/xml_file.h"

namespace rte::parser {

// One element that has a SHORT-NAME: where it is and what kind it is.
struct Definition {
    pugi::xml_node node;
    std::string tag;  // the element name, for example "P-PORT-PROTOTYPE"
};

// Every defined element, keyed by its AUTOSAR path. std::map keeps the paths
// sorted, so printing the index always gives the same order.
using PathIndex = std::map<std::string, Definition>;

// Pass 1: walks the whole file and gives every element with a SHORT-NAME the
// path made of its ancestors' short names, for example
// /SwComponentTypes/EngineSensor/SpeedOut.
// Throws ParseError if the root is not AUTOSAR, a SHORT-NAME is empty, or
// two elements end up with the same path.
PathIndex index_paths(const XmlFile& file);

}  // namespace rte::parser
