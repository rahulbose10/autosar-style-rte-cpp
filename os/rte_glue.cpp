#include "os/rte_glue.h"

#include <memory>
#include <utility>

#include "Rte_OsConfig.h"

namespace rte::os {
namespace {

// The one OS a generated system runs on. Rte_ActivateTask is called from
// generated C code, which has no other way to reach it.
std::unique_ptr<Os> g_os;

}  // namespace

OsConfig config_from_generated_rte() {
    OsConfig config;
    for (uint32 i = 0; i < Rte_TaskCount; ++i) {
        const Rte_TaskConfigType& t = Rte_TaskConfig[i];
        config.tasks.push_back({t.name, t.priority,
                                t.extended != FALSE ? TaskType::Extended : TaskType::Basic,
                                {Call{t.body}}});
    }
    for (uint32 i = 0; i < Rte_AlarmCount; ++i) {
        const Rte_AlarmConfigType& a = Rte_AlarmConfig[i];
        config.alarms.push_back({a.name, TaskRef{a.task}, a.offset_ms, a.cycle_ms});
    }
    return config;
}

Os& start_generated_system(std::function<void(const std::string&)> trace_sink) {
    OsConfig config = config_from_generated_rte();
    config.trace_sink = std::move(trace_sink);
    g_os = std::make_unique<Os>(std::move(config));
    Rte_Start();
    return *g_os;
}

}  // namespace rte::os

// Declared in Rte_OsConfig.h inside extern "C", so generated C code can call it.
void Rte_ActivateTask(uint32 task) {
    if (rte::os::g_os) {
        rte::os::g_os->activate_task(rte::os::TaskRef{task});
    }
}
