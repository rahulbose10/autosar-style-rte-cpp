// rte_generator: reads an ARXML file and its mapping file, validates the
// model, and writes the generated RTE into an output folder.
// Usage: rte_generator FILE.arxml [MAPPING.xml] -o DIR [--strict]
// Nothing is generated if the validator reports an error.
// Exit code: 0 on success, 1 on a parse, validation or generation error,
// 2 on wrong usage.

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "generator/rte_generator.h"
#include "parser/mapping_reader.h"
#include "parser/model_validator.h"
#include "parser/xml_file.h"

int main(int argc, char** argv) {
    bool strict = false;
    std::string out_dir;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--strict") {
            strict = true;
        } else if (arg == "-o" && i + 1 < argc) {
            out_dir = argv[++i];
        } else {
            files.push_back(arg);
        }
    }
    if (files.empty() || files.size() > 2 || out_dir.empty()) {
        std::cerr << "usage: rte_generator FILE.arxml [MAPPING.xml] -o DIR [--strict]\n";
        return 2;
    }
    const std::string mapping =
        files.size() == 2 ? files[1] : rte::parser::default_mapping_path(files[0]);

    try {
        const rte::model::SystemModel model = rte::parser::load_system(files[0], mapping);

        const auto diagnostics =
            rte::validation::validate(model, rte::validation::Options{strict});
        for (const auto& d : diagnostics) {
            std::cerr << rte::validation::format(d) << "\n";
        }
        if (rte::validation::has_errors(diagnostics)) {
            std::cerr << "rte_generator: the model has errors, nothing generated\n";
            return 1;
        }

        const auto generated = rte::generator::generate(model, files[0]);
        std::filesystem::create_directories(out_dir);
        for (const auto& file : generated) {
            const std::filesystem::path path = std::filesystem::path(out_dir) / file.name;
            std::ofstream out(path, std::ios::binary);
            out << file.content;
            if (!out) {
                std::cerr << "rte_generator: cannot write " << path.string() << "\n";
                return 1;
            }
            std::cout << "wrote " << path.string() << "\n";
        }
        return 0;
    } catch (const rte::parser::ParseError& e) {
        std::cerr << e.what() << "\n";
        return 1;
    } catch (const rte::generator::GenerateError& e) {
        std::cerr << "rte_generator: " << e.what() << "\n";
        return 1;
    }
}
