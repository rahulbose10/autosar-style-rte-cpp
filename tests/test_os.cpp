#include <gtest/gtest.h>

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "os/os.h"

using namespace rte::os;

namespace {

using Lines = std::vector<std::string>;

void print_trace(const Os& os) {
    std::cout << "preemption: " << preemption_model() << "\n";
    for (const std::string& line : os.trace()) {
        std::cout << "  " << line << "\n";
    }
}

// The inversion scenario. Task 0 Low takes R for 3 ticks. Task 1 Medium only
// works. Task 2 High needs R. High and Medium arrive at tick 1, while Low
// holds R.
OsConfig inversion_config(std::uint32_t medium_work, bool ceiling) {
    OsConfig c;
    c.priority_ceiling = ceiling;
    c.resources.push_back({"R"});
    c.tasks.push_back({"Low", 1, TaskType::Basic,
                       {GetResource{ResourceRef{0}}, Work{3}, ReleaseResource{ResourceRef{0}}, Work{1}}});
    c.tasks.push_back({"Medium", 2, TaskType::Basic, {Work{medium_work}}});
    c.tasks.push_back({"High", 3, TaskType::Basic,
                       {GetResource{ResourceRef{0}}, Work{1}, ReleaseResource{ResourceRef{0}}}});
    c.alarms.push_back({"StartLow", TaskRef{0}, 0, 0});
    c.alarms.push_back({"StartHigh", TaskRef{2}, 1, 0});
    c.alarms.push_back({"StartMedium", TaskRef{1}, 1, 0});
    return c;
}

// How long High was kept waiting: activation to termination, minus its own
// one tick of work. No task has a higher priority, so the rest is blocking.
std::uint32_t high_blocking(std::uint32_t medium_work, bool ceiling) {
    Os os(inversion_config(medium_work, ceiling));
    os.run_until(40);
    EXPECT_EQ(os.completed(TaskRef{2}), 1u);
    return os.last_response(TaskRef{2}) - 1;
}

}  // namespace

TEST(Os, ThreeTasksPreemptInPriorityOrder) {
    OsConfig c;
    c.tasks.push_back({"Low", 1, TaskType::Basic, {Work{4}}});
    c.tasks.push_back({"Mid", 2, TaskType::Basic, {Work{2}}});
    c.tasks.push_back({"High", 3, TaskType::Basic, {Work{1}}});
    c.alarms.push_back({"StartLow", TaskRef{0}, 0, 0});
    c.alarms.push_back({"StartMid", TaskRef{1}, 1, 0});
    c.alarms.push_back({"StartHigh", TaskRef{2}, 2, 0});

    Os os(std::move(c));
    os.run_until(10);
    print_trace(os);

    EXPECT_EQ(os.trace(), (Lines{
                              "0 Low activated",
                              "0 Low starts",
                              "1 Mid activated",
                              "1 Mid preempts Low",
                              "2 High activated",
                              "2 High preempts Mid",
                              "3 High terminates",
                              "3 Mid resumes",
                              "4 Mid terminates",
                              "4 Low resumes",
                              "7 Low terminates",
                          }));
}

TEST(Os, PriorityCeilingBoundsBlocking) {
    const Os probe(inversion_config(0, true));
    EXPECT_EQ(probe.ceiling(ResourceRef{0}), 3u);  // the highest priority of any task using R

    const std::uint32_t longest_critical_section = 3;  // Low holds R for 3 ticks
    std::cout << "preemption: " << preemption_model() << "\n";
    std::cout << "medium work, High blocked without ceiling, High blocked with ceiling\n";
    for (std::uint32_t medium : {0u, 2u, 4u, 8u}) {
        const std::uint32_t off = high_blocking(medium, false);
        const std::uint32_t on = high_blocking(medium, true);
        std::cout << "  " << medium << ", " << off << ", " << on << "\n";
        EXPECT_EQ(off, medium + 2) << "without the ceiling, blocking grows with the medium work";
        EXPECT_LE(on, longest_critical_section)
            << "with the ceiling, blocking stays within the critical section";
    }
}

TEST(Os, ExtendedTaskWaitsForEvent) {
    int calls = 0;
    OsConfig c;
    c.tasks.push_back({"Waiter", 2, TaskType::Extended,
                       {WaitEvent{1}, ClearEvent{1}, Call{[&calls] { ++calls; }}}});
    c.tasks.push_back({"Setter", 1, TaskType::Basic, {Work{2}, SetEvent{TaskRef{0}, 1}, Work{1}}});
    c.alarms.push_back({"StartWaiter", TaskRef{0}, 0, 0});
    c.alarms.push_back({"StartSetter", TaskRef{1}, 0, 0});

    Os os(std::move(c));
    os.run_until(5);
    print_trace(os);

    EXPECT_EQ(calls, 1);
    EXPECT_EQ(os.trace(), (Lines{
                              "0 Waiter activated",
                              "0 Setter activated",
                              "0 Waiter starts",
                              "0 Waiter waits for event mask 1",
                              "0 Setter starts",
                              "2 Waiter gets event mask 1",
                              "2 Waiter preempts Setter",
                              "2 Waiter terminates",
                              "2 Setter resumes",
                              "3 Setter terminates",
                          }));
}

TEST(Os, PeriodicAlarmActivatesEveryCycle) {
    OsConfig c;
    c.tasks.push_back({"Periodic", 1, TaskType::Basic, {Work{1}}});
    c.alarms.push_back({"Every5", TaskRef{0}, 0, 5});

    Os os(std::move(c));
    os.run_until(12);
    EXPECT_EQ(os.completed(TaskRef{0}), 3u);  // activated at 0, 5 and 10
    EXPECT_EQ(os.lost_activations(TaskRef{0}), 0u);
}

TEST(Os, ActivationWhileActiveIsLost) {
    OsConfig c;
    c.tasks.push_back({"Slow", 1, TaskType::Basic, {Work{3}}});
    c.alarms.push_back({"Every2", TaskRef{0}, 0, 2});

    Os os(std::move(c));
    os.run_until(6);
    EXPECT_EQ(os.lost_activations(TaskRef{0}), 1u);  // tick 2 arrives while it still runs
    EXPECT_EQ(os.completed(TaskRef{0}), 1u);
}

TEST(Os, BasicTaskCannotWaitForEvents) {
    OsConfig c;
    c.tasks.push_back({"Basic", 1, TaskType::Basic, {WaitEvent{1}}});
    EXPECT_THROW(Os{std::move(c)}, std::invalid_argument);
}
