#pragma once

#include <string>
#include <vector>

#include "model/metamodel.h"

namespace rte::validation {

enum class Severity { Warning, Error };

// One finding. Rule ids V1 to V9 are listed in docs/validator_rules.md.
struct Diagnostic {
    Severity severity = Severity::Error;
    std::string rule;     // for example "V3"
    std::string path;     // where in the model, for example "EngineMonitor.SpeedIn"
    std::string message;  // what is wrong, with the actual values
    std::string hint;     // one line: how to fix it
};

struct Options {
    // An unconnected R-port is a warning, which is AUTOSAR's default
    // behaviour. strict makes it an error, like AUTOSAR's optional strict check.
    bool strict = false;
};

// Checks the model against rules V1 to V9 and returns every finding, in rule
// order. Never stops early and never changes the model. Assumes references
// resolve (the parser guarantees that); a dangling id is skipped, not reported.
std::vector<Diagnostic> validate(const model::SystemModel& model, const Options& options = {});

// "error V1 Wire: message" plus a second line "  hint: ...".
std::string format(const Diagnostic& diagnostic);

bool has_errors(const std::vector<Diagnostic>& diagnostics);

}  // namespace rte::validation
