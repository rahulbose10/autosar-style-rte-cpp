#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "parser/arxml_parser.h"
#include "parser/mapping_reader.h"
#include "parser/model_validator.h"
#include "sample_models.h"

using namespace rte;
using namespace rte::model;
using validation::Options;
using validation::validate;

namespace {

using Lines = std::vector<std::string>;

const std::string kSource = RTE_SOURCE_DIR;

// One line per finding: severity, rule and path, in output order.
Lines summary(const std::vector<validation::Diagnostic>& diagnostics) {
    Lines lines;
    for (const auto& d : diagnostics) {
        lines.push_back(std::string(d.severity == validation::Severity::Error ? "error " : "warning ") +
                        d.rule + " " + d.path);
    }
    return lines;
}

// The client-server test model, with its init event mapped to a task.
// Events: 1 is Calculator.OnAdd (left unmapped, a direct call), 2 is Client.OnStartup.
SystemModel calc_model() {
    SystemModel m =
        parser::read_arxml(kSource + "/tests/data/calc.arxml", "/SwComponentTypes/CalcSystem").model;
    m.mapping.tasks.push_back({TaskId{1}, "Task_Init", 20, TaskType::Basic});
    m.mapping.event_to_task.push_back({EventId{2}, TaskId{1}, 0});
    return m;
}

// The calc model with a second client runnable. The server no longer allows
// concurrent invocation. The second caller runs in Task_Init or in a new task.
SystemModel calc_two_callers(bool same_task) {
    SystemModel m = calc_model();
    m.components[0].runnables[0].can_be_invoked_concurrently = false;

    ComponentType& client = m.components[1];
    Runnable again = client.runnables[0];
    again.id = RunnableId{3};
    again.name = "UseCalcAgain";
    again.symbol = "Client_UseCalcAgain";
    client.runnables.push_back(again);
    client.events.push_back({EventId{3}, "OnStartupAgain", RunnableId{3}, InitEvent{}});

    m.mapping.tasks.push_back({TaskId{2}, "Task_Other", 15, TaskType::Basic});
    m.mapping.event_to_task.push_back({EventId{3}, same_task ? TaskId{1} : TaskId{2}, 1});
    return m;
}

// A second sensor, fully wired and mapped, that feeds the same EngineMonitor port.
void add_backup_sensor(SystemModel& m) {
    ComponentType backup;
    backup.id = ComponentTypeId{3};
    backup.name = "BackupSensor";
    backup.kind = ComponentKind::SensorActuator;

    Port out;
    out.id = PortId{3};
    out.name = "SpeedOut";
    out.kind = PortKind::Provided;
    out.port_interface = InterfaceId{1};
    backup.ports.push_back(out);

    Runnable r;
    r.id = RunnableId{3};
    r.name = "SampleBackup";
    r.symbol = "BackupSensor_SampleBackup";
    r.access_points.push_back({AccessRole::Send, DataTarget{PortId{3}, DataElementId{1}}});
    backup.runnables.push_back(r);
    backup.events.push_back({EventId{3}, "Every10ms", RunnableId{3}, TimingEvent{0.01}});

    m.components.push_back(backup);
    m.connectors.push_back({"BackupWire", {ComponentTypeId{3}, PortId{3}},
                            {ComponentTypeId{2}, PortId{2}}});
    m.mapping.component_to_ecu.push_back({ComponentTypeId{3}, EcuId{1}});
    m.mapping.event_to_task.push_back({EventId{3}, TaskId{1}, 2});
}

}  // namespace

TEST(Validator, GoodModelsAreClean) {
    EXPECT_EQ(summary(validate(samples::build_engine_model())), Lines{});
    EXPECT_EQ(summary(validate(calc_model())), Lines{});
    EXPECT_EQ(summary(validate(calc_two_callers(true))), Lines{});
}

TEST(Validator, V1ConnectedPortsUseDifferentInterfaces) {
    SystemModel m = samples::build_engine_model();
    SenderReceiverInterface other;
    other.id = InterfaceId{2};
    other.name = "OtherInterface";
    m.interfaces.push_back(other);
    m.components[1].ports[0].port_interface = InterfaceId{2};
    EXPECT_EQ(summary(validate(m)), Lines{"error V1 EngineSpeedWire"});
}

TEST(Validator, V2ClientPortWithTwoServerConnectors) {
    SystemModel m = calc_model();
    m.connectors.push_back({"CalcWireAgain", m.connectors[0].provider, m.connectors[0].requester});
    EXPECT_EQ(summary(validate(m)), Lines{"error V2 Client.Calc"});
}

TEST(Validator, V3UnconnectedRPortWarnsAndFailsInStrictMode) {
    SystemModel m = samples::build_engine_model();
    m.connectors.clear();
    EXPECT_EQ(summary(validate(m)), Lines{"warning V3 EngineMonitor.SpeedIn"});
    EXPECT_EQ(summary(validate(m, Options{true})), Lines{"error V3 EngineMonitor.SpeedIn"});
}

TEST(Validator, V4TwoSendersOneLastIsBestReceiver) {
    SystemModel m = samples::build_engine_model();
    add_backup_sensor(m);
    EXPECT_EQ(summary(validate(m)), Lines{"warning V4 EngineMonitor.SpeedIn"});
}

TEST(Validator, V5RunnableWithoutEvent) {
    SystemModel m = samples::build_engine_model();
    m.components[1].events.clear();
    EXPECT_EQ(summary(validate(m)), Lines{"warning V5 EngineMonitor.CheckSpeed"});
}

TEST(Validator, V6EventWithoutTask) {
    SystemModel m = samples::build_engine_model();
    m.mapping.event_to_task.pop_back();  // drop the entry for OnEngineSpeed
    EXPECT_EQ(summary(validate(m)), Lines{"error V6 EngineMonitor.OnEngineSpeed"});
}

TEST(Validator, V6DirectCallServerCalledFromTwoTasks) {
    EXPECT_EQ(summary(validate(calc_two_callers(false))), Lines{"error V6 Calculator.OnAdd"});
}

TEST(Validator, V7ReceivedDataThatNobodySends) {
    SystemModel m = samples::build_engine_model();
    m.components[0].runnables[0].access_points.clear();  // the sensor stops sending
    EXPECT_EQ(summary(validate(m)), Lines{"warning V7 EngineMonitor.CheckSpeed"});
}

TEST(Validator, V8ZeroPeriod) {
    SystemModel m = samples::build_engine_model();
    std::get<TimingEvent>(m.components[0].events[0].kind).period_s = 0.0;
    EXPECT_EQ(summary(validate(m)), Lines{"error V8 EngineSensor.Every10ms"});
}

TEST(Validator, V8ZeroQueueLength) {
    SystemModel m = samples::build_engine_model();
    m.components[1].ports[0].queue_specs.push_back({DataElementId{1}, 0});
    EXPECT_EQ(summary(validate(m)), Lines{"error V8 EngineMonitor.SpeedIn"});
}

TEST(Validator, V9AlarmCycleDiffersFromPeriod) {
    SystemModel m = samples::build_engine_model();
    m.mapping.alarms[0].cycle_ms = 20;
    EXPECT_EQ(summary(validate(m)), Lines{"error V9 EngineSensor.Every10ms"});
}

TEST(Validator, V9TaskWithoutAlarm) {
    SystemModel m = samples::build_engine_model();
    m.mapping.alarms.clear();
    EXPECT_EQ(summary(validate(m)), Lines{"error V9 EngineSensor.Every10ms"});
}

TEST(Validator, FormatLooksLikeATool) {
    SystemModel m = samples::build_engine_model();
    m.mapping.alarms[0].cycle_ms = 20;
    const auto diagnostics = validate(m);
    ASSERT_EQ(diagnostics.size(), 1u);
    EXPECT_EQ(validation::format(diagnostics[0]),
              "error V9 EngineSensor.Every10ms: period is 10 ms but Alarm_10ms activates "
              "Task_10ms every 20 ms\n"
              "  hint: set cycle-ms of Alarm_10ms to 10, or map the event to a task with a "
              "10 ms alarm");
    EXPECT_TRUE(validation::has_errors(diagnostics));
}

// End to end: files, parser, validator.

TEST(Validator, EngineFilesAreClean) {
    const SystemModel m = parser::load_system(kSource + "/examples/engine.arxml",
                                              kSource + "/examples/engine_mapping.xml");
    EXPECT_EQ(summary(validate(m)), Lines{});
}

TEST(Validator, BrokenEngineFilesGiveExactlyTheExpectedDiagnostics) {
    const SystemModel m = parser::load_system(kSource + "/tests/data/engine_broken.arxml",
                                              kSource + "/tests/data/engine_broken_mapping.xml");
    EXPECT_EQ(summary(validate(m)), (Lines{
                                        "error V6 EngineMonitor.OnEngineSpeed",
                                        "warning V7 EngineMonitor.CheckSpeed",
                                        "error V9 EngineSensor.Every10ms",
                                    }));
}
