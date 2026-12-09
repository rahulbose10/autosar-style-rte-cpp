#include "generator/rte_generator.h"

#include <cstdint>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <utility>

#include "generator/code_writer.h"
#include "generator/name_mangler.h"

namespace rte::generator {
namespace {

using namespace rte::model;

const char* c_type(PrimitiveType t) {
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

// The init value as a C literal. An empty init value becomes 0.
std::string c_literal(const InitValue& init, PrimitiveType type) {
    if (init.values.empty()) {
        return type == PrimitiveType::Float32 ? "0.0f" : "0";
    }
    const ScalarValue& v = init.values[0];
    if (const bool* b = std::get_if<bool>(&v)) {
        return *b ? "TRUE" : "FALSE";
    }
    if (const std::int64_t* i = std::get_if<std::int64_t>(&v)) {
        const std::string text = std::to_string(*i);
        return type == PrimitiveType::Float32 ? text + ".0f" : text;
    }
    std::ostringstream out;
    out << std::setprecision(9) << std::get<double>(v);
    std::string text = out.str();
    if (text.find_first_of(".e") == std::string::npos) {
        text += ".0";
    }
    return type == PrimitiveType::Float32 ? text + "f" : text;
}

// One generated RTE function.
//   Write and Read: last-is-best data, through buffers.
//   Send and Receive: queued data, through queues.
//   Call: a client-server call, as a direct call into the server runnable.
struct Api {
    std::string kind;                  // "Write", "Read", "Send", "Receive" or "Call"
    std::string full_name;             // Rte_Write_EngineSensor_SpeedOut_EngineSpeed
    std::string short_name;            // Rte_Write_SpeedOut_EngineSpeed
    std::string params;                // parameter list, for example "uint16 data"
    std::vector<std::string> targets;  // data: buffers or queues it touches
    std::string server_symbol;         // Call only: the server runnable
    std::string call_args;             // Call only: "a, b, result"
    bool server_returns_status = false;
};

std::string signature(const Api& api) {
    return "Std_ReturnType " + api.full_name + "(" + api.params + ")";
}

// A runnable started by an OperationInvokedEvent, with the prototype the
// operation gives it.
struct Server {
    std::string symbol;
    std::string params;
    bool returns_status;  // Std_ReturnType if the operation has possible errors
};

std::string server_prototype(const Server& s) {
    return std::string(s.returns_status ? "Std_ReturnType " : "void ") + s.symbol + "(" +
           s.params + ")";
}

struct Buffer {
    std::string name;
    std::string type;
    std::string init;
};

struct Queue {
    std::string name;
    std::string storage;
    std::string type;
    std::uint32_t length;
};

class Generator {
public:
    Generator(const SystemModel& model, const std::string& source) : m_(model), source_(source) {}

    std::vector<GeneratedFile> run() {
        for (const ComponentType& c : m_.components) {
            check_names(c);
            collect_errors(c);
            collect_servers(c);
        }
        // Reads first: they create the buffers and queues. Writes then look up
        // which receiver buffers or queues exist on the other end of their
        // connectors. Calls need the servers collected above.
        for (const ComponentType& c : m_.components) {
            collect_reads(c);
        }
        for (const ComponentType& c : m_.components) {
            collect_writes(c);
        }
        for (const ComponentType& c : m_.components) {
            collect_calls(c);
        }

        std::vector<GeneratedFile> files;
        for (const ComponentType& c : m_.components) {
            files.push_back(header(c));
        }
        files.push_back(source());
        return files;
    }

private:
    // The data element an access point targets, checked for what this
    // generator supports.
    struct Target {
        const Port* port;
        const DataElement* element;
        PrimitiveType type;
    };

    [[noreturn]] static void fail(const std::string& message) {
        throw GenerateError(message);
    }

    // Every generated C name must be unique in the ECU.
    void claim(const std::string& symbol) {
        if (!symbols_.insert(symbol).second) {
            fail("generated name " + symbol + " is used twice");
        }
    }

    void check_names(const ComponentType& c) {
        auto check = [](const std::string& what, const std::string& name) {
            if (!is_c_identifier(name)) {
                fail(what + " name " + name + " is not a valid C identifier");
            }
        };
        check("component", c.name);
        for (const Port& p : c.ports) {
            check("port", p.name);
        }
        for (const Runnable& r : c.runnables) {
            check("runnable symbol", r.symbol);
            claim(r.symbol);
        }
    }

    // Client-server helpers

    const Operation& operation_of(const ComponentType& c, PortId port_id, OperationId op_id,
                                  const std::string& where) const {
        const Port* port = find_by_id(c.ports, port_id);
        const PortInterface* pi = port != nullptr ? find_interface(m_, port->port_interface) : nullptr;
        const auto* cs = pi != nullptr ? std::get_if<ClientServerInterface>(pi) : nullptr;
        const Operation* op = cs != nullptr ? find_by_id(cs->operations, op_id) : nullptr;
        if (op == nullptr) {
            fail(where + ": the operation does not resolve; run the validator first");
        }
        if (!is_c_identifier(op->name)) {
            fail("operation name " + op->name + " is not a valid C identifier");
        }
        return *op;
    }

    // "sint32 a, sint32 b, sint32* result": IN by value, OUT and INOUT by pointer.
    std::string operation_params(const Operation& op) const {
        if (op.arguments.empty()) {
            return "void";
        }
        std::string params;
        for (const Argument& a : op.arguments) {
            if (!is_c_identifier(a.name)) {
                fail("argument name " + a.name + " is not a valid C identifier");
            }
            const auto* p = std::get_if<PrimitiveType>(&a.type);
            if (p == nullptr) {
                fail("operation " + op.name + ": struct arguments are not generated yet");
            }
            if (!params.empty()) {
                params += ", ";
            }
            params += std::string(c_type(*p)) +
                      (a.direction == ArgumentDirection::In ? " " : "* ") + a.name;
        }
        return params;
    }

    // "a, b, result": the argument names, passed straight on to the server.
    static std::string operation_args(const Operation& op) {
        std::string args;
        for (const Argument& a : op.arguments) {
            if (!args.empty()) {
                args += ", ";
            }
            args += a.name;
        }
        return args;
    }

    // One #define per application error of every client-server interface the
    // component uses, on either side.
    void collect_errors(const ComponentType& c) {
        std::set<std::string> seen;
        for (const Port& p : c.ports) {
            const PortInterface* pi = find_interface(m_, p.port_interface);
            const auto* cs = pi != nullptr ? std::get_if<ClientServerInterface>(pi) : nullptr;
            if (cs == nullptr) {
                continue;
            }
            if (!is_c_identifier(cs->name)) {
                fail("interface name " + cs->name + " is not a valid C identifier");
            }
            for (const Operation& op : cs->operations) {
                for (const ApplicationError& err : op.possible_errors) {
                    if (!is_c_identifier(err.name)) {
                        fail("error name " + err.name + " is not a valid C identifier");
                    }
                    const std::string macro = "RTE_E_" + cs->name + "_" + err.name;
                    if (!seen.insert(macro).second) {
                        continue;
                    }
                    error_defines_[c.id.value].push_back(
                        "#define " + macro + " ((Std_ReturnType)" + std::to_string(err.code) + "u)");
                }
            }
        }
    }

    // Every runnable started by an OperationInvokedEvent gets the prototype
    // its operation defines. Only direct calls are generated, so the event
    // must not be mapped to a task.
    void collect_servers(const ComponentType& c) {
        for (const RteEvent& e : c.events) {
            const auto* invoked = std::get_if<OperationInvokedEvent>(&e.kind);
            if (invoked == nullptr) {
                continue;
            }
            const std::string where = c.name + "." + e.name;
            for (const EventToTask& entry : m_.mapping.event_to_task) {
                if (entry.event == e.id) {
                    fail(where + ": the event is mapped to a task, but only direct calls are "
                         "generated; leave it unmapped");
                }
            }
            const Operation& op = operation_of(c, invoked->port, invoked->operation, where);
            const Runnable* r = find_by_id(c.runnables, e.runnable);
            if (r == nullptr) {
                fail(where + ": the event's runnable does not resolve; run the validator first");
            }
            const Server server{r->symbol, operation_params(op), !op.possible_errors.empty()};
            const auto [it, inserted] = servers_.emplace(r->id.value, server);
            if (!inserted && it->second.params != server.params) {
                fail(where + ": runnable " + r->symbol + " serves two operations with different arguments");
            }
        }
    }

    // Sender-receiver helpers

    Target resolve(const ComponentType& c, const AccessPoint& ap) const {
        const auto* t = std::get_if<DataTarget>(&ap.target);
        const Port* port = t != nullptr ? find_by_id(c.ports, t->port) : nullptr;
        const PortInterface* pi = port != nullptr ? find_interface(m_, port->port_interface) : nullptr;
        const auto* sr = pi != nullptr ? std::get_if<SenderReceiverInterface>(pi) : nullptr;
        const DataElement* de = sr != nullptr ? find_by_id(sr->data_elements, t->data_element) : nullptr;
        if (de == nullptr) {
            fail("component " + c.name + " has an access point that does not resolve; "
                 "run the validator first");
        }
        if (!is_c_identifier(de->name)) {
            fail("data element name " + de->name + " is not a valid C identifier");
        }
        const auto* primitive = std::get_if<PrimitiveType>(&de->type);
        if (primitive == nullptr) {
            fail(c.name + "." + port->name + "." + de->name + ": struct types are not generated yet");
        }
        return {port, de, *primitive};
    }

    void add_data_api(const ComponentType& c, const std::string& kind, const Target& t,
                      std::vector<std::string> targets) {
        const bool takes_value = kind == "Write" || kind == "Send";
        Api api;
        api.kind = kind;
        api.full_name = api_name(kind, c.name, t.port->name, t.element->name);
        api.short_name = short_api_name(kind, t.port->name, t.element->name);
        api.params = std::string(c_type(t.type)) + (takes_value ? " data" : "* data");
        api.targets = std::move(targets);
        claim(api.full_name);
        apis_[c.id.value].push_back(std::move(api));
    }

    void collect_reads(const ComponentType& c) {
        for (const Runnable& r : c.runnables) {
            for (const AccessPoint& ap : r.access_points) {
                if (ap.role != AccessRole::Receive) {
                    continue;
                }
                const Target t = resolve(c, ap);
                if (t.element->is_queued) {
                    add_queue_read(c, t);
                } else {
                    add_buffer_read(c, t);
                }
            }
        }
    }

    // Last-is-best: one buffer per receiving port and data element.
    void add_buffer_read(const ComponentType& c, const Target& t) {
        const std::string buffer = buffer_name(c.name, t.port->name, t.element->name);
        if (buffer_names_.count(buffer) != 0) {
            return;  // another runnable of this component reads the same data
        }
        claim(buffer);
        buffer_names_.insert(buffer);
        buffers_.push_back({buffer, c_type(t.type), c_literal(t.element->init, t.type)});
        add_data_api(c, "Read", t, {buffer});
    }

    // Queued: one queue per receiving port and data element, sized by the
    // QUEUE-LENGTH on that port.
    void add_queue_read(const ComponentType& c, const Target& t) {
        const std::string queue = queue_name(c.name, t.port->name, t.element->name);
        if (queue_names_.count(queue) != 0) {
            return;  // another runnable of this component receives the same data
        }
        std::uint32_t length = 0;
        for (const QueueSpec& q : t.port->queue_specs) {
            if (q.data_element == t.element->id) {
                length = q.length;
            }
        }
        if (length == 0) {
            fail(c.name + "." + t.port->name + "." + t.element->name +
                 ": queued data needs a QUEUE-LENGTH of at least 1 on the receiving port");
        }
        const std::string storage = queue_storage_name(c.name, t.port->name, t.element->name);
        claim(queue);
        claim(storage);
        queue_names_.insert(queue);
        queues_.push_back({queue, storage, c_type(t.type), length});
        add_data_api(c, "Receive", t, {queue});
    }

    void collect_writes(const ComponentType& c) {
        std::set<std::string> done;
        for (const Runnable& r : c.runnables) {
            for (const AccessPoint& ap : r.access_points) {
                if (ap.role != AccessRole::Send) {
                    continue;
                }
                const Target t = resolve(c, ap);
                const bool queued = t.element->is_queued;
                const std::string kind = queued ? "Send" : "Write";
                if (!done.insert(api_name(kind, c.name, t.port->name, t.element->name)).second) {
                    continue;  // another runnable of this component sends the same data
                }

                // Every receiver connected to this P-port that reads this element.
                std::vector<std::string> targets;
                for (const Connector& cn : m_.connectors) {
                    if (cn.provider.component != c.id || cn.provider.port != t.port->id) {
                        continue;
                    }
                    const ComponentType* rc = find_by_id(m_.components, cn.requester.component);
                    const Port* rp = rc != nullptr ? find_by_id(rc->ports, cn.requester.port) : nullptr;
                    if (rp == nullptr) {
                        continue;
                    }
                    const std::string target =
                        queued ? queue_name(rc->name, rp->name, t.element->name)
                               : buffer_name(rc->name, rp->name, t.element->name);
                    const std::set<std::string>& known = queued ? queue_names_ : buffer_names_;
                    if (known.count(target) != 0) {
                        targets.push_back(target);
                    }
                }
                add_data_api(c, kind, t, std::move(targets));
            }
        }
    }

    // Client side: one Rte_Call per server call access point, calling the
    // server runnable on the other end of the client port's connector.
    void collect_calls(const ComponentType& c) {
        std::set<std::string> done;
        for (const Runnable& r : c.runnables) {
            for (const AccessPoint& ap : r.access_points) {
                const auto* t = std::get_if<OperationTarget>(&ap.target);
                if (ap.role != AccessRole::ServerCall || t == nullptr) {
                    continue;
                }
                const std::string where = c.name + "." + r.name;
                const Operation& op = operation_of(c, t->port, t->operation, where);
                const Port* port = find_by_id(c.ports, t->port);
                const std::string full = api_name("Call", c.name, port->name, op.name);
                if (!done.insert(full).second) {
                    continue;  // another runnable of this component makes the same call
                }

                // The one server connected to this client port. The validator
                // allows at most one (rule V2).
                const Connector* wire = nullptr;
                for (const Connector& cn : m_.connectors) {
                    if (cn.requester.component == c.id && cn.requester.port == port->id) {
                        wire = &cn;
                    }
                }
                if (wire == nullptr) {
                    fail(where + ": client port " + port->name +
                         " is not connected; unconnected client ports are not generated yet");
                }

                const ComponentType* sc = find_by_id(m_.components, wire->provider.component);
                const Server* server = nullptr;
                if (sc != nullptr) {
                    for (const RteEvent& e : sc->events) {
                        const auto* invoked = std::get_if<OperationInvokedEvent>(&e.kind);
                        if (invoked != nullptr && invoked->port == wire->provider.port &&
                            invoked->operation == op.id) {
                            const auto it = servers_.find(e.runnable.value);
                            if (it != servers_.end()) {
                                server = &it->second;
                            }
                        }
                    }
                }
                if (server == nullptr) {
                    fail(where + ": no runnable serves operation " + op.name + " on the connected port");
                }

                Api api;
                api.kind = "Call";
                api.full_name = full;
                api.short_name = short_api_name("Call", port->name, op.name);
                api.params = server->params;
                api.server_symbol = server->symbol;
                api.call_args = operation_args(op);
                api.server_returns_status = server->returns_status;
                claim(api.full_name);
                apis_[c.id.value].push_back(std::move(api));
            }
        }
    }

    void banner(CodeWriter& w) const {
        w.line("/* DO NOT EDIT. Generated by tools/rte_generator from " + source_ + ". */");
        w.blank();
    }

    GeneratedFile header(const ComponentType& c) const {
        const std::string file = header_name(c.name);
        const std::string guard = include_guard(file);
        CodeWriter w;
        banner(w);
        w.line("#ifndef " + guard);
        w.line("#define " + guard);
        w.blank();
        w.line("#include \"Rte.h\"");
        w.blank();
        w.line("#ifdef __cplusplus");
        w.line("extern \"C\" {");
        w.line("#endif");
        w.blank();

        const auto errors = error_defines_.find(c.id.value);
        if (errors != error_defines_.end()) {
            w.line("/* Application errors of the client-server interfaces " + c.name + " uses. */");
            for (const std::string& define : errors->second) {
                w.line(define);
            }
            w.blank();
        }

        const auto it = apis_.find(c.id.value);
        if (it != apis_.end()) {
            w.line("/* RTE API for " + c.name + ", one function per declared access point. */");
            for (const Api& api : it->second) {
                w.line(signature(api) + ";");
                w.line("#define " + api.short_name + " " + api.full_name);
            }
            w.blank();
        }
        if (!c.runnables.empty()) {
            w.line("/* Runnables " + c.name + " must implement. */");
            for (const Runnable& r : c.runnables) {
                const auto s = servers_.find(r.id.value);
                w.line((s != servers_.end() ? server_prototype(s->second)
                                            : "void " + r.symbol + "(void)") +
                       ";");
            }
            w.blank();
        }

        w.line("#ifdef __cplusplus");
        w.line("}");
        w.line("#endif");
        w.blank();
        w.line("#endif /* " + guard + " */");
        return {file, w.text()};
    }

    static void emit_body(CodeWriter& w, const Api& api) {
        if (api.kind == "Write") {
            if (api.targets.empty()) {
                w.line("(void)data; /* no connected receiver reads this */");
            }
            for (const std::string& buffer : api.targets) {
                w.line(buffer + " = data;");
            }
            w.line("return RTE_E_OK;");
        } else if (api.kind == "Read") {
            w.line("*data = " + api.targets[0] + ";");
            w.line("return RTE_E_OK;");
        } else if (api.kind == "Send") {
            if (api.targets.empty()) {
                w.line("(void)data; /* no connected receiver reads this */");
                w.line("return RTE_E_OK;");
                return;
            }
            w.line("Std_ReturnType result = RTE_E_OK;");
            for (const std::string& queue : api.targets) {
                w.line("if (Rte_QueuePush(&" + queue + ", &data) != RTE_E_OK)");
                w.open_block();
                w.line("result = RTE_E_LIMIT; /* this receiver's queue is full */");
                w.close_block();
            }
            w.line("return result;");
        } else if (api.kind == "Receive") {
            w.line("return Rte_QueuePop(&" + api.targets[0] + ", data);");
        } else {
            // Call: run the server here, in the caller's task.
            if (api.server_returns_status) {
                w.line("return " + api.server_symbol + "(" + api.call_args + ");");
            } else {
                w.line(api.server_symbol + "(" + api.call_args + ");");
                w.line("return RTE_E_OK;");
            }
        }
    }

    GeneratedFile source() const {
        CodeWriter w;
        banner(w);
        w.line("#include \"Rte.h\"");
        if (!queues_.empty()) {
            w.line("#include \"Rte_Queue.h\"");
        }
        w.blank();

        if (!buffers_.empty()) {
            w.line("/* One buffer per receiving port and data element, starting at its init");
            w.line("   value. Last-is-best: a write overwrites, a read copies the latest value. */");
            for (const Buffer& b : buffers_) {
                w.line("static " + b.type + " " + b.name + " = " + b.init + ";");
            }
            w.blank();
        }

        if (!queues_.empty()) {
            w.line("/* One queue per receiving port and queued data element, sized by its");
            w.line("   QUEUE-LENGTH. The storage is static: nothing is allocated at runtime. */");
            for (const Queue& q : queues_) {
                const std::string n = std::to_string(q.length) + "u";
                w.line("static uint8 " + q.storage + "[" + n + " * sizeof(" + q.type + ")];");
                w.line("static Rte_QueueType " + q.name + " = { " + q.storage + ", (uint16)sizeof(" +
                       q.type + "), " + n + ", 0u, 0u, FALSE };");
            }
            w.blank();
        }

        if (!servers_.empty()) {
            w.line("/* Server runnables, called directly by Rte_Call in the caller's task. */");
            for (const auto& entry : servers_) {
                w.line(server_prototype(entry.second) + ";");
            }
            w.blank();
        }

        for (const ComponentType& c : m_.components) {
            const auto it = apis_.find(c.id.value);
            if (it == apis_.end()) {
                continue;
            }
            w.line("/* " + c.name + " */");
            w.blank();
            for (const Api& api : it->second) {
                w.line(signature(api));
                w.open_block();
                emit_body(w, api);
                w.close_block();
                w.blank();
            }
        }
        return {"Rte.c", w.text()};
    }

    const SystemModel& m_;
    std::string source_;
    std::map<std::uint32_t, std::vector<Api>> apis_;            // by component id
    std::map<std::uint32_t, std::vector<std::string>> error_defines_;  // by component id
    std::map<std::uint32_t, Server> servers_;                   // by runnable id
    std::vector<Buffer> buffers_;
    std::vector<Queue> queues_;
    std::set<std::string> buffer_names_;
    std::set<std::string> queue_names_;
    std::set<std::string> symbols_;
};

}  // namespace

std::vector<GeneratedFile> generate(const SystemModel& model, const std::string& source_name) {
    return Generator(model, source_name).run();
}

}  // namespace rte::generator
