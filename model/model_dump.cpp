#include "model/model_dump.h"

#include <cstddef>
#include <ostream>
#include <sstream>

namespace rte::model {
namespace {

// Enum to text. Every switch lists all cases, so if a new enum value is
// added later, -Wall warns about the switch that forgot it.

const char* to_text(PrimitiveType t) {
    switch (t) {
        case PrimitiveType::Boolean: return "boolean";
        case PrimitiveType::UInt8:   return "uint8";
        case PrimitiveType::UInt16:  return "uint16";
        case PrimitiveType::UInt32:  return "uint32";
        case PrimitiveType::SInt8:   return "sint8";
        case PrimitiveType::SInt16:  return "sint16";
        case PrimitiveType::SInt32:  return "sint32";
        case PrimitiveType::Float32: return "float32";
    }
    return "?";
}

const char* to_text(PortKind k) {
    switch (k) {
        case PortKind::Provided: return "P";
        case PortKind::Required: return "R";
    }
    return "?";
}

const char* to_text(ArgumentDirection d) {
    switch (d) {
        case ArgumentDirection::In:    return "in";
        case ArgumentDirection::Out:   return "out";
        case ArgumentDirection::InOut: return "inout";
    }
    return "?";
}

const char* to_text(AccessRole r) {
    switch (r) {
        case AccessRole::Send:       return "send";
        case AccessRole::Receive:    return "receive";
        case AccessRole::ServerCall: return "server call";
    }
    return "?";
}

const char* to_text(ComponentKind k) {
    switch (k) {
        case ComponentKind::Application:    return "application";
        case ComponentKind::SensorActuator: return "sensor-actuator";
    }
    return "?";
}

const char* to_text(TaskType t) {
    switch (t) {
        case TaskType::Basic:    return "basic";
        case TaskType::Extended: return "extended";
    }
    return "?";
}

const char* yes_no(bool b) { return b ? "yes" : "no"; }

// Visitors: one operator() per alternative of a variant. std::visit calls
// the one matching what the variant holds. Each visitor keeps a reference
// to the stream it writes to.

struct TypeWriter {
    std::ostream& out;
    void operator()(PrimitiveType p) const { out << to_text(p); }
    void operator()(const StructType& s) const {
        out << "struct " << s.name << " {";
        for (std::size_t i = 0; i < s.fields.size(); ++i) {
            out << (i == 0 ? " " : ", ") << s.fields[i].name << ": "
                << to_text(s.fields[i].type);
        }
        out << " }";
    }
};

struct ScalarWriter {
    std::ostream& out;
    void operator()(bool b) const { out << (b ? "true" : "false"); }
    void operator()(std::int64_t i) const { out << i; }
    void operator()(double d) const { out << d; }
};

void write_init(std::ostream& out, const InitValue& init) {
    out << "{";
    for (std::size_t i = 0; i < init.values.size(); ++i) {
        if (i != 0) {
            out << ", ";
        }
        std::visit(ScalarWriter{out}, init.values[i]);
    }
    out << "}";
}

struct InterfaceWriter {
    std::ostream& out;

    void operator()(const SenderReceiverInterface& sr) const {
        out << "  [" << sr.id.value << "] sender-receiver " << sr.name << "\n";
        for (const DataElement& de : sr.data_elements) {
            out << "    data element [" << de.id.value << "] " << de.name << ": ";
            std::visit(TypeWriter{out}, de.type);
            out << ", " << (de.is_queued ? "queued" : "last-is-best") << ", init ";
            write_init(out, de.init);
            out << "\n";
        }
    }

    void operator()(const ClientServerInterface& cs) const {
        out << "  [" << cs.id.value << "] client-server " << cs.name << "\n";
        for (const Operation& op : cs.operations) {
            out << "    operation [" << op.id.value << "] " << op.name << "\n";
            for (const Argument& arg : op.arguments) {
                out << "      argument " << arg.name << ": ";
                std::visit(TypeWriter{out}, arg.type);
                out << ", " << to_text(arg.direction) << "\n";
            }
            for (const ApplicationError& err : op.possible_errors) {
                // uint8_t prints as a character unless widened first.
                out << "      error " << err.name << " = "
                    << static_cast<unsigned>(err.code) << "\n";
            }
        }
    }
};

struct TargetWriter {
    std::ostream& out;
    void operator()(const DataTarget& t) const {
        out << "port " << t.port.value << " element " << t.data_element.value;
    }
    void operator()(const OperationTarget& t) const {
        out << "port " << t.port.value << " operation " << t.operation.value;
    }
};

struct EventKindWriter {
    std::ostream& out;
    void operator()(const TimingEvent& e) const {
        out << "timing, period " << e.period_s << " s";
    }
    void operator()(const DataReceivedEvent& e) const {
        out << "data received, port " << e.port.value
            << " element " << e.data_element.value;
    }
    void operator()(const OperationInvokedEvent& e) const {
        out << "operation invoked, port " << e.port.value
            << " operation " << e.operation.value;
    }
    void operator()(const InitEvent&) const { out << "init"; }
};

void write_component(std::ostream& out, const ComponentType& c) {
    out << "  [" << c.id.value << "] " << c.name << " (" << to_text(c.kind) << ")\n";

    for (const Port& p : c.ports) {
        out << "    port [" << p.id.value << "] " << p.name << ": " << to_text(p.kind)
            << ", interface " << p.port_interface.value << "\n";
        for (const QueueSpec& q : p.queue_specs) {
            out << "      queue for element " << q.data_element.value
                << ", length " << q.length << "\n";
        }
    }

    for (const Runnable& r : c.runnables) {
        out << "    runnable [" << r.id.value << "] " << r.name
            << ", symbol " << r.symbol
            << ", concurrent " << yes_no(r.can_be_invoked_concurrently) << "\n";
        for (const AccessPoint& ap : r.access_points) {
            out << "      " << to_text(ap.role) << " ";
            std::visit(TargetWriter{out}, ap.target);
            out << "\n";
        }
        for (ExclusiveAreaId ea : r.exclusive_areas) {
            out << "      can enter exclusive area " << ea.value << "\n";
        }
    }

    for (const RteEvent& e : c.events) {
        out << "    event [" << e.id.value << "] " << e.name
            << " -> runnable " << e.runnable.value << ": ";
        std::visit(EventKindWriter{out}, e.kind);
        out << "\n";
    }

    for (const ExclusiveArea& ea : c.exclusive_areas) {
        out << "    exclusive area [" << ea.id.value << "] " << ea.name << "\n";
    }
}

void write_mapping(std::ostream& out, const Mapping& m) {
    for (const Ecu& e : m.ecus) {
        out << "  ecu [" << e.id.value << "] " << e.name << "\n";
    }
    for (const ComponentToEcu& c : m.component_to_ecu) {
        out << "  component " << c.component.value << " on ecu " << c.ecu.value << "\n";
    }
    for (const Task& t : m.tasks) {
        out << "  task [" << t.id.value << "] " << t.name
            << ", priority " << t.priority << ", " << to_text(t.type) << "\n";
    }
    for (const Alarm& a : m.alarms) {
        out << "  alarm [" << a.id.value << "] " << a.name << " -> task " << a.task.value
            << ", cycle " << a.cycle_ms << " ms, offset " << a.offset_ms << " ms\n";
    }
    for (const Resource& r : m.resources) {
        out << "  resource [" << r.id.value << "] " << r.name << "\n";
    }
    for (const ExclusiveAreaToResource& x : m.exclusive_area_to_resource) {
        out << "  exclusive area " << x.exclusive_area.value
            << " -> resource " << x.resource.value << "\n";
    }
    for (const EventToTask& x : m.event_to_task) {
        out << "  event " << x.event.value << " -> task " << x.task.value
            << ", position " << x.position << "\n";
    }
}

}  // namespace

void dump_model(const SystemModel& model, std::ostream& out) {
    out << "system " << model.name << "\n";

    out << "interfaces\n";
    for (const PortInterface& pi : model.interfaces) {
        std::visit(InterfaceWriter{out}, pi);
    }

    out << "components\n";
    for (const ComponentType& c : model.components) {
        write_component(out, c);
    }

    out << "connectors\n";
    for (const Connector& cn : model.connectors) {
        out << "  " << cn.name
            << ": component " << cn.provider.component.value
            << " port " << cn.provider.port.value
            << " -> component " << cn.requester.component.value
            << " port " << cn.requester.port.value << "\n";
    }

    out << "mapping\n";
    write_mapping(out, model.mapping);
}

std::string dump_model_to_string(const SystemModel& model) {
    std::ostringstream out;
    dump_model(model, out);
    return out.str();
}

}  // namespace rte::model
