#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace rte::model {

// Strong typed ids
//
// Every object in the model (port, runnable, event and so on) is referred to
// by an id, never by a pointer. Each kind of id is its own type, so passing a
// RunnableId where a PortId is expected fails to compile.
//
// Rules:
//   1. value 0 means "no object". Real ids start at 1.
//   2. Ids are unique across the whole model, numbered separately per kind.
//      There is exactly one PortId{3} in the whole system.
template <typename Tag>
struct Id {
    std::uint32_t value = 0;

    bool valid() const { return value != 0; }

    friend bool operator==(Id a, Id b) { return a.value == b.value; }
    friend bool operator!=(Id a, Id b) { return a.value != b.value; }
};

// One empty tag per kind of object. A tag is never created; it only makes
// each Id<Tag> a different type.
struct InterfaceTag {};
struct DataElementTag {};
struct OperationTag {};
struct ComponentTypeTag {};
struct PortTag {};
struct RunnableTag {};
struct EventTag {};
struct ExclusiveAreaTag {};
struct EcuTag {};
struct TaskTag {};
struct AlarmTag {};
struct ResourceTag {};

using InterfaceId     = Id<InterfaceTag>;
using DataElementId   = Id<DataElementTag>;
using OperationId     = Id<OperationTag>;
using ComponentTypeId = Id<ComponentTypeTag>;
using PortId          = Id<PortTag>;
using RunnableId      = Id<RunnableTag>;
using EventId         = Id<EventTag>;
using ExclusiveAreaId = Id<ExclusiveAreaTag>;
using EcuId           = Id<EcuTag>;
using TaskId          = Id<TaskTag>;
using AlarmId         = Id<AlarmTag>;
using ResourceId      = Id<ResourceTag>;

// Data types
//
// The primitive types the RTE can carry. Each maps to one C type in the
// generated code (UInt8 -> uint8_t, Float32 -> float, and so on).
enum class PrimitiveType {
    Boolean,
    UInt8,
    UInt16,
    UInt32,
    SInt8,
    SInt16,
    SInt32,
    Float32,
};

// A struct is a named list of primitive fields. Nested structs and arrays
// are out of scope; a flat struct is enough to show torn reads in BUILD 8.
struct StructField {
    std::string name;
    PrimitiveType type = PrimitiveType::UInt8;
};

struct StructType {
    std::string name;
    std::vector<StructField> fields;
};

// A data element's type is exactly one of: a primitive, or a struct.
using DataType = std::variant<PrimitiveType, StructType>;

// Init values
//
// One scalar holds a bool, a whole number, or a floating point number.
// std::int64_t is wide enough for every integer type above, including
// UInt32 and SInt32.
using ScalarValue = std::variant<bool, std::int64_t, double>;

// The init value is a list of scalars:
//   primitive type -> exactly one value
//   struct type    -> one value per field, in field order
//
// Known limits (checked later by the validator in BUILD 3, not here):
//   - the list length is not forced to match the type
//   - range is not checked, so 300 for a UInt8 is accepted here
//
// Simplification: real AUTOSAR stores the init value on the port's
// communication spec. This model keeps it on the data element.
// See docs/simplifications.md.
struct InitValue {
    std::vector<ScalarValue> values;
};

// Sender-receiver interface
//
// Carries data. A data element is one named value that a sender writes and
// a receiver reads, for example VehicleSpeed.
struct DataElement {
    DataElementId id;
    std::string name;
    DataType type;
    bool is_queued = false;  // false: last value wins. true: values wait in a queue.
    InitValue init;
};

struct SenderReceiverInterface {
    InterfaceId id;
    std::string name;
    std::vector<DataElement> data_elements;
};

// Client-server interface
//
// Makes calls. An operation is one function a client can call on a server,
// for example Add(a, b, result).
enum class ArgumentDirection {
    In,     // client -> server
    Out,    // server -> client
    InOut,  // both ways
};

struct Argument {
    std::string name;
    DataType type;
    ArgumentDirection direction = ArgumentDirection::In;
};

// An application error is a named failure the server may report, such as
// E_OVERFLOW. AUTOSAR reserves 0 for E_OK, so real codes are 1 to 63.
// The validator in BUILD 3 checks that range.
struct ApplicationError {
    std::string name;
    std::uint8_t code = 0;
};

struct Operation {
    OperationId id;
    std::string name;
    std::vector<Argument> arguments;
    std::vector<ApplicationError> possible_errors;
};

struct ClientServerInterface {
    InterfaceId id;
    std::string name;
    std::vector<Operation> operations;
};

// A port interface is exactly one of the two kinds.
using PortInterface = std::variant<SenderReceiverInterface, ClientServerInterface>;

// Both kinds have an id and a name, so these helpers work on either one
// without the caller checking which kind it is.
inline InterfaceId interface_id(const PortInterface& pi) {
    return std::visit([](const auto& i) { return i.id; }, pi);
}

inline const std::string& interface_name(const PortInterface& pi) {
    return std::visit([](const auto& i) -> const std::string& { return i.name; }, pi);
}


// Ports
//
// A port is one connection point on a component. P-ports offer something
// (send data, serve calls). R-ports need something (receive data, make calls).
enum class PortKind {
    Provided,  // P-port
    Required,  // R-port
};

// The queue length for one queued data element, on one R-port.
// It lives on the receiving port, not on the data element, because every
// receiver has its own queue and may want a different length.
struct QueueSpec {
    DataElementId data_element;
    std::uint32_t length = 1;
};

struct Port {
    PortId id;
    std::string name;
    PortKind kind = PortKind::Required;
    InterfaceId port_interface;

    // Only meaningful on an R-port, and only for data elements whose
    // is_queued is true. The validator in BUILD 3 checks both.
    std::vector<QueueSpec> queue_specs;
};

// Access points
//
// An access point records that a runnable uses a port in a particular way.
// The generator only creates Rte_Write, Rte_Read and Rte_Call functions for
// access points that exist.
enum class AccessRole {
    Send,        // Rte_Write on a P-port data element
    Receive,     // Rte_Read or Rte_Receive on an R-port data element
    ServerCall,  // Rte_Call on an R-port operation
};

// What the access point touches: a data element on a port, or an operation
// on a port.
struct DataTarget {
    PortId port;
    DataElementId data_element;
};

struct OperationTarget {
    PortId port;
    OperationId operation;
};

using AccessTarget = std::variant<DataTarget, OperationTarget>;

// Rule (checked by the validator in BUILD 3, not here):
//   Send and Receive must use a DataTarget.
//   ServerCall must use an OperationTarget.
struct AccessPoint {
    AccessRole role = AccessRole::Receive;
    AccessTarget target;
};


// Exclusive areas
//
// A named lock inside one component. A runnable takes it with Rte_Enter and
// releases it with Rte_Exit, so two runnables never touch the same data at
// the same time. In BUILD 6 each exclusive area is mapped to an OS resource.
struct ExclusiveArea {
    ExclusiveAreaId id;
    std::string name;
};

// Runnables
//
// A runnable is one C function inside a component. It never starts itself;
// an RTE event starts it.
struct Runnable {
    RunnableId id;
    std::string name;
    std::string symbol;  // the C function name, for example SpeedSensor_SampleSpeed

    // false: the RTE must never run two copies of this runnable at once.
    // The validator in BUILD 3 checks that the mapping respects this.
    bool can_be_invoked_concurrently = false;

    std::vector<AccessPoint> access_points;

    // Exclusive areas this runnable may enter with Rte_Enter / Rte_Exit.
    // See docs/simplifications.md: only "can enter" is modelled.
    std::vector<ExclusiveAreaId> exclusive_areas;
};

// RTE events
//
// An event says when a runnable starts. Each kind carries only what it needs.
// SwcModeSwitchEvent is not here yet; it is added in BUILD 16 together with
// mode declaration groups.
struct TimingEvent {
    double period_s = 0.0;  // seconds, as in ARXML. The validator rejects <= 0.
};

struct DataReceivedEvent {
    PortId port;  // an R-port
    DataElementId data_element;
};

struct OperationInvokedEvent {
    PortId port;  // a P-port: this runnable is the server for the operation
    OperationId operation;
};

struct InitEvent {};  // runs once at startup, carries no data

using EventKind = std::variant<TimingEvent, DataReceivedEvent,
                               OperationInvokedEvent, InitEvent>;

struct RteEvent {
    EventId id;
    std::string name;
    RunnableId runnable;  // the runnable this event starts
    EventKind kind;
};


// Component types
enum class ComponentKind {
    Application,     // pure software logic
    SensorActuator,  // talks to hardware (Linux stands in for it here)
};

// Ownership decision:
// A component type owns its ports, runnables, events and exclusive areas,
// stored by value inside it. This mirrors ARXML, where they are nested inside
// the component, so the parser in BUILD 2 is a straight mapping.
// Ids are still unique across the whole model (rule 2 above), so an id alone
// names one object. An id's value is NOT a vector index; lookup is a linear
// search, which is fine for models with tens of objects.
struct ComponentType {
    ComponentTypeId id;
    std::string name;
    ComponentKind kind = ComponentKind::Application;
    std::vector<Port> ports;
    std::vector<Runnable> runnables;
    std::vector<RteEvent> events;
    std::vector<ExclusiveArea> exclusive_areas;
};

// Connectors
//
// A connector wires a P-port on one component to an R-port on another.
// Simplification: each component type exists exactly once in the system, so
// connectors point at component types directly. See docs/simplifications.md.
struct PortRef {
    ComponentTypeId component;
    PortId port;
};

struct Connector {
    std::string name;
    PortRef provider;   // must be a P-port
    PortRef requester;  // must be an R-port
};

// Lookup
//
// Finds the object with the given id in a list, or returns nullptr.
// Works for any list of objects that have an `id` field. Because ids are
// strong types, searching a list of ports with a RunnableId does not compile.
template <typename T, typename IdType>
const T* find_by_id(const std::vector<T>& items, IdType id) {
    for (const T& item : items) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}


// Mapping
//
// Everything above describes what the software is. The mapping says where
// and when it runs: which ECU, which OS task, which alarm, which lock.

struct Ecu {
    EcuId id;
    std::string name;
};

struct ComponentToEcu {
    ComponentTypeId component;
    EcuId ecu;
};

// OS tasks
//
// A task has a priority but no period. Something else (an alarm) activates
// it. This matches AUTOSAR OS, where timing belongs to whatever activates
// the task, not to the task itself.
enum class TaskType {
    Basic,     // runs to the end, cannot wait
    Extended,  // can block in WaitEvent until an OS event is set
};

struct Task {
    TaskId id;
    std::string name;
    std::uint32_t priority = 0;  // higher number = higher priority, as in OSEK
    TaskType type = TaskType::Basic;
};

// An alarm activates one task, first after offset_ms, then every cycle_ms.
// Units are whole milliseconds. See docs/simplifications.md.
// cycle_ms = 0 means "fire once" (OSEK meaning). The validator compares
// cycle_ms with the TimingEvent period after converting seconds to ms.
struct Alarm {
    AlarmId id;
    std::string name;
    TaskId task;
    std::uint32_t cycle_ms = 0;
    std::uint32_t offset_ms = 0;
};

// An OS resource is the lock an exclusive area becomes. Its ceiling priority
// is not stored: BUILD 6 computes it from the tasks that use it.
struct Resource {
    ResourceId id;
    std::string name;
};

struct ExclusiveAreaToResource {
    ExclusiveAreaId exclusive_area;
    ResourceId resource;
};

// One RTE event placed into one task. When the task runs, it handles its
// events in position order, 0 first.
struct EventToTask {
    EventId event;
    TaskId task;
    std::uint32_t position = 0;
};

struct Mapping {
    std::vector<Ecu> ecus;
    std::vector<ComponentToEcu> component_to_ecu;
    std::vector<Task> tasks;
    std::vector<Alarm> alarms;
    std::vector<Resource> resources;
    std::vector<ExclusiveAreaToResource> exclusive_area_to_resource;
    std::vector<EventToTask> event_to_task;
};


// System model
//
// The one object that owns everything. The parser (BUILD 2) fills it, the
// validator (BUILD 3) checks it, the generator (BUILD 4) reads it.
// Everything is stored by value, so copying a SystemModel gives a fully
// independent copy. Tests rely on this: copy a good model, break one thing,
// and check the validator catches it.
struct SystemModel {
    std::string name;
    std::vector<PortInterface> interfaces;
    std::vector<ComponentType> components;
    std::vector<Connector> connectors;
    Mapping mapping;
};

// find_by_id cannot search interfaces, because a PortInterface is a variant
// and has no `id` field of its own. This uses interface_id() instead.
inline const PortInterface* find_interface(const SystemModel& model, InterfaceId id) {
    for (const PortInterface& pi : model.interfaces) {
        if (interface_id(pi) == id) {
            return &pi;
        }
    }
    return nullptr;
}

}  // namespace rte::model
