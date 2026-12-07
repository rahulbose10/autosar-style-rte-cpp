#pragma once

#include <cstdint>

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

}  // namespace rte::model
