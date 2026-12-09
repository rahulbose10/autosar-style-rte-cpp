// The generated engine RTE on the OS, as a test: Alarm_10ms activates
// Task_10ms every 10 ticks, and nothing is lost.

#include <gtest/gtest.h>

#include "os/rte_glue.h"

using namespace rte::os;

TEST(EngineSystem, TaskRunsOnEveryAlarm) {
    Os& os = start_generated_system(nullptr);
    os.run_until(30);
    EXPECT_EQ(os.completed(TaskRef{0}), 3u);  // ticks 0, 10 and 20
    EXPECT_EQ(os.lost_activations(TaskRef{0}), 0u);
}
