#pragma once

#include <iosfwd>
#include <string>

#include "model/metamodel.h"

namespace rte::model {

// Writes the whole model as plain text, one object per line, indented by
// ownership. References are printed as ids, not names, so the dump still
// works on a broken model: a missing runnable prints as "runnable 99"
// instead of crashing a name lookup. Same model in, same text out, so
// tests can compare dumps.
void dump_model(const SystemModel& model, std::ostream& out);

// Same as dump_model, but returns the text. Handy in tests.
std::string dump_model_to_string(const SystemModel& model);

}  // namespace rte::model
