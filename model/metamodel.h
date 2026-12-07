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

}  // namespace rte::model
