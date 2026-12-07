#include <gtest/gtest.h>

#include <iostream>
#include <string>
#include <vector>

#include "model/metamodel.h"
#include "model/model_dump.h"
#include "sample_models.h"

using namespace rte::model;

namespace {

std::string num(std::uint32_t v) { return std::to_string(v); }

std::string join(const std::vector<std::string>& lines) {
    std::string all;
    for (const std::string& line : lines) {
        all += line + "\n";
    }
    return all;
}

// Events live inside components, so search each component in turn.
const RteEvent* find_event(const SystemModel& model, EventId id) {
    for (const ComponentType& c : model.components) {
        if (const RteEvent* e = find_by_id(c.events, id)) {
            return e;
        }
    }
    return nullptr;
}

// Checks that one access point points at a port of its own component, and
// at a data element or operation that exists in that port's interface.
void check_access_point(const SystemModel& model, const ComponentType& c,
                        const Runnable& r, const AccessPoint& ap,
                        std::vector<std::string>& problems) {
    if (const auto* data = std::get_if<DataTarget>(&ap.target)) {
        const Port* port = find_by_id(c.ports, data->port);
        if (port == nullptr) {
            problems.push_back("runnable " + r.name + " uses missing port " +
                               num(data->port.value));
            return;
        }
        const PortInterface* pi = find_interface(model, port->port_interface);
        const auto* sr = pi ? std::get_if<SenderReceiverInterface>(pi) : nullptr;
        if (sr == nullptr || find_by_id(sr->data_elements, data->data_element) == nullptr) {
            problems.push_back("runnable " + r.name + " uses missing data element " +
                               num(data->data_element.value) + " on port " + port->name);
        }
    } else if (const auto* call = std::get_if<OperationTarget>(&ap.target)) {
        const Port* port = find_by_id(c.ports, call->port);
        if (port == nullptr) {
            problems.push_back("runnable " + r.name + " uses missing port " +
                               num(call->port.value));
            return;
        }
        const PortInterface* pi = find_interface(model, port->port_interface);
        const auto* cs = pi ? std::get_if<ClientServerInterface>(pi) : nullptr;
        if (cs == nullptr || find_by_id(cs->operations, call->operation) == nullptr) {
            problems.push_back("runnable " + r.name + " uses missing operation " +
                               num(call->operation.value) + " on port " + port->name);
        }
    }
}

// The four well-formedness checks from the BUILD 1 test.
// Returns one line per problem. An empty list means well-formed.
// This is only a structural check. The real validator, with the AUTOSAR
// rules, is BUILD 3.
std::vector<std::string> well_formed_problems(const SystemModel& model) {
    std::vector<std::string> problems;

    for (const ComponentType& c : model.components) {
        // 1. Every port has one interface that exists.
        for (const Port& p : c.ports) {
            if (find_interface(model, p.port_interface) == nullptr) {
                problems.push_back("port " + c.name + "." + p.name +
                                   " has missing interface " + num(p.port_interface.value));
            }
        }
        // 2. Every event points at an existing runnable of its component.
        for (const RteEvent& e : c.events) {
            if (find_by_id(c.runnables, e.runnable) == nullptr) {
                problems.push_back("event " + e.name + " starts missing runnable " +
                                   num(e.runnable.value));
            }
        }
        // 3. Every access point points at an existing port and element.
        for (const Runnable& r : c.runnables) {
            for (const AccessPoint& ap : r.access_points) {
                check_access_point(model, c, r, ap, problems);
            }
        }
    }

    // 4. Every mapping entry points at an existing event and task.
    for (const EventToTask& entry : model.mapping.event_to_task) {
        if (find_event(model, entry.event) == nullptr) {
            problems.push_back("mapping entry uses missing event " + num(entry.event.value));
        }
        if (find_by_id(model.mapping.tasks, entry.task) == nullptr) {
            problems.push_back("mapping entry for event " + num(entry.event.value) +
                               " uses missing task " + num(entry.task.value));
        }
    }

    return problems;
}

}  // namespace

TEST(Metamodel, EngineModelIsWellFormed) {
    const SystemModel model = samples::build_engine_model();
    const std::vector<std::string> problems = well_formed_problems(model);
    EXPECT_TRUE(problems.empty()) << join(problems);
}

TEST(Metamodel, EngineModelHasExpectedShape) {
    const SystemModel model = samples::build_engine_model();
    EXPECT_EQ(model.components.size(), 2u);
    EXPECT_EQ(model.mapping.tasks.size(), 1u);
    EXPECT_EQ(model.mapping.alarms.size(), 1u);

    // Every event has exactly one mapping entry.
    for (const ComponentType& c : model.components) {
        for (const RteEvent& e : c.events) {
            int entries = 0;
            for (const EventToTask& entry : model.mapping.event_to_task) {
                if (entry.event == e.id) {
                    ++entries;
                }
            }
            EXPECT_EQ(entries, 1) << "event " << e.name;
        }
    }
}

TEST(Metamodel, BrokenReferencesAreReported) {
    // Copy the good model and break three things in the copy.
    SystemModel broken = samples::build_engine_model();
    broken.components[0].events[0].runnable = RunnableId{99};
    broken.components[1].runnables[0].access_points[0].target =
        DataTarget{PortId{2}, DataElementId{99}};
    broken.mapping.event_to_task[1].task = TaskId{99};

    const std::vector<std::string> problems = well_formed_problems(broken);
    EXPECT_EQ(problems.size(), 3u) << join(problems);
}

TEST(ModelDump, PrintsWholeModel) {
    const std::string text = dump_model_to_string(samples::build_engine_model());
    std::cout << text;  // visible when the test binary is run directly

    const char* expected_lines[] = {
        "system Engine",
        "[1] sender-receiver EngineSpeedInterface",
        "data element [1] EngineSpeed: uint16, last-is-best, init {0}",
        "[1] EngineSensor (sensor-actuator)",
        "send port 1 element 1",
        "event [1] Every10ms -> runnable 1: timing, period 0.01 s",
        "receive port 2 element 1",
        "EngineSpeedWire: component 1 port 1 -> component 2 port 2",
        "alarm [1] Alarm_10ms -> task 1, cycle 10 ms, offset 0 ms",
        "event 2 -> task 1, position 1",
    };
    for (const char* line : expected_lines) {
        EXPECT_NE(text.find(line), std::string::npos) << "missing: " << line;
    }
}

TEST(ModelDump, SameModelGivesSameText) {
    const SystemModel model = samples::build_engine_model();
    const SystemModel copy = model;
    EXPECT_EQ(dump_model_to_string(model), dump_model_to_string(copy));
}
