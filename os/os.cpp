#include "os/os.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace rte::os {

const char* preemption_model() {
    return "modelled: virtual ticks, preemption only between ticks and between steps";
}

Os::Os(OsConfig config)
    : priority_ceiling_(config.priority_ceiling), trace_sink_(std::move(config.trace_sink)) {
    const std::size_t task_count = config.tasks.size();
    const std::size_t resource_count = config.resources.size();

    auto check_task = [&](TaskRef t, const std::string& where) {
        if (t.index >= task_count) {
            throw std::invalid_argument(where + ": no task " + std::to_string(t.index));
        }
    };
    auto check_resource = [&](ResourceRef r, const std::string& where) {
        if (r.index >= resource_count) {
            throw std::invalid_argument(where + ": no resource " + std::to_string(r.index));
        }
    };

    // A resource's ceiling is the highest priority of any task that takes it.
    ceilings_.assign(resource_count, 0);
    for (const TaskConfig& t : config.tasks) {
        for (const Step& step : t.body) {
            if (const auto* g = std::get_if<GetResource>(&step)) {
                check_resource(g->resource, t.name);
                ceilings_[g->resource.index] = std::max(ceilings_[g->resource.index], t.priority);
            } else if (const auto* r = std::get_if<ReleaseResource>(&step)) {
                check_resource(r->resource, t.name);
            } else if (const auto* s = std::get_if<SetEvent>(&step)) {
                check_task(s->task, t.name);
            } else if (const auto* a = std::get_if<ActivateTask>(&step)) {
                check_task(a->task, t.name);
            } else if ((std::holds_alternative<WaitEvent>(step) ||
                        std::holds_alternative<ClearEvent>(step)) &&
                       t.type == TaskType::Basic) {
                throw std::invalid_argument(t.name + ": a basic task cannot wait for or clear events");
            }
        }
    }
    for (const AlarmConfig& a : config.alarms) {
        check_task(a.task, "alarm " + a.name);
    }

    for (TaskConfig& t : config.tasks) {
        Task task;
        task.config = std::move(t);
        tasks_.push_back(std::move(task));
    }
    alarms_ = std::move(config.alarms);
    resources_ = std::move(config.resources);
    holders_.assign(resource_count, kNone);
}

std::uint32_t Os::ceiling(ResourceRef resource) const {
    return ceilings_.at(resource.index);
}

std::uint32_t Os::completed(TaskRef task) const {
    return tasks_.at(task.index).completed;
}

std::uint32_t Os::lost_activations(TaskRef task) const {
    return tasks_.at(task.index).lost;
}

std::uint32_t Os::last_response(TaskRef task) const {
    return tasks_.at(task.index).last_response;
}

void Os::log(const std::string& text) {
    trace_.push_back(std::to_string(now_) + " " + text);
    if (trace_sink_) {
        trace_sink_(trace_.back());
    }
}

void Os::run_until(std::uint32_t end_tick) {
    while (now_ < end_tick) {
        fire_alarms();
        dispatch();
        run_steps();

        // The running task now sits on a Work step: it spends this tick on it.
        if (current_ != kNone) {
            Task& t = tasks_[current_];
            --t.work_left;
            if (t.work_left == 0) {
                t.work_loaded = false;
                ++t.pc;
            }
        }
        ++now_;
    }
}

void Os::fire_alarms() {
    for (const AlarmConfig& a : alarms_) {
        if (now_ < a.offset) {
            continue;
        }
        const std::uint32_t since = now_ - a.offset;
        if (since == 0 || (a.cycle != 0 && since % a.cycle == 0)) {
            activate(a.task.index);
        }
    }
}

// OSEK basic tasks allow one activation at a time. An activation that
// arrives while the task is still active is lost and counted.
void Os::activate(std::size_t task) {
    Task& t = tasks_[task];
    if (t.state != State::Suspended) {
        ++t.lost;
        log("activation of " + t.config.name + " lost, it is still active");
        return;
    }
    t.state = State::Ready;
    t.pc = 0;
    t.work_loaded = false;
    t.started = false;
    t.events = 0;
    t.activated_at = now_;
    t.ready_order = next_order_++;
    log(t.config.name + " activated");
}

// With the ceiling protocol, a task holding a resource runs at that
// resource's ceiling. Without it, a task always runs at its own priority.
std::uint32_t Os::effective_priority(std::size_t task) const {
    std::uint32_t p = tasks_[task].config.priority;
    if (priority_ceiling_) {
        for (std::size_t r : tasks_[task].held) {
            p = std::max(p, ceilings_[r]);
        }
    }
    return p;
}

// The highest-priority ready task. At equal priority the running task keeps
// the CPU; otherwise the one that became ready first wins.
std::size_t Os::pick() const {
    std::size_t best = kNone;
    for (std::size_t i = 0; i < tasks_.size(); ++i) {
        if (tasks_[i].state != State::Ready) {
            continue;
        }
        if (best == kNone) {
            best = i;
            continue;
        }
        const std::uint32_t pi = effective_priority(i);
        const std::uint32_t pb = effective_priority(best);
        if (pi > pb) {
            best = i;
        } else if (pi == pb && best != current_ &&
                   (i == current_ || tasks_[i].ready_order < tasks_[best].ready_order)) {
            best = i;
        }
    }
    return best;
}

void Os::dispatch() {
    const std::size_t next = pick();
    if (next == current_) {
        return;
    }
    const std::size_t previous = current_;
    current_ = next;
    if (next == kNone) {
        return;  // nothing ready: the CPU idles
    }
    Task& n = tasks_[next];
    if (previous != kNone && tasks_[previous].state == State::Ready) {
        log(n.config.name + " preempts " + tasks_[previous].config.name);
    } else {
        log(n.config.name + (n.started ? " resumes" : " starts"));
    }
    n.started = true;
}

// Runs instantaneous steps of the running task until it reaches a Work step
// with ticks left, or nothing is ready. After every step the scheduler looks
// again, because the step may have made a higher-priority task ready.
void Os::run_steps() {
    while (current_ != kNone) {
        Task& t = tasks_[current_];
        if (t.pc >= t.config.body.size()) {
            terminate(current_);
            dispatch();
            continue;
        }
        const Step& step = t.config.body[t.pc];
        if (const auto* w = std::get_if<Work>(&step)) {
            if (!t.work_loaded) {
                t.work_left = w->ticks;
                t.work_loaded = true;
            }
            if (t.work_left > 0) {
                return;  // the task spends this tick working
            }
            t.work_loaded = false;  // Work{0}: nothing to do
            ++t.pc;
            continue;
        }
        execute(current_, step);
        dispatch();
    }
}

void Os::execute(std::size_t task, const Step& step) {
    Task& t = tasks_[task];
    const std::string& name = t.config.name;

    if (const auto* g = std::get_if<GetResource>(&step)) {
        const std::size_t r = g->resource.index;
        if (holders_[r] != kNone) {
            // Only in the plain-lock experiment. Under the ceiling protocol no
            // task that uses r can run while r is taken.
            t.state = State::Blocked;
            t.waiting_for = r;
            log(name + " waits for " + resources_[r].name + ", held by " +
                tasks_[holders_[r]].config.name);
            return;  // pc stays: GetResource is tried again when woken
        }
        holders_[r] = task;
        t.held.push_back(r);
        ++t.pc;
        log(name + " gets " + resources_[r].name);
    } else if (const auto* rel = std::get_if<ReleaseResource>(&step)) {
        ++t.pc;
        if (holders_[rel->resource.index] != task) {
            log("error: " + name + " releases " + resources_[rel->resource.index].name +
                " without holding it");
            return;
        }
        release(task, rel->resource.index);
    } else if (const auto* w = std::get_if<WaitEvent>(&step)) {
        if ((t.events & w->mask) != 0) {
            ++t.pc;  // already set: no wait
            return;
        }
        t.state = State::Waiting;
        t.wait_mask = w->mask;
        log(name + " waits for event mask " + std::to_string(w->mask));
    } else if (const auto* c = std::get_if<ClearEvent>(&step)) {
        t.events &= ~c->mask;
        ++t.pc;
    } else if (const auto* s = std::get_if<SetEvent>(&step)) {
        ++t.pc;
        Task& other = tasks_[s->task.index];
        if (other.state == State::Suspended) {
            log("error: " + name + " sets an event on suspended task " + other.config.name);
            return;
        }
        other.events |= s->mask;
        if (other.state == State::Waiting && (other.events & other.wait_mask) != 0) {
            other.state = State::Ready;
            other.ready_order = next_order_++;
            log(other.config.name + " gets event mask " + std::to_string(s->mask));
        }
    } else if (const auto* a = std::get_if<ActivateTask>(&step)) {
        ++t.pc;
        activate(a->task.index);
    } else if (const auto* call = std::get_if<Call>(&step)) {
        ++t.pc;
        if (call->function) {
            call->function();
        }
    }
}

void Os::release(std::size_t task, std::size_t resource) {
    Task& t = tasks_[task];
    holders_[resource] = kNone;
    t.held.erase(std::find(t.held.begin(), t.held.end(), resource));
    log(t.config.name + " releases " + resources_[resource].name);

    // Plain-lock experiment: the highest-priority task waiting for it can go.
    std::size_t woken = kNone;
    for (std::size_t i = 0; i < tasks_.size(); ++i) {
        const Task& o = tasks_[i];
        if (o.state == State::Blocked && o.waiting_for == resource &&
            (woken == kNone || o.config.priority > tasks_[woken].config.priority)) {
            woken = i;
        }
    }
    if (woken != kNone) {
        tasks_[woken].state = State::Ready;
        tasks_[woken].ready_order = next_order_++;
    }
}

void Os::terminate(std::size_t task) {
    Task& t = tasks_[task];
    while (!t.held.empty()) {
        log("error: " + t.config.name + " terminates while holding " +
            resources_[t.held.back()].name);
        release(task, t.held.back());
    }
    t.state = State::Suspended;
    ++t.completed;
    t.last_response = now_ - t.activated_at;
    log(t.config.name + " terminates");
}


void Os::activate_task(TaskRef task) {
    if (task.index >= tasks_.size()) {
        throw std::invalid_argument("no task " + std::to_string(task.index));
    }
    activate(task.index);
}

}  // namespace rte::os
