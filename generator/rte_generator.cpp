#include "generator/rte_generator.h"

#include <cstdint>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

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
struct Api {
    bool is_write = false;
    std::string full_name;              // Rte_Write_EngineSensor_SpeedOut_EngineSpeed
    std::string short_name;             // Rte_Write_SpeedOut_EngineSpeed
    std::string type;                   // C type of the data, for example uint16
    std::vector<std::string> buffers;   // write: receiver buffers; read: its own buffer
};

std::string signature(const Api& api) {
    return "Std_ReturnType " + api.full_name + "(" + api.type +
           (api.is_write ? " data)" : "* data)");
}

struct Buffer {
    std::string name;
    std::string type;
    std::string init;
};

class Generator {
public:
    Generator(const SystemModel& model, const std::string& source) : m_(model), source_(source) {}

    std::vector<GeneratedFile> run() {
        for (const ComponentType& c : m_.components) {
            check_names(c);
        }
        // Reads first: they create the buffers. Writes then look up which
        // receiver buffers exist on the other end of their connectors.
        for (const ComponentType& c : m_.components) {
            collect_reads(c);
        }
        for (const ComponentType& c : m_.components) {
            collect_writes(c);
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
        const std::string where = c.name + "." + port->name + "." + de->name;
        if (!is_c_identifier(de->name)) {
            fail("data element name " + de->name + " is not a valid C identifier");
        }
        if (de->is_queued) {
            fail(where + ": queued data is not generated yet");
        }
        const auto* primitive = std::get_if<PrimitiveType>(&de->type);
        if (primitive == nullptr) {
            fail(where + ": struct types are not generated yet");
        }
        return {port, de, *primitive};
    }

    void collect_reads(const ComponentType& c) {
        for (const Runnable& r : c.runnables) {
            for (const AccessPoint& ap : r.access_points) {
                if (ap.role == AccessRole::ServerCall) {
                    fail(c.name + "." + r.name + ": client-server calls are not generated yet");
                }
                if (ap.role != AccessRole::Receive) {
                    continue;
                }
                const Target t = resolve(c, ap);
                const std::string buffer = buffer_name(c.name, t.port->name, t.element->name);
                if (buffer_names_.count(buffer) != 0) {
                    continue;  // another runnable of this component reads the same data
                }
                claim(buffer);
                buffer_names_.insert(buffer);
                buffers_.push_back({buffer, c_type(t.type), c_literal(t.element->init, t.type)});

                Api api;
                api.is_write = false;
                api.full_name = api_name("Read", c.name, t.port->name, t.element->name);
                api.short_name = short_api_name("Read", t.port->name, t.element->name);
                api.type = c_type(t.type);
                api.buffers.push_back(buffer);
                claim(api.full_name);
                apis_[c.id.value].push_back(api);
            }
        }
    }

    void collect_writes(const ComponentType& c) {
        std::set<std::string> done;
        for (const Runnable& r : c.runnables) {
            for (const AccessPoint& ap : r.access_points) {
                if (ap.role != AccessRole::Send) {
                    continue;
                }
                const Target t = resolve(c, ap);
                Api api;
                api.is_write = true;
                api.full_name = api_name("Write", c.name, t.port->name, t.element->name);
                if (!done.insert(api.full_name).second) {
                    continue;  // another runnable of this component sends the same data
                }
                api.short_name = short_api_name("Write", t.port->name, t.element->name);
                api.type = c_type(t.type);

                // Every receiver connected to this P-port that reads this element.
                for (const Connector& cn : m_.connectors) {
                    if (cn.provider.component != c.id || cn.provider.port != t.port->id) {
                        continue;
                    }
                    const ComponentType* rc = find_by_id(m_.components, cn.requester.component);
                    const Port* rp = rc != nullptr ? find_by_id(rc->ports, cn.requester.port) : nullptr;
                    if (rp == nullptr) {
                        continue;
                    }
                    const std::string buffer = buffer_name(rc->name, rp->name, t.element->name);
                    if (buffer_names_.count(buffer) != 0) {
                        api.buffers.push_back(buffer);
                    }
                }
                claim(api.full_name);
                apis_[c.id.value].push_back(api);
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
                w.line("void " + r.symbol + "(void);");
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

    GeneratedFile source() const {
        CodeWriter w;
        banner(w);
        w.line("#include \"Rte.h\"");
        w.blank();

        if (!buffers_.empty()) {
            w.line("/* One buffer per receiving port and data element, starting at its init");
            w.line("   value. Last-is-best: a write overwrites, a read copies the latest value. */");
            for (const Buffer& b : buffers_) {
                w.line("static " + b.type + " " + b.name + " = " + b.init + ";");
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
                if (api.is_write) {
                    if (api.buffers.empty()) {
                        w.line("(void)data; /* no connected receiver reads this */");
                    }
                    for (const std::string& buffer : api.buffers) {
                        w.line(buffer + " = data;");
                    }
                } else {
                    w.line("*data = " + api.buffers[0] + ";");
                }
                w.line("return RTE_E_OK;");
                w.close_block();
                w.blank();
            }
        }
        return {"Rte.c", w.text()};
    }

    const SystemModel& m_;
    std::string source_;
    std::map<std::uint32_t, std::vector<Api>> apis_;  // by component id
    std::vector<Buffer> buffers_;
    std::set<std::string> buffer_names_;
    std::set<std::string> symbols_;
};

}  // namespace

std::vector<GeneratedFile> generate(const SystemModel& model, const std::string& source_name) {
    return Generator(model, source_name).run();
}

}  // namespace rte::generator
