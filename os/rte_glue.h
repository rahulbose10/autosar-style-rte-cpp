#pragma once

#include <functional>
#include <string>

#include "os/os.h"

namespace rte::os {

// Turns the task and alarm tables of a generated RTE into an OsConfig: one
// task per generated task body, whose body is a single Call step, and one
// alarm per alarm in the mapping.
OsConfig config_from_generated_rte();

// StartOS for a generated system: builds the OS from the generated tables,
// calls Rte_Start so the InitEvent tasks are activated, and returns the OS,
// ready for run_until. trace_sink receives every trace line as it happens;
// pass nullptr for none. The OS lives until the next call, because generated
// code reaches it through Rte_ActivateTask.
Os& start_generated_system(std::function<void(const std::string&)> trace_sink);

}  // namespace rte::os
