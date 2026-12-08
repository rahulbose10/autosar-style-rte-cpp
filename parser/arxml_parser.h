#pragma once

#include <map>
#include <string>

#include "model/metamodel.h"

namespace rte::parser {

// The ids the parser gave to ARXML elements that the mapping file refers
// to, keyed by AUTOSAR path. The mapping reader uses these to turn paths in
// the mapping file into ids.
struct IdTables {
    std::map<std::string, model::ComponentTypeId> components;
    std::map<std::string, model::EventId> events;
    std::map<std::string, model::ExclusiveAreaId> exclusive_areas;
};

struct ArxmlModel {
    model::SystemModel model;  // mapping still empty
    IdTables ids;
};

// Reads an ARXML file. system_path names the COMPOSITION-SW-COMPONENT-TYPE
// that is the system, for example /SwComponentTypes/Engine.
// Ids are numbered per kind, in the order elements appear in the file.
// Throws ParseError with file and line on any problem.
ArxmlModel read_arxml(const std::string& file_path, const std::string& system_path);

}  // namespace rte::parser
