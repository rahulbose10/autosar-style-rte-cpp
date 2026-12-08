#include "parser/model_validator.h"

#include <cmath>
#include <set>
#include <sstream>
#include <utility>

namespace rte::validation {
namespace {

using namespace rte::model;

std::string number(double value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

// True if the runnable has a server call access point for this port and operation.
bool calls(const Runnable& r, PortId port, OperationId operation) {
    for (const AccessPoint& ap : r.access_points) {
        const auto* t = std::get_if<OperationTarget>(&ap.target);
        if (ap.role == AccessRole::ServerCall && t != nullptr && t->port == port &&
            t->operation == operation) {
            return true;
        }
    }
    return false;
}

// True if the runnable sends this data element on this port.
bool sends(const Runnable& r, PortId port, DataElementId element) {
    for (const AccessPoint& ap : r.access_points) {
        const auto* t = std::get_if<DataTarget>(&ap.target);
        if (ap.role == AccessRole::Send && t != nullptr && t->port == port &&
            t->data_element == element) {
            return true;
        }
    }
    return false;
}

class Validator {
public:
    Validator(const SystemModel& model, const Options& options) : m_(model), options_(options) {}

    std::vector<Diagnostic> run() {
        v1_same_interface();
        v2_one_server_per_client();
        v3_unconnected_r_port();
        v4_many_senders_last_is_best();
        v5_runnable_without_event();
        v6_event_without_task();
        v7_read_without_write();
        v8_queue_length_and_period();
        v9_period_matches_alarm();
        return std::move(out_);
    }

private:
    void add(Severity severity, const char* rule, std::string path, std::string message,
             std::string hint) {
        out_.push_back({severity, rule, std::move(path), std::move(message), std::move(hint)});
    }

    // Lookups

    const ComponentType* component(ComponentTypeId id) const {
        return find_by_id(m_.components, id);
    }

    const Port* port(const PortRef& ref) const {
        const ComponentType* c = component(ref.component);
        return c != nullptr ? find_by_id(c->ports, ref.port) : nullptr;
    }

    std::string name_of(const PortRef& ref) const {
        const ComponentType* c = component(ref.component);
        const Port* p = port(ref);
        return (c != nullptr ? c->name : std::string("?")) + "." +
               (p != nullptr ? p->name : std::string("?"));
    }

    std::string interface_name_of(InterfaceId id) const {
        const PortInterface* pi = find_interface(m_, id);
        return pi != nullptr ? interface_name(*pi) : std::string("?");
    }

    bool is_client_server(InterfaceId id) const {
        const PortInterface* pi = find_interface(m_, id);
        return pi != nullptr && std::holds_alternative<ClientServerInterface>(*pi);
    }

    // True if the interface is sender-receiver and has at least one
    // last-is-best (not queued) data element.
    bool has_last_is_best(InterfaceId id) const {
        const PortInterface* pi = find_interface(m_, id);
        const auto* sr = pi != nullptr ? std::get_if<SenderReceiverInterface>(pi) : nullptr;
        if (sr == nullptr) {
            return false;
        }
        for (const DataElement& de : sr->data_elements) {
            if (!de.is_queued) {
                return true;
            }
        }
        return false;
    }

    std::string element_name(DataElementId id) const {
        for (const PortInterface& pi : m_.interfaces) {
            if (const auto* sr = std::get_if<SenderReceiverInterface>(&pi)) {
                if (const DataElement* de = find_by_id(sr->data_elements, id)) {
                    return de->name;
                }
            }
        }
        return "element " + std::to_string(id.value);
    }

    std::vector<const Connector*> connectors_to(ComponentTypeId c, PortId p) const {
        std::vector<const Connector*> found;
        for (const Connector& cn : m_.connectors) {
            if (cn.requester.component == c && cn.requester.port == p) {
                found.push_back(&cn);
            }
        }
        return found;
    }

    std::vector<const Connector*> connectors_from(ComponentTypeId c, PortId p) const {
        std::vector<const Connector*> found;
        for (const Connector& cn : m_.connectors) {
            if (cn.provider.component == c && cn.provider.port == p) {
                found.push_back(&cn);
            }
        }
        return found;
    }

    std::vector<TaskId> tasks_of(EventId event) const {
        std::vector<TaskId> found;
        for (const EventToTask& entry : m_.mapping.event_to_task) {
            if (entry.event == event) {
                found.push_back(entry.task);
            }
        }
        return found;
    }

    // Tasks that run the runnables calling this server operation. Used when
    // the server runs as a direct call inside its callers' tasks.
    std::set<std::uint32_t> caller_tasks(ComponentTypeId server, const OperationInvokedEvent& op) const {
        std::set<std::uint32_t> tasks;
        for (const Connector* cn : connectors_from(server, op.port)) {
            const ComponentType* caller = component(cn->requester.component);
            if (caller == nullptr) {
                continue;
            }
            for (const Runnable& r : caller->runnables) {
                if (!calls(r, cn->requester.port, op.operation)) {
                    continue;
                }
                for (const RteEvent& e : caller->events) {
                    if (e.runnable == r.id) {
                        for (TaskId t : tasks_of(e.id)) {
                            tasks.insert(t.value);
                        }
                    }
                }
            }
        }
        return tasks;
    }

    // V1, AUTOSAR: both ends of an assembly connector use the same interface.
    void v1_same_interface() {
        for (const Connector& cn : m_.connectors) {
            const Port* p = port(cn.provider);
            const Port* r = port(cn.requester);
            if (p != nullptr && r != nullptr && p->port_interface != r->port_interface) {
                add(Severity::Error, "V1", cn.name,
                    "connects " + name_of(cn.provider) + " (" +
                        interface_name_of(p->port_interface) + ") to " +
                        name_of(cn.requester) + " (" + interface_name_of(r->port_interface) + ")",
                    "point both ports at the same port interface");
            }
        }
    }

    // V2, AUTOSAR: a client R-port is connected to at most one server.
    void v2_one_server_per_client() {
        for (const ComponentType& c : m_.components) {
            for (const Port& p : c.ports) {
                if (p.kind != PortKind::Required || !is_client_server(p.port_interface)) {
                    continue;
                }
                const std::size_t servers = connectors_to(c.id, p.id).size();
                if (servers > 1) {
                    add(Severity::Error, "V2", c.name + "." + p.name,
                        "client port has " + std::to_string(servers) + " server connectors",
                        "keep one connector; a client port talks to exactly one server");
                }
            }
        }
    }

    // V3, AUTOSAR: an unconnected R-port. A warning by default, as in AUTOSAR,
    // where an unconnected port is allowed. An error in strict mode, like
    // AUTOSAR's optional strict check.
    void v3_unconnected_r_port() {
        for (const ComponentType& c : m_.components) {
            for (const Port& p : c.ports) {
                if (p.kind == PortKind::Required && connectors_to(c.id, p.id).empty()) {
                    add(options_.strict ? Severity::Error : Severity::Warning, "V3",
                        c.name + "." + p.name, "R-port is not connected",
                        "add a connector, or leave it open on purpose and run without strict");
                }
            }
        }
    }

    // V4, project policy: several senders feeding one last-is-best receiver.
    // AUTOSAR allows it, but the receiver only sees whichever sender wrote last.
    void v4_many_senders_last_is_best() {
        for (const ComponentType& c : m_.components) {
            for (const Port& p : c.ports) {
                if (p.kind != PortKind::Required || !has_last_is_best(p.port_interface)) {
                    continue;
                }
                const std::size_t senders = connectors_to(c.id, p.id).size();
                if (senders > 1) {
                    add(Severity::Warning, "V4", c.name + "." + p.name,
                        "receives last-is-best data from " + std::to_string(senders) +
                            " senders; the reader sees whichever wrote last",
                        "use one sender, or make the data element queued");
                }
            }
        }
    }

    // V5, project rule: a runnable that no RTE event starts can never run.
    void v5_runnable_without_event() {
        for (const ComponentType& c : m_.components) {
            for (const Runnable& r : c.runnables) {
                bool started = false;
                for (const RteEvent& e : c.events) {
                    if (e.runnable == r.id) {
                        started = true;
                    }
                }
                if (!started) {
                    add(Severity::Warning, "V5", c.name + "." + r.name,
                        "no RTE event starts this runnable, so it never runs",
                        "add an event for it, or remove the runnable");
                }
            }
        }
    }

    // V6, AUTOSAR: every event needs a task mapping. An OperationInvokedEvent
    // may stay unmapped, because the server then runs as a direct call in the
    // caller's task. Project rule for that case, from the RTE spec's section on
    // activation by direct call: the server must allow concurrent invocation,
    // or all of its callers must run in one task.
    void v6_event_without_task() {
        for (const ComponentType& c : m_.components) {
            for (const RteEvent& e : c.events) {
                if (!tasks_of(e.id).empty()) {
                    continue;
                }
                const std::string path = c.name + "." + e.name;
                const auto* op = std::get_if<OperationInvokedEvent>(&e.kind);
                if (op == nullptr) {
                    add(Severity::Error, "V6", path, "event is not mapped to any task",
                        "add an event-to-task entry for it in the mapping file");
                    continue;
                }
                const Runnable* server = find_by_id(c.runnables, e.runnable);
                if (server == nullptr || server->can_be_invoked_concurrently) {
                    continue;
                }
                const std::size_t tasks = caller_tasks(c.id, *op).size();
                if (tasks > 1) {
                    add(Severity::Error, "V6", path,
                        "server runs as a direct call from " + std::to_string(tasks) +
                            " tasks but does not allow concurrent invocation",
                        "map the event to a task, allow concurrent invocation, or run all "
                        "callers in one task");
                }
            }
        }
    }

    // V7, project rule: a runnable receives data that no runnable on the
    // connected sending side ever sends. Unconnected ports are left to V3.
    void v7_read_without_write() {
        for (const ComponentType& c : m_.components) {
            for (const Runnable& r : c.runnables) {
                for (const AccessPoint& ap : r.access_points) {
                    const auto* t = std::get_if<DataTarget>(&ap.target);
                    if (ap.role != AccessRole::Receive || t == nullptr) {
                        continue;
                    }
                    const auto providers = connectors_to(c.id, t->port);
                    if (providers.empty()) {
                        continue;
                    }
                    bool sent = false;
                    for (const Connector* cn : providers) {
                        const ComponentType* sender = component(cn->provider.component);
                        if (sender == nullptr) {
                            continue;
                        }
                        for (const Runnable& s : sender->runnables) {
                            if (sends(s, cn->provider.port, t->data_element)) {
                                sent = true;
                            }
                        }
                    }
                    if (!sent) {
                        const Port* p = find_by_id(c.ports, t->port);
                        add(Severity::Warning, "V7", c.name + "." + r.name,
                            "receives " + element_name(t->data_element) + " on " +
                                (p != nullptr ? p->name : std::string("?")) +
                                ", but no connected sender writes it",
                            "add a send access point for it in a sending runnable");
                    }
                }
            }
        }
    }

    // V8, AUTOSAR: a queue length is at least 1, and a TimingEvent's period
    // is greater than 0.
    void v8_queue_length_and_period() {
        for (const ComponentType& c : m_.components) {
            for (const Port& p : c.ports) {
                for (const QueueSpec& q : p.queue_specs) {
                    if (q.length < 1) {
                        add(Severity::Error, "V8", c.name + "." + p.name,
                            "queue length for " + element_name(q.data_element) + " is 0",
                            "set QUEUE-LENGTH to 1 or more");
                    }
                }
            }
            for (const RteEvent& e : c.events) {
                const auto* t = std::get_if<TimingEvent>(&e.kind);
                if (t != nullptr && !(t->period_s > 0.0)) {
                    add(Severity::Error, "V8", c.name + "." + e.name,
                        "period must be greater than 0, found " + number(t->period_s) + " s",
                        "set PERIOD in seconds, for example 0.01 for 10 ms");
                }
            }
        }
    }

    // V9, project rule: a TimingEvent's period equals the cycle of the alarm
    // that activates its task. Seconds are converted to whole milliseconds.
    void v9_period_matches_alarm() {
        for (const ComponentType& c : m_.components) {
            for (const RteEvent& e : c.events) {
                const auto* t = std::get_if<TimingEvent>(&e.kind);
                if (t == nullptr || !(t->period_s > 0.0)) {
                    continue;  // not a timing event, or already reported by V8
                }
                const std::string path = c.name + "." + e.name;
                const double ms = t->period_s * 1000.0;
                const long long period_ms = std::llround(ms);
                if (std::fabs(ms - static_cast<double>(period_ms)) > 1e-6) {
                    add(Severity::Error, "V9", path,
                        "period " + number(t->period_s) + " s is not a whole number of milliseconds",
                        "use a period that is a multiple of 0.001 s");
                    continue;
                }
                const std::string n = std::to_string(period_ms);
                for (TaskId task_id : tasks_of(e.id)) {
                    const Task* task = find_by_id(m_.mapping.tasks, task_id);
                    const std::string task_name = task != nullptr ? task->name : std::string("?");
                    bool has_alarm = false;
                    for (const Alarm& a : m_.mapping.alarms) {
                        if (a.task != task_id) {
                            continue;
                        }
                        has_alarm = true;
                        if (static_cast<long long>(a.cycle_ms) != period_ms) {
                            add(Severity::Error, "V9", path,
                                "period is " + n + " ms but " + a.name + " activates " +
                                    task_name + " every " + std::to_string(a.cycle_ms) + " ms",
                                "set cycle-ms of " + a.name + " to " + n +
                                    ", or map the event to a task with a " + n + " ms alarm");
                        }
                    }
                    if (!has_alarm) {
                        add(Severity::Error, "V9", path,
                            "is mapped to " + task_name + ", which no alarm activates",
                            "add an alarm for " + task_name + " with cycle-ms " + n);
                    }
                }
            }
        }
    }

    const SystemModel& m_;
    const Options& options_;
    std::vector<Diagnostic> out_;
};

}  // namespace

std::vector<Diagnostic> validate(const SystemModel& model, const Options& options) {
    return Validator(model, options).run();
}

std::string format(const Diagnostic& d) {
    return std::string(d.severity == Severity::Error ? "error " : "warning ") + d.rule + " " +
           d.path + ": " + d.message + "\n  hint: " + d.hint;
}

bool has_errors(const std::vector<Diagnostic>& diagnostics) {
    for (const Diagnostic& d : diagnostics) {
        if (d.severity == Severity::Error) {
            return true;
        }
    }
    return false;
}

}  // namespace rte::validation
