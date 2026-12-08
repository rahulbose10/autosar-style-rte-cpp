#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

#include "model/model_dump.h"
#include "parser/arxml_parser.h"
#include "parser/mapping_reader.h"
#include "parser/xml_file.h"
#include "sample_models.h"

using namespace rte;

namespace {

const std::string kSource = RTE_SOURCE_DIR;
const std::string kEngineArxml = kSource + "/examples/engine.arxml";
const std::string kEngineMapping = kSource + "/examples/engine_mapping.xml";
const std::string kCalcArxml = kSource + "/tests/data/calc.arxml";

std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

// Writes text to a file in the system temp folder and returns its path.
std::string write_temp(const std::string& name, const std::string& text) {
    const std::string path = (std::filesystem::temp_directory_path() / name).string();
    std::ofstream(path) << text;
    return path;
}

// Replaces the first `from` in text with `to`. Also returns the 1-based line
// of the change, so tests can check the reported line without hard-coding it.
std::pair<std::string, std::size_t> replace_once(std::string text, const std::string& from,
                                                 const std::string& to) {
    const std::size_t pos = text.find(from);
    if (pos == std::string::npos) {
        ADD_FAILURE() << "pattern not found: " << from;
        return {text, 0};
    }
    const auto line = static_cast<std::size_t>(
        std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(pos), '\n')) + 1;
    text.replace(pos, from.size(), to);
    return {text, line};
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

}  // namespace

// The BUILD 2 test: ARXML plus mapping must give exactly the hand-built model.
TEST(Parser, EngineMatchesHandBuiltModel) {
    const model::SystemModel parsed = parser::load_system(kEngineArxml, kEngineMapping);
    EXPECT_EQ(model::dump_model_to_string(parsed),
              model::dump_model_to_string(model::samples::build_engine_model()));
}

TEST(Parser, MalformedXmlReportsLine) {
    const std::string path = write_temp(
        "rte_malformed.arxml",
        "<?xml version=\"1.0\"?>\n<AUTOSAR>\n  <AR-PACKAGES>\n    <AR-PACKAGE>\n"
        "      <SHORT-NAME>Broken</SHORT-NAME>\n    </AR-PACKAGES>\n</AUTOSAR>\n");
    try {
        parser::read_arxml(path, "/Broken");
        FAIL() << "expected a ParseError";
    } catch (const parser::ParseError& e) {
        EXPECT_EQ(e.line(), 6u) << e.what();
    }
}

TEST(Parser, MissingArxmlPathIsReported) {
    const std::string missing = "/SwComponentTypes/EngineMonitor/EngineMonitorBehavior/CheckSped";
    const auto [text, line] = replace_once(read_file(kEngineArxml),
                                           "EngineMonitorBehavior/CheckSpeed<",
                                           "EngineMonitorBehavior/CheckSped<");
    const std::string path = write_temp("rte_missing_ref.arxml", text);
    try {
        parser::read_arxml(path, "/SwComponentTypes/Engine");
        FAIL() << "expected a ParseError";
    } catch (const parser::ParseError& e) {
        EXPECT_EQ(e.line(), line) << e.what();
        EXPECT_TRUE(contains(e.what(), "reference to missing path " + missing)) << e.what();
    }
}

TEST(Parser, MissingMappingPathIsReported) {
    const std::string missing = "/SwComponentTypes/EngineSensor/EngineSensorBehavior/Every1Oms";
    const auto [text, line] = replace_once(read_file(kEngineMapping),
                                           "Every10ms\"", "Every1Oms\"");
    const std::string path = write_temp("rte_missing_ref_mapping.xml", text);
    try {
        parser::load_system(kEngineArxml, path);
        FAIL() << "expected a ParseError";
    } catch (const parser::ParseError& e) {
        EXPECT_EQ(e.line(), line) << e.what();
        EXPECT_TRUE(contains(e.what(), "reference to missing event " + missing)) << e.what();
    }
}

TEST(Parser, ReadsClientServer) {
    const parser::ArxmlModel parsed = parser::read_arxml(kCalcArxml, "/SwComponentTypes/CalcSystem");
    const std::string text = model::dump_model_to_string(parsed.model);

    const char* expected_lines[] = {
        "system CalcSystem",
        "[1] client-server CalcInterface",
        "operation [1] Add",
        "argument a: sint32, in",
        "argument result: sint32, out",
        "error E_OVERFLOW = 1",
        "runnable [1] Add, symbol Calculator_Add, concurrent yes",
        "event [1] OnAdd -> runnable 1: operation invoked, port 1 operation 1",
        "server call port 2 operation 1",
        "event [2] OnStartup -> runnable 2: init",
        "CalcWire: component 1 port 1 -> component 2 port 2",
    };
    for (const char* line : expected_lines) {
        EXPECT_TRUE(contains(text, line)) << "missing: " << line << "\n" << text;
    }
}
