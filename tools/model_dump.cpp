// model_dump: reads an ARXML file and its mapping file, prints the model,
// then prints every validator finding.
// Usage: model_dump FILE.arxml [MAPPING.xml] [--strict]
// Without MAPPING.xml, FILE.arxml uses FILE_mapping.xml next to it.
// Exit code: 0 if there are no errors, 1 on a parse error or validator
// error, 2 on wrong usage.

#include <iostream>
#include <string>
#include <vector>

#include "model/model_dump.h"
#include "parser/mapping_reader.h"
#include "parser/model_validator.h"
#include "parser/xml_file.h"

namespace {

// examples/engine.arxml -> examples/engine_mapping.xml
std::string default_mapping(const std::string& arxml) {
    const std::string ext = ".arxml";
    if (arxml.size() > ext.size() &&
        arxml.compare(arxml.size() - ext.size(), ext.size(), ext) == 0) {
        return arxml.substr(0, arxml.size() - ext.size()) + "_mapping.xml";
    }
    return arxml + "_mapping.xml";
}

}  // namespace

int main(int argc, char** argv) {
    bool strict = false;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--strict") {
            strict = true;
        } else {
            files.push_back(arg);
        }
    }
    if (files.empty() || files.size() > 2) {
        std::cerr << "usage: model_dump FILE.arxml [MAPPING.xml] [--strict]\n";
        return 2;
    }
    const std::string mapping = files.size() == 2 ? files[1] : default_mapping(files[0]);

    try {
        const rte::model::SystemModel model = rte::parser::load_system(files[0], mapping);
        rte::model::dump_model(model, std::cout);

        const auto diagnostics =
            rte::validation::validate(model, rte::validation::Options{strict});
        for (const auto& d : diagnostics) {
            std::cerr << rte::validation::format(d) << "\n";
        }
        return rte::validation::has_errors(diagnostics) ? 1 : 0;
    } catch (const rte::parser::ParseError& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
