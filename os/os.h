#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <variant>
#include <vector>

namespace rte::os {

// Which task or resource a step refers to: an index into OsConfig's lists.
// Two separate types, so a resource can never be passed where a task belongs.
struct TaskRef {
    std::size_t index = 0;
};
struct ResourceRef {
    std::size_t index = 0;
};

// The steps a task body is made of. Work is the only step that takes time,
// one tick per unit. Every other step is instantaneous. Preemption happens
// between ticks and between steps, never inside a step.
struct Work {
    std::uint32_t ticks = 0;
};
struct GetResource {
    ResourceRef resource;
};
struct ReleaseResource {
    ResourceRef resource;
};
struct WaitEvent {  // extended tasks only
    std::uint32_t mask = 0;
};
struct ClearEvent {  // extended tasks only
    std::uint32_t mask = 0;
};
struct SetEvent {
    TaskRef task;
    std::uint32_t mask = 0;
};
struct ActivateTask {
    TaskRef task;
};
struct Call {  // a plain function call, later a runnable
    std::function<void()> function;
};

using Step = std::variant<Work, GetResource, ReleaseResource, WaitEvent, ClearEvent, SetEvent,
                          ActivateTask, Call>;

enum class TaskType {
    Basic,     // runs to the end, cannot wait
    Extended,  // can wait for events
};

struct TaskConfig {
    std::string name;
    std::uint32_t priority = 0;  // higher number = higher priority, as in OSEK
    TaskType type = TaskType::Basic;
    std::vector<Step> body;
};

// Activates its task first at tick `offset`, then every `cycle` ticks.
// cycle 0 means once.
struct AlarmConfig {
    std::string name;
    TaskRef task;
    std::uint32_t offset = 0;
    std::uint32_t cycle = 0;
};

struct ResourceConfig {
    std::string name;
};

struct OsConfig {
    std::vector<TaskConfig> tasks;
    std::vector<AlarmConfig> alarms;
    std::vector<ResourceConfig> resources;
    // true: OSEK immediate priority ceiling. false: a plain lock, where a task
    // that finds the resource taken waits for it. false exists only for the
    // priority inversion experiment.
    bool priority_ceiling = true;
    // Called with every trace line as it is written, for live output. Optional.
    std::function<void(const std::string&)> trace_sink;
};

// How preemption is produced. Printed with every trace.
const char* preemption_model();

class Os {
public:
    // Checks the configuration and works out each resource's ceiling.
    // Throws std::invalid_argument on a bad configuration.
    explicit Os(OsConfig config);

    // StartOS: alarms count from tick 0 and the scheduler runs every tick up
    // to end_tick. Calling it again continues from where it stopped.
    void run_until(std::uint32_t end_tick);

    // ActivateTask, for code running inside a task, such as a generated
    // Rte_Write activating the task of a DataReceivedEvent.
    void activate_task(TaskRef task);

    std::uint32_t now() const { return now_; }
    const std::vector<std::string>& trace() const { return trace_; }

    std::uint32_t ceiling(ResourceRef resource) const;
    std::uint32_t completed(TaskRef task) const;         // how many times it terminated
    std::uint32_t lost_activations(TaskRef task) const;  // activations while still active
    std::uint32_t last_response(TaskRef task) const;     // ticks from activation to termination

private:
    static constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

    enum class State {
        Suspended,  // not activated
        Ready,      // wants the CPU; the running task is also Ready
        Waiting,    // extended task waiting for an event
        Blocked,    // waiting for a taken resource (plain-lock experiment only)
    };

    struct Task {
        TaskConfig config;
        State state = State::Suspended;
        std::size_t pc = 0;             // index of the next step in the body
        std::uint32_t work_left = 0;    // ticks left in the current Work step
        bool work_loaded = false;
        bool started = false;           // has run since its last activation
        std::uint64_t ready_order = 0;  // first come, first served among equal priorities
        std::uint32_t events = 0;
        std::uint32_t wait_mask = 0;
        std::size_t waiting_for = 0;    // resource, when Blocked
        std::vector<std::size_t> held;  // resources it holds, in the order taken
        std::uint32_t activated_at = 0;
        std::uint32_t completed = 0;
        std::uint32_t lost = 0;
        std::uint32_t last_response = 0;
    };

    void fire_alarms();
    void activate(std::size_t task);
    std::uint32_t effective_priority(std::size_t task) const;
    std::size_t pick() const;
    void dispatch();
    void run_steps();
    void execute(std::size_t task, const Step& step);
    void release(std::size_t task, std::size_t resource);
    void terminate(std::size_t task);
    void log(const std::string& text);

    std::vector<Task> tasks_;
    std::vector<AlarmConfig> alarms_;
    std::vector<ResourceConfig> resources_;
    std::vector<std::uint32_t> ceilings_;
    std::vector<std::size_t> holders_;  // which task holds each resource, or kNone
    bool priority_ceiling_;
    std::function<void(const std::string&)> trace_sink_;
    std::size_t current_ = kNone;       // the running task
    std::uint32_t now_ = 0;
    std::uint64_t next_order_ = 0;
    std::vector<std::string> trace_;
};

}  // namespace rte::os
