#include "parser/arxml_parser.h"

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <utility>
#include <vector>

#include "parser/arxml_index.h"
#include "parser/xml_file.h"

namespace rte::parser {
namespace {

using namespace rte::model;

// A top-level element and its AUTOSAR path.
struct Item {
    pugi::xml_node node;
    std::string path;
};

// One counter per kind of id. Every kind starts at 1, because 0 means "none".
struct Counters {
    std::uint32_t interfaces = 1;
    std::uint32_t data_elements = 1;
    std::uint32_t operations = 1;
    std::uint32_t components = 1;
    std::uint32_t ports = 1;
    std::uint32_t runnables = 1;
    std::uint32_t events = 1;
    std::uint32_t exclusive_areas = 1;
};

std::string trimmed(const char* text) {
    const std::string s(text);
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

// True if path is inside owner, for example a port inside its component.
bool owned_by(const std::string& path, const std::string& owner) {
    const std::string prefix = owner + "/";
    return path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0;
}

class Reader {
public:
    Reader(const XmlFile& file, const std::string& system_path)
        : file_(file), index_(index_paths(file)), system_path_(system_path) {}

    ArxmlModel read();

private:
    // Small helpers. Each one fails with the file and line of the node.
    pugi::xml_node required(pugi::xml_node parent, const char* name) const;
    std::string text_of(pugi::xml_node node) const;
    std::string short_name(pugi::xml_node node) const;
    std::string resolve(pugi::xml_node ref, std::initializer_list<const char*> tags) const;
    double read_double(pugi::xml_node node) const;
    std::uint32_t read_uint(pugi::xml_node node) const;
    ScalarValue read_scalar(pugi::xml_node node) const;
    DataType read_type(pugi::xml_node type_ref) const;

    // Resolves a reference and returns the id the parser gave that element.
    // If owner is set, the target must be inside owner.
    template <typename IdT>
    IdT id_for(const std::map<std::string, IdT>& ids, pugi::xml_node ref,
               std::initializer_list<const char*> tags,
               const std::string& owner = "") const {
        const std::string path = resolve(ref, tags);
        if (!owner.empty() && !owned_by(path, owner)) {
            file_.fail(ref, path + " does not belong to " + owner);
        }
        const auto it = ids.find(path);
        if (it == ids.end()) {
            file_.fail(ref, path + " is not read by this parser");
        }
        return it->second;
    }

    void collect(pugi::xml_node packages, const std::string& parent_path);
    void read_sender_receiver(const Item& item);
    void read_client_server(const Item& item);
    void read_component(const Item& item);
    void read_port(ComponentType& c, const std::string& c_path, pugi::xml_node node);
    void read_com_spec(Port& p, pugi::xml_node spec);
    void read_runnable(ComponentType& c, const std::string& c_path,
                       const std::string& b_path, pugi::xml_node node);
    DataTarget read_data_target(const std::string& c_path, pugi::xml_node access) const;
    void read_event(ComponentType& c, const std::string& c_path,
                    const std::string& b_path, pugi::xml_node node);
    void read_system();
    PortRef read_port_ref(const std::map<std::string, std::string>& type_of,
                          pugi::xml_node iref, const char* port_ref_name,
                          const char* port_tag) const;
    DataElement* find_data_element(DataElementId id);

    const XmlFile& file_;
    PathIndex index_;
    std::string system_path_;

    SystemModel model_;
    IdTables ids_;
    Counters next_;

    std::map<std::string, InterfaceId> interface_ids_;
    std::map<std::string, DataElementId> data_element_ids_;
    std::map<std::string, OperationId> operation_ids_;
    std::map<std::string, PortId> port_ids_;
    std::map<std::string, RunnableId> runnable_ids_;

    std::vector<Item> interfaces_;
    std::vector<Item> components_;
};

pugi::xml_node Reader::required(pugi::xml_node parent, const char* name) const {
    const pugi::xml_node child = parent.child(name);
    if (!child) {
        file_.fail(parent, std::string("<") + parent.name() + "> has no <" + name + ">");
    }
    return child;
}

std::string Reader::text_of(pugi::xml_node node) const {
    const std::string text = trimmed(node.text().get());
    if (text.empty()) {
        file_.fail(node, std::string("empty <") + node.name() + ">");
    }
    return text;
}

std::string Reader::short_name(pugi::xml_node node) const {
    return text_of(required(node, "SHORT-NAME"));
}

std::string Reader::resolve(pugi::xml_node ref, std::initializer_list<const char*> tags) const {
    const std::string path = text_of(ref);
    const auto it = index_.find(path);
    if (it == index_.end()) {
        file_.fail(ref, "reference to missing path " + path);
    }
    for (const char* tag : tags) {
        if (it->second.tag == tag) {
            return path;
        }
    }
    file_.fail(ref, path + " is a <" + it->second.tag + ">, which is the wrong kind for <" +
                        ref.name() + ">");
}

double Reader::read_double(pugi::xml_node node) const {
    const std::string text = text_of(node);
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(text.c_str(), &end);
    if (errno != 0 || end != text.c_str() + text.size()) {
        file_.fail(node, "not a number: " + text);
    }
    return value;
}

std::uint32_t Reader::read_uint(pugi::xml_node node) const {
    const std::string text = text_of(node);
    char* end = nullptr;
    errno = 0;
    const unsigned long long value = std::strtoull(text.c_str(), &end, 10);
    if (errno != 0 || end != text.c_str() + text.size() ||
        text.find('-') != std::string::npos || value > 0xFFFFFFFFull) {
        file_.fail(node, "not an unsigned 32-bit number: " + text);
    }
    return static_cast<std::uint32_t>(value);
}

ScalarValue Reader::read_scalar(pugi::xml_node node) const {
    const std::string text = text_of(node);
    if (text == "true") {
        return true;
    }
    if (text == "false") {
        return false;
    }
    if (text.find_first_of(".eE") != std::string::npos) {
        return read_double(node);
    }
    char* end = nullptr;
    errno = 0;
    const long long value = std::strtoll(text.c_str(), &end, 10);
    if (errno != 0 || end != text.c_str() + text.size()) {
        file_.fail(node, "not a number: " + text);
    }
    return std::int64_t{value};
}

DataType Reader::read_type(pugi::xml_node type_ref) const {
    static const std::string prefix = "/AUTOSAR_Platform/ImplementationDataTypes/";
    static const std::map<std::string, PrimitiveType> platform = {
        {"boolean", PrimitiveType::Boolean}, {"uint8", PrimitiveType::UInt8},
        {"uint16", PrimitiveType::UInt16},   {"uint32", PrimitiveType::UInt32},
        {"sint8", PrimitiveType::SInt8},     {"sint16", PrimitiveType::SInt16},
        {"sint32", PrimitiveType::SInt32},   {"float32", PrimitiveType::Float32},
    };
    const std::string path = text_of(type_ref);
    if (path.compare(0, prefix.size(), prefix) == 0) {
        const auto it = platform.find(path.substr(prefix.size()));
        if (it != platform.end()) {
            return it->second;
        }
    }
    file_.fail(type_ref, "unsupported data type " + path + " (only platform types are read)");
}

// Walks AR-PACKAGES, nested packages included, and sorts top-level elements
// by kind. Document order is kept inside each kind, so ids follow the file.
void Reader::collect(pugi::xml_node packages, const std::string& parent_path) {
    for (pugi::xml_node pkg : packages.children("AR-PACKAGE")) {
        const std::string pkg_path = parent_path + "/" + short_name(pkg);
        for (pugi::xml_node el : pkg.child("ELEMENTS").children()) {
            if (el.type() != pugi::node_element) {
                continue;
            }
            const std::string tag = el.name();
            const Item item{el, pkg_path + "/" + short_name(el)};
            if (tag == "SENDER-RECEIVER-INTERFACE" || tag == "CLIENT-SERVER-INTERFACE") {
                interfaces_.push_back(item);
            } else if (tag == "APPLICATION-SW-COMPONENT-TYPE" ||
                       tag == "SENSOR-ACTUATOR-SW-COMPONENT-TYPE") {
                components_.push_back(item);
            } else if (tag != "COMPOSITION-SW-COMPONENT-TYPE") {
                file_.fail(el, "unsupported element <" + tag + ">");
            }
        }
        collect(pkg.child("AR-PACKAGES"), pkg_path);
    }
}

ArxmlModel Reader::read() {
    collect(file_.root().child("AR-PACKAGES"), "");
    for (const Item& item : interfaces_) {
        if (std::string(item.node.name()) == "SENDER-RECEIVER-INTERFACE") {
            read_sender_receiver(item);
        } else {
            read_client_server(item);
        }
    }
    for (const Item& item : components_) {
        read_component(item);
    }
    read_system();
    return {std::move(model_), std::move(ids_)};
}

void Reader::read_sender_receiver(const Item& item) {
    SenderReceiverInterface sr;
    sr.id = InterfaceId{next_.interfaces++};
    sr.name = short_name(item.node);
    interface_ids_[item.path] = sr.id;

    for (pugi::xml_node v : item.node.child("DATA-ELEMENTS").children("VARIABLE-DATA-PROTOTYPE")) {
        DataElement de;
        de.id = DataElementId{next_.data_elements++};
        de.name = short_name(v);
        de.type = read_type(required(v, "TYPE-TREF"));

        const pugi::xml_node policy = v.first_element_by_path(
            "SW-DATA-DEF-PROPS/SW-DATA-DEF-PROPS-VARIANTS/"
            "SW-DATA-DEF-PROPS-CONDITIONAL/SW-IMPL-POLICY");
        if (policy) {
            const std::string p = text_of(policy);
            if (p == "QUEUED") {
                de.is_queued = true;
            } else if (p != "STANDARD") {
                file_.fail(policy, "unsupported SW-IMPL-POLICY " + p);
            }
        }

        data_element_ids_[item.path + "/" + de.name] = de.id;
        sr.data_elements.push_back(de);
    }
    model_.interfaces.push_back(sr);
}

void Reader::read_client_server(const Item& item) {
    ClientServerInterface cs;
    cs.id = InterfaceId{next_.interfaces++};
    cs.name = short_name(item.node);
    interface_ids_[item.path] = cs.id;

    // Errors are defined once on the interface; operations refer to them.
    std::map<std::string, ApplicationError> errors;
    for (pugi::xml_node e : item.node.child("POSSIBLE-ERRORS").children("APPLICATION-ERROR")) {
        ApplicationError err;
        err.name = short_name(e);
        const pugi::xml_node code_node = required(e, "ERROR-CODE");
        const std::uint32_t code = read_uint(code_node);
        if (code > 255) {
            file_.fail(code_node, "error code does not fit in 8 bits");
        }
        err.code = static_cast<std::uint8_t>(code);
        errors[item.path + "/" + err.name] = err;
    }

    for (pugi::xml_node op : item.node.child("OPERATIONS").children("CLIENT-SERVER-OPERATION")) {
        Operation o;
        o.id = OperationId{next_.operations++};
        o.name = short_name(op);

        for (pugi::xml_node a : op.child("ARGUMENTS").children("ARGUMENT-DATA-PROTOTYPE")) {
            Argument arg;
            arg.name = short_name(a);
            arg.type = read_type(required(a, "TYPE-TREF"));
            const pugi::xml_node dir_node = required(a, "DIRECTION");
            const std::string dir = text_of(dir_node);
            if (dir == "IN") {
                arg.direction = ArgumentDirection::In;
            } else if (dir == "OUT") {
                arg.direction = ArgumentDirection::Out;
            } else if (dir == "INOUT") {
                arg.direction = ArgumentDirection::InOut;
            } else {
                file_.fail(dir_node, "unknown DIRECTION " + dir);
            }
            o.arguments.push_back(arg);
        }

        for (pugi::xml_node ref : op.child("POSSIBLE-ERROR-REFS").children("POSSIBLE-ERROR-REF")) {
            const std::string path = resolve(ref, {"APPLICATION-ERROR"});
            const auto it = errors.find(path);
            if (it == errors.end()) {
                file_.fail(ref, path + " is not an error of this interface");
            }
            o.possible_errors.push_back(it->second);
        }

        operation_ids_[item.path + "/" + o.name] = o.id;
        cs.operations.push_back(o);
    }
    model_.interfaces.push_back(cs);
}

void Reader::read_component(const Item& item) {
    ComponentType c;
    c.id = ComponentTypeId{next_.components++};
    c.name = short_name(item.node);
    c.kind = std::string(item.node.name()) == "SENSOR-ACTUATOR-SW-COMPONENT-TYPE"
                 ? ComponentKind::SensorActuator
                 : ComponentKind::Application;
    ids_.components[item.path] = c.id;

    for (pugi::xml_node p : item.node.child("PORTS").children()) {
        if (p.type() == pugi::node_element) {
            read_port(c, item.path, p);
        }
    }

    const pugi::xml_node behavior =
        item.node.child("INTERNAL-BEHAVIORS").child("SWC-INTERNAL-BEHAVIOR");
    if (behavior) {
        if (behavior.next_sibling("SWC-INTERNAL-BEHAVIOR")) {
            file_.fail(behavior, "only one SWC-INTERNAL-BEHAVIOR per component is supported");
        }
        const std::string b_path = item.path + "/" + short_name(behavior);

        for (pugi::xml_node ea : behavior.child("EXCLUSIVE-AREAS").children("EXCLUSIVE-AREA")) {
            const ExclusiveArea area{ExclusiveAreaId{next_.exclusive_areas++}, short_name(ea)};
            ids_.exclusive_areas[b_path + "/" + area.name] = area.id;
            c.exclusive_areas.push_back(area);
        }

        // Runnable ids first: events refer to runnables, and in ARXML the
        // EVENTS list usually comes before RUNNABLES.
        const pugi::xml_node runnables = behavior.child("RUNNABLES");
        for (pugi::xml_node r : runnables.children("RUNNABLE-ENTITY")) {
            runnable_ids_[b_path + "/" + short_name(r)] = RunnableId{next_.runnables++};
        }
        for (pugi::xml_node r : runnables.children("RUNNABLE-ENTITY")) {
            read_runnable(c, item.path, b_path, r);
        }
        for (pugi::xml_node e : behavior.child("EVENTS").children()) {
            if (e.type() == pugi::node_element) {
                read_event(c, item.path, b_path, e);
            }
        }
    }
    model_.components.push_back(c);
}

void Reader::read_port(ComponentType& c, const std::string& c_path, pugi::xml_node node) {
    const std::string tag = node.name();
    Port p;
    p.id = PortId{next_.ports++};
    p.name = short_name(node);

    if (tag == "P-PORT-PROTOTYPE") {
        p.kind = PortKind::Provided;
        p.port_interface = id_for(interface_ids_, required(node, "PROVIDED-INTERFACE-TREF"),
                                  {"SENDER-RECEIVER-INTERFACE", "CLIENT-SERVER-INTERFACE"});
    } else if (tag == "R-PORT-PROTOTYPE") {
        p.kind = PortKind::Required;
        p.port_interface = id_for(interface_ids_, required(node, "REQUIRED-INTERFACE-TREF"),
                                  {"SENDER-RECEIVER-INTERFACE", "CLIENT-SERVER-INTERFACE"});
        for (pugi::xml_node spec : node.child("REQUIRED-COM-SPECS").children()) {
            if (spec.type() == pugi::node_element) {
                read_com_spec(p, spec);
            }
        }
    } else {
        file_.fail(node, "unsupported port <" + tag + ">");
    }

    port_ids_[c_path + "/" + p.name] = p.id;
    c.ports.push_back(p);
}

// A receiver com spec gives the queue length (queued data) and the init
// value. The init value is copied onto the data element; see
// docs/simplifications.md.
void Reader::read_com_spec(Port& p, pugi::xml_node spec) {
    const std::string tag = spec.name();
    if (tag != "QUEUED-RECEIVER-COM-SPEC" && tag != "NONQUEUED-RECEIVER-COM-SPEC") {
        file_.fail(spec, "unsupported com spec <" + tag + ">");
    }
    const DataElementId de_id = id_for(data_element_ids_, required(spec, "DATA-ELEMENT-REF"),
                                       {"VARIABLE-DATA-PROTOTYPE"});
    if (tag == "QUEUED-RECEIVER-COM-SPEC") {
        p.queue_specs.push_back({de_id, read_uint(required(spec, "QUEUE-LENGTH"))});
    }

    const pugi::xml_node init = spec.child("INIT-VALUE");
    if (!init) {
        return;
    }
    const pugi::xml_node number = init.child("NUMERICAL-VALUE-SPECIFICATION");
    if (!number) {
        file_.fail(init, "only NUMERICAL-VALUE-SPECIFICATION init values are read");
    }
    InitValue value;
    value.values.push_back(read_scalar(required(number, "VALUE")));

    DataElement* de = find_data_element(de_id);
    if (de->init.values.empty()) {
        de->init = value;
    } else if (de->init.values != value.values) {
        file_.fail(init, "init value differs from another receiver of the same data element");
    }
}

DataElement* Reader::find_data_element(DataElementId id) {
    for (PortInterface& pi : model_.interfaces) {
        if (auto* sr = std::get_if<SenderReceiverInterface>(&pi)) {
            for (DataElement& de : sr->data_elements) {
                if (de.id == id) {
                    return &de;
                }
            }
        }
    }
    throw ParseError(file_.path(), 0, "internal error: data element id not found");
}

void Reader::read_runnable(ComponentType& c, const std::string& c_path,
                           const std::string& b_path, pugi::xml_node node) {
    Runnable r;
    r.name = short_name(node);
    r.id = runnable_ids_.at(b_path + "/" + r.name);
    r.symbol = text_of(required(node, "SYMBOL"));

    const pugi::xml_node concurrent = node.child("CAN-BE-INVOKED-CONCURRENTLY");
    if (concurrent) {
        const std::string v = text_of(concurrent);
        if (v == "true") {
            r.can_be_invoked_concurrently = true;
        } else if (v != "false") {
            file_.fail(concurrent, "expected true or false, found " + v);
        }
    }

    for (pugi::xml_node ref : node.child("CAN-ENTER-EXCLUSIVE-AREA-REFS")
                                  .children("CAN-ENTER-EXCLUSIVE-AREA-REF")) {
        r.exclusive_areas.push_back(
            id_for(ids_.exclusive_areas, ref, {"EXCLUSIVE-AREA"}, b_path));
    }
    for (pugi::xml_node va : node.child("DATA-SEND-POINTS").children("VARIABLE-ACCESS")) {
        r.access_points.push_back({AccessRole::Send, read_data_target(c_path, va)});
    }
    for (pugi::xml_node va :
         node.child("DATA-RECEIVE-POINT-BY-ARGUMENTS").children("VARIABLE-ACCESS")) {
        r.access_points.push_back({AccessRole::Receive, read_data_target(c_path, va)});
    }
    for (pugi::xml_node call :
         node.child("SERVER-CALL-POINTS").children("SYNCHRONOUS-SERVER-CALL-POINT")) {
        const pugi::xml_node iref = required(call, "OPERATION-IREF");
        const OperationTarget target{
            id_for(port_ids_, required(iref, "CONTEXT-R-PORT-REF"), {"R-PORT-PROTOTYPE"}, c_path),
            id_for(operation_ids_, required(iref, "TARGET-REQUIRED-OPERATION-REF"),
                   {"CLIENT-SERVER-OPERATION"})};
        r.access_points.push_back({AccessRole::ServerCall, target});
    }
    c.runnables.push_back(r);
}

DataTarget Reader::read_data_target(const std::string& c_path, pugi::xml_node access) const {
    const pugi::xml_node iref =
        required(required(access, "ACCESSED-VARIABLE"), "AUTOSAR-VARIABLE-IREF");
    return DataTarget{
        id_for(port_ids_, required(iref, "PORT-PROTOTYPE-REF"),
               {"P-PORT-PROTOTYPE", "R-PORT-PROTOTYPE"}, c_path),
        id_for(data_element_ids_, required(iref, "TARGET-DATA-PROTOTYPE-REF"),
               {"VARIABLE-DATA-PROTOTYPE"})};
}

void Reader::read_event(ComponentType& c, const std::string& c_path,
                        const std::string& b_path, pugi::xml_node node) {
    const std::string tag = node.name();
    RteEvent e;
    e.id = EventId{next_.events++};
    e.name = short_name(node);
    e.runnable = id_for(runnable_ids_, required(node, "START-ON-EVENT-REF"),
                        {"RUNNABLE-ENTITY"}, b_path);

    if (tag == "TIMING-EVENT") {
        e.kind = TimingEvent{read_double(required(node, "PERIOD"))};
    } else if (tag == "DATA-RECEIVED-EVENT") {
        const pugi::xml_node iref = required(node, "DATA-IREF");
        e.kind = DataReceivedEvent{
            id_for(port_ids_, required(iref, "CONTEXT-R-PORT-REF"), {"R-PORT-PROTOTYPE"}, c_path),
            id_for(data_element_ids_, required(iref, "TARGET-DATA-ELEMENT-REF"),
                   {"VARIABLE-DATA-PROTOTYPE"})};
    } else if (tag == "OPERATION-INVOKED-EVENT") {
        const pugi::xml_node iref = required(node, "OPERATION-IREF");
        e.kind = OperationInvokedEvent{
            id_for(port_ids_, required(iref, "CONTEXT-P-PORT-REF"), {"P-PORT-PROTOTYPE"}, c_path),
            id_for(operation_ids_, required(iref, "TARGET-PROVIDED-OPERATION-REF"),
                   {"CLIENT-SERVER-OPERATION"})};
    } else if (tag == "INIT-EVENT") {
        e.kind = InitEvent{};
    } else {
        file_.fail(node, "unsupported event <" + tag + ">");
    }

    ids_.events[b_path + "/" + e.name] = e.id;
    c.events.push_back(e);
}

void Reader::read_system() {
    const auto it = index_.find(system_path_);
    if (it == index_.end()) {
        throw ParseError(file_.path(), 0, "system " + system_path_ + " not found");
    }
    const pugi::xml_node comp = it->second.node;
    if (it->second.tag != "COMPOSITION-SW-COMPONENT-TYPE") {
        file_.fail(comp, system_path_ + " is not a COMPOSITION-SW-COMPONENT-TYPE");
    }
    model_.name = short_name(comp);

    // Instance path -> component type path. One instance per type.
    std::map<std::string, std::string> type_of;
    std::map<std::string, std::string> instance_of;
    for (pugi::xml_node proto : comp.child("COMPONENTS").children("SW-COMPONENT-PROTOTYPE")) {
        const std::string proto_path = system_path_ + "/" + short_name(proto);
        const std::string type_path =
            resolve(required(proto, "TYPE-TREF"),
                    {"APPLICATION-SW-COMPONENT-TYPE", "SENSOR-ACTUATOR-SW-COMPONENT-TYPE"});
        if (!instance_of.emplace(type_path, proto_path).second) {
            file_.fail(proto, type_path + " is used twice; only one instance per type is supported");
        }
        type_of[proto_path] = type_path;
    }

    for (pugi::xml_node conn : comp.child("CONNECTORS").children()) {
        if (conn.type() != pugi::node_element) {
            continue;
        }
        if (std::string(conn.name()) != "ASSEMBLY-SW-CONNECTOR") {
            file_.fail(conn, std::string("unsupported connector <") + conn.name() + ">");
        }
        Connector cn;
        cn.name = short_name(conn);
        cn.provider = read_port_ref(type_of, required(conn, "PROVIDER-IREF"),
                                    "TARGET-P-PORT-REF", "P-PORT-PROTOTYPE");
        cn.requester = read_port_ref(type_of, required(conn, "REQUESTER-IREF"),
                                     "TARGET-R-PORT-REF", "R-PORT-PROTOTYPE");
        model_.connectors.push_back(cn);
    }
}

PortRef Reader::read_port_ref(const std::map<std::string, std::string>& type_of,
                              pugi::xml_node iref, const char* port_ref_name,
                              const char* port_tag) const {
    const pugi::xml_node context = required(iref, "CONTEXT-COMPONENT-REF");
    const std::string proto_path = resolve(context, {"SW-COMPONENT-PROTOTYPE"});
    const auto it = type_of.find(proto_path);
    if (it == type_of.end()) {
        file_.fail(context, proto_path + " is not a component of " + system_path_);
    }
    PortRef ref;
    ref.component = ids_.components.at(it->second);
    ref.port = id_for(port_ids_, required(iref, port_ref_name), {port_tag}, it->second);
    return ref;
}

}  // namespace

ArxmlModel read_arxml(const std::string& file_path, const std::string& system_path) {
    const XmlFile file(file_path);
    Reader reader(file, system_path);
    return reader.read();
}

}  // namespace rte::parser
