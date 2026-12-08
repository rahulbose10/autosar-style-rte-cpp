#include "parser/mapping_reader.h"

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <set>
#include <utility>

#include "parser/arxml_parser.h"
#include "parser/xml_file.h"

namespace rte::parser {
namespace {

using namespace rte::model;

class MappingReader {
public:
    MappingReader(const XmlFile& file, const IdTables& ids, Mapping& out)
        : file_(file), ids_(ids), out_(out) {}

    void read();

private:
    std::string attr(pugi::xml_node node, const char* name) const;
    std::uint32_t uint_attr(pugi::xml_node node, const char* name) const;
    void claim(std::set<std::string>& names, pugi::xml_node node, const std::string& name) const;

    // Looks up the value of attribute `name` in a path or name table.
    template <typename IdT>
    IdT lookup(const std::map<std::string, IdT>& table, pugi::xml_node node,
               const char* name, const char* what) const {
        const std::string key = attr(node, name);
        const auto it = table.find(key);
        if (it == table.end()) {
            file_.fail(node, std::string("reference to missing ") + what + " " + key);
        }
        return it->second;
    }

    const XmlFile& file_;
    const IdTables& ids_;
    Mapping& out_;
    std::map<std::string, TaskId> task_ids_;
};

std::string MappingReader::attr(pugi::xml_node node, const char* name) const {
    const pugi::xml_attribute a = node.attribute(name);
    const std::string value = a.value();
    if (!a || value.empty()) {
        file_.fail(node, std::string("<") + node.name() + "> has no " + name + " attribute");
    }
    return value;
}

std::uint32_t MappingReader::uint_attr(pugi::xml_node node, const char* name) const {
    const std::string text = attr(node, name);
    char* end = nullptr;
    errno = 0;
    const unsigned long long value = std::strtoull(text.c_str(), &end, 10);
    if (errno != 0 || end != text.c_str() + text.size() ||
        text.find('-') != std::string::npos || value > 0xFFFFFFFFull) {
        file_.fail(node, std::string(name) + " is not an unsigned 32-bit number: " + text);
    }
    return static_cast<std::uint32_t>(value);
}

// Names must be unique within one kind (two tasks cannot share a name).
void MappingReader::claim(std::set<std::string>& names, pugi::xml_node node,
                          const std::string& name) const {
    if (!names.insert(name).second) {
        file_.fail(node, std::string("duplicate ") + node.name() + " name " + name);
    }
}

void MappingReader::read() {
    const pugi::xml_node root = file_.root();

    static const std::set<std::string> known = {"ecu", "task", "alarm", "resource",
                                                "event-to-task"};
    for (pugi::xml_node n : root.children()) {
        if (n.type() == pugi::node_element && known.count(n.name()) == 0) {
            file_.fail(n, std::string("unknown element <") + n.name() + ">");
        }
    }

    // Kinds are read in dependency order (tasks before the alarms and entries
    // that name them), so the file itself may list them in any order.
    // Ids are numbered per kind in file order, starting at 1.

    std::set<std::string> ecu_names;
    std::uint32_t next = 1;
    for (pugi::xml_node n : root.children("ecu")) {
        const Ecu ecu{EcuId{next++}, attr(n, "name")};
        claim(ecu_names, n, ecu.name);
        out_.ecus.push_back(ecu);
        for (pugi::xml_node c : n.children("component")) {
            out_.component_to_ecu.push_back(
                {lookup(ids_.components, c, "ref", "component"), ecu.id});
        }
    }

    std::set<std::string> task_names;
    next = 1;
    for (pugi::xml_node n : root.children("task")) {
        Task task;
        task.id = TaskId{next++};
        task.name = attr(n, "name");
        claim(task_names, n, task.name);
        task.priority = uint_attr(n, "priority");
        const std::string type = attr(n, "type");
        if (type == "extended") {
            task.type = TaskType::Extended;
        } else if (type != "basic") {
            file_.fail(n, "task type must be basic or extended, found " + type);
        }
        task_ids_[task.name] = task.id;
        out_.tasks.push_back(task);
    }

    std::set<std::string> alarm_names;
    next = 1;
    for (pugi::xml_node n : root.children("alarm")) {
        Alarm alarm;
        alarm.id = AlarmId{next++};
        alarm.name = attr(n, "name");
        claim(alarm_names, n, alarm.name);
        alarm.task = lookup(task_ids_, n, "task", "task");
        alarm.cycle_ms = uint_attr(n, "cycle-ms");
        alarm.offset_ms = uint_attr(n, "offset-ms");
        out_.alarms.push_back(alarm);
    }

    std::set<std::string> resource_names;
    next = 1;
    for (pugi::xml_node n : root.children("resource")) {
        const Resource resource{ResourceId{next++}, attr(n, "name")};
        claim(resource_names, n, resource.name);
        out_.resources.push_back(resource);
        for (pugi::xml_node ea : n.children("exclusive-area")) {
            out_.exclusive_area_to_resource.push_back(
                {lookup(ids_.exclusive_areas, ea, "ref", "exclusive area"), resource.id});
        }
    }

    for (pugi::xml_node n : root.children("event-to-task")) {
        out_.event_to_task.push_back({lookup(ids_.events, n, "event", "event"),
                                      lookup(task_ids_, n, "task", "task"),
                                      uint_attr(n, "position")});
    }
}

}  // namespace

SystemModel load_system(const std::string& arxml_path, const std::string& mapping_path) {
    const XmlFile mapping(mapping_path);
    const pugi::xml_node root = mapping.root();
    if (std::string(root.name()) != "mapping") {
        mapping.fail(root, std::string("expected root element mapping, found ") + root.name());
    }
    const std::string system = root.attribute("system").value();
    if (system.empty()) {
        mapping.fail(root, "<mapping> has no system attribute");
    }

    ArxmlModel arxml = read_arxml(arxml_path, system);
    MappingReader(mapping, arxml.ids, arxml.model.mapping).read();
    return std::move(arxml.model);
}


std::string default_mapping_path(const std::string& arxml_path) {
    const std::string ext = ".arxml";
    if (arxml_path.size() > ext.size() &&
        arxml_path.compare(arxml_path.size() - ext.size(), ext.size(), ext) == 0) {
        return arxml_path.substr(0, arxml_path.size() - ext.size()) + "_mapping.xml";
    }
    return arxml_path + "_mapping.xml";
}

}  // namespace rte::parser
