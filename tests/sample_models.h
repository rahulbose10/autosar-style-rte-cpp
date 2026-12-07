#pragma once

#include "model/metamodel.h"

namespace rte::model::samples {

// The engine example, built by hand in code (no XML).
// EngineSensor samples engine speed every 10 ms and sends it.
// EngineMonitor runs whenever a new value arrives.
// BUILD 2 parses examples/engine.arxml and must dump exactly like this.
inline SystemModel build_engine_model() {
    SystemModel model;
    model.name = "Engine";

    // Interface: one data element.
    SenderReceiverInterface speed_if;
    speed_if.id = InterfaceId{1};
    speed_if.name = "EngineSpeedInterface";
    DataElement rpm;
    rpm.id = DataElementId{1};
    rpm.name = "EngineSpeed";
    rpm.type = PrimitiveType::UInt16;
    rpm.init.values.push_back(ScalarValue{std::int64_t{0}});
    speed_if.data_elements.push_back(rpm);
    model.interfaces.push_back(speed_if);

    // Component 1: EngineSensor.
    ComponentType sensor;
    sensor.id = ComponentTypeId{1};
    sensor.name = "EngineSensor";
    sensor.kind = ComponentKind::SensorActuator;

    Port speed_out;
    speed_out.id = PortId{1};
    speed_out.name = "SpeedOut";
    speed_out.kind = PortKind::Provided;
    speed_out.port_interface = InterfaceId{1};
    sensor.ports.push_back(speed_out);

    sensor.exclusive_areas.push_back({ExclusiveAreaId{1}, "SampleBufferLock"});

    Runnable sample;
    sample.id = RunnableId{1};
    sample.name = "SampleSpeed";
    sample.symbol = "EngineSensor_SampleSpeed";
    sample.access_points.push_back({AccessRole::Send,
                                    DataTarget{PortId{1}, DataElementId{1}}});
    sample.exclusive_areas.push_back(ExclusiveAreaId{1});
    sensor.runnables.push_back(sample);

    sensor.events.push_back({EventId{1}, "Every10ms", RunnableId{1}, TimingEvent{0.01}});
    model.components.push_back(sensor);

    // Component 2: EngineMonitor.
    ComponentType monitor;
    monitor.id = ComponentTypeId{2};
    monitor.name = "EngineMonitor";
    monitor.kind = ComponentKind::Application;

    Port speed_in;
    speed_in.id = PortId{2};
    speed_in.name = "SpeedIn";
    speed_in.kind = PortKind::Required;
    speed_in.port_interface = InterfaceId{1};
    monitor.ports.push_back(speed_in);

    Runnable check;
    check.id = RunnableId{2};
    check.name = "CheckSpeed";
    check.symbol = "EngineMonitor_CheckSpeed";
    check.access_points.push_back({AccessRole::Receive,
                                   DataTarget{PortId{2}, DataElementId{1}}});
    monitor.runnables.push_back(check);

    monitor.events.push_back({EventId{2}, "OnEngineSpeed", RunnableId{2},
                              DataReceivedEvent{PortId{2}, DataElementId{1}}});
    model.components.push_back(monitor);

    // The wire.
    model.connectors.push_back({"EngineSpeedWire",
                                {ComponentTypeId{1}, PortId{1}},
                                {ComponentTypeId{2}, PortId{2}}});

    // Mapping: one ECU, one task, one alarm, one entry per event.
    model.mapping.ecus.push_back({EcuId{1}, "EngineEcu"});
    model.mapping.component_to_ecu.push_back({ComponentTypeId{1}, EcuId{1}});
    model.mapping.component_to_ecu.push_back({ComponentTypeId{2}, EcuId{1}});
    model.mapping.tasks.push_back({TaskId{1}, "Task_10ms", 10, TaskType::Basic});
    model.mapping.alarms.push_back({AlarmId{1}, "Alarm_10ms", TaskId{1}, 10, 0});
    model.mapping.resources.push_back({ResourceId{1}, "Res_SampleBuffer"});
    model.mapping.exclusive_area_to_resource.push_back({ExclusiveAreaId{1}, ResourceId{1}});
    model.mapping.event_to_task.push_back({EventId{1}, TaskId{1}, 0});
    model.mapping.event_to_task.push_back({EventId{2}, TaskId{1}, 1});

    return model;
}

}  // namespace rte::model::samples
