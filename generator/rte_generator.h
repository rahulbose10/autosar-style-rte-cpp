#pragma once

#include <stdexcept>
#include <string>
#include <vector>

#include "model/metamodel.h"

namespace rte::generator {

class GenerateError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct GeneratedFile {
    std::string name;     // file name only, for example "Rte.c"
    std::string content;
};

// Generates the RTE for a model that passed the validator: one header
// Rte_<Component>.h per component, and Rte.c with the buffers, queues and API
// functions. source_name only goes into the DO NOT EDIT banner.
// Supported: sender-receiver data (last-is-best and queued) of primitive
// types, and client-server calls as direct calls into the server runnable.
// Anything else throws GenerateError naming what is not supported yet.
std::vector<GeneratedFile> generate(const model::SystemModel& model,
                                    const std::string& source_name);

}  // namespace rte::generator
