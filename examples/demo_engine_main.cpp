// Engine demo: the generated RTE running on the OS. Alarms activate the
// generated task bodies, which call the runnables in mapping order.
// Usage: demo_engine [TICKS]   (default 30)
// Prints the trace lines where a task starts, is preempted or loses an
// activation, live, between the lines the runnables print themselves.

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

#include "os/rte_glue.h"

int main(int argc, char** argv) {
    const std::uint32_t ticks =
        argc > 1 ? static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 30u;

    std::cout << "preemption: " << rte::os::preemption_model() << "\n";
    rte::os::Os& os = rte::os::start_generated_system([](const std::string& line) {
        if (line.find(" starts") != std::string::npos || line.find(" preempts ") != std::string::npos ||
            line.find(" lost") != std::string::npos) {
            std::cout << line << "\n";
        }
    });
    os.run_until(ticks);
    return 0;
}
