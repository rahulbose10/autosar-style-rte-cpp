#include "parser/arxml_index.h"

namespace rte::parser {
namespace {

void walk(const XmlFile& file, pugi::xml_node parent,
          const std::string& parent_path, PathIndex& index) {
    for (pugi::xml_node child : parent.children()) {
        if (child.type() != pugi::node_element) {
            continue;  // skip text, comments and the XML declaration
        }

        std::string path = parent_path;
        pugi::xml_node short_name = child.child("SHORT-NAME");
        if (short_name) {
            const std::string name = short_name.text().get();
            if (name.empty()) {
                file.fail(short_name, "empty SHORT-NAME");
            }
            path += "/" + name;

            auto [it, inserted] = index.emplace(path, Definition{child, child.name()});
            if (!inserted) {
                file.fail(child, "duplicate path " + path + ", first defined at line " +
                                     std::to_string(file.line_of(it->second.node)));
            }
        }

        walk(file, child, path, index);
    }
}

}  // namespace

PathIndex index_paths(const XmlFile& file) {
    const pugi::xml_node root = file.root();
    if (std::string(root.name()) != "AUTOSAR") {
        file.fail(root, std::string("expected root element AUTOSAR, found ") + root.name());
    }

    PathIndex index;
    walk(file, root, "", index);
    return index;
}

}  // namespace rte::parser
