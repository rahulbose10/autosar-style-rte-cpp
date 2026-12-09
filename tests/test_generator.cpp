#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "generator/rte_generator.h"
#include "parser/arxml_parser.h"
#include "parser/mapping_reader.h"
#include "sample_models.h"

using namespace rte;

namespace {

const std::string kSource = RTE_SOURCE_DIR;

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return "<missing file " + path + ">";
    }
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

const generator::GeneratedFile* find_file(const std::vector<generator::GeneratedFile>& files,
                                          const std::string& name) {
    for (const auto& file : files) {
        if (file.name == name) {
            return &file;
        }
    }
    return nullptr;
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

model::SystemModel calc_model() {
    return parser::load_system(kSource + "/tests/data/calc.arxml",
                               kSource + "/tests/data/calc_mapping.xml");
}

}  // namespace

// Golden files: the generated engine RTE must match tests/golden/engine byte
// for byte. An intended change is accepted by hand; see tests/golden/README.md.
TEST(Generator, EngineMatchesGoldenFiles) {
    const model::SystemModel model = parser::load_system(
        kSource + "/examples/engine.arxml", kSource + "/examples/engine_mapping.xml");
    const auto files = generator::generate(model, "examples/engine.arxml");
    ASSERT_EQ(files.size(), 3u);
    for (const auto& file : files) {
        EXPECT_EQ(file.content, read_file(kSource + "/tests/golden/engine/" + file.name))
            << "file: " << file.name;
    }
}

TEST(Generator, SameNamesGiveDistinctFunctions) {
    const model::SystemModel model = parser::load_system(
        kSource + "/tests/data/twins.arxml", kSource + "/tests/data/twins_mapping.xml");
    const auto files = generator::generate(model, "tests/data/twins.arxml");

    const auto* rte_c = find_file(files, "Rte.c");
    const auto* a = find_file(files, "Rte_TwinA.h");
    const auto* b = find_file(files, "Rte_TwinB.h");
    ASSERT_NE(rte_c, nullptr);
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);

    EXPECT_TRUE(contains(rte_c->content, "Std_ReturnType Rte_Write_TwinA_Out_Value(uint8 data)"));
    EXPECT_TRUE(contains(rte_c->content, "Std_ReturnType Rte_Write_TwinB_Out_Value(uint8 data)"));

    // The same short name in both headers, each mapped to its own component.
    EXPECT_TRUE(contains(a->content, "#define Rte_Write_Out_Value Rte_Write_TwinA_Out_Value"));
    EXPECT_TRUE(contains(b->content, "#define Rte_Write_Out_Value Rte_Write_TwinB_Out_Value"));
}

TEST(Generator, QueuedDataUsesSendAndReceive) {
    const model::SystemModel model = parser::load_system(
        kSource + "/tests/data/queue.arxml", kSource + "/tests/data/queue_mapping.xml");
    const auto files = generator::generate(model, "tests/data/queue.arxml");

    const auto* rte_c = find_file(files, "Rte.c");
    const auto* keypad = find_file(files, "Rte_Keypad.h");
    const auto* display = find_file(files, "Rte_Display.h");
    ASSERT_NE(rte_c, nullptr);
    ASSERT_NE(keypad, nullptr);
    ASSERT_NE(display, nullptr);

    EXPECT_TRUE(contains(keypad->content,
                         "#define Rte_Send_KeyOut_KeyPress Rte_Send_Keypad_KeyOut_KeyPress"));
    EXPECT_TRUE(contains(display->content,
                         "#define Rte_Receive_KeyIn_KeyPress Rte_Receive_Display_KeyIn_KeyPress"));
    EXPECT_TRUE(contains(rte_c->content,
                         "static uint8 Rte_QStore_Display_KeyIn_KeyPress[8u * sizeof(uint8)];"));
    EXPECT_FALSE(contains(rte_c->content, "Rte_Buf_"));  // queued data has no last-is-best buffer
}

TEST(Generator, QueuedReceiverNeedsQueueLength) {
    model::SystemModel m = parser::load_system(
        kSource + "/tests/data/queue.arxml", kSource + "/tests/data/queue_mapping.xml");
    m.components[1].ports[0].queue_specs.clear();  // Display.KeyIn loses its QUEUE-LENGTH
    try {
        generator::generate(m, "test");
        FAIL() << "expected a GenerateError";
    } catch (const generator::GenerateError& e) {
        EXPECT_TRUE(contains(e.what(), "queued data needs a QUEUE-LENGTH")) << e.what();
    }
}

TEST(Generator, ClientServerCallsTheServerDirectly) {
    const auto files = generator::generate(calc_model(), "tests/data/calc.arxml");

    const auto* rte_c = find_file(files, "Rte.c");
    const auto* client = find_file(files, "Rte_Client.h");
    const auto* calculator = find_file(files, "Rte_Calculator.h");
    ASSERT_NE(rte_c, nullptr);
    ASSERT_NE(client, nullptr);
    ASSERT_NE(calculator, nullptr);

    EXPECT_TRUE(contains(client->content, "#define Rte_Call_Calc_Add Rte_Call_Client_Calc_Add"));
    EXPECT_TRUE(contains(client->content,
                         "#define RTE_E_CalcInterface_E_OVERFLOW ((Std_ReturnType)1u)"));
    EXPECT_TRUE(contains(calculator->content,
                         "Std_ReturnType Calculator_Add(sint32 a, sint32 b, sint32* result);"));
    EXPECT_TRUE(contains(rte_c->content, "return Calculator_Add(a, b, result);"));
}

TEST(Generator, MappedServerEventIsRejected) {
    model::SystemModel m = calc_model();
    m.mapping.event_to_task.push_back({model::EventId{1}, model::TaskId{1}, 1});  // OnAdd into Task_Init
    try {
        generator::generate(m, "test");
        FAIL() << "expected a GenerateError";
    } catch (const generator::GenerateError& e) {
        EXPECT_TRUE(contains(e.what(), "only direct calls are generated")) << e.what();
    }
}

TEST(Generator, RejectsNamesThatAreNotCIdentifiers) {
    model::SystemModel m = model::samples::build_engine_model();
    m.components[0].ports[0].name = "Speed-Out";
    try {
        generator::generate(m, "test");
        FAIL() << "expected a GenerateError";
    } catch (const generator::GenerateError& e) {
        EXPECT_TRUE(contains(e.what(), "port name Speed-Out is not a valid C identifier"))
            << e.what();
    }
}

TEST(Generator, TaskBodiesFollowTheMapping) {
    const model::SystemModel model = parser::load_system(
        kSource + "/examples/engine.arxml", kSource + "/examples/engine_mapping.xml");
    const auto files = generator::generate(model, "examples/engine.arxml");
    const auto* rte_c = find_file(files, "Rte.c");
    ASSERT_NE(rte_c, nullptr);

    EXPECT_TRUE(contains(rte_c->content, "void Rte_Task_Task_10ms(void)"));
    EXPECT_TRUE(contains(rte_c->content, "    EngineSensor_SampleSpeed(); /* EngineSensor.Every10ms */"));
    EXPECT_TRUE(contains(rte_c->content, "Rte_Pending_EngineMonitor_OnEngineSpeed = TRUE;"));
    // Writer and reader share Task_10ms, so the write activates nothing.
    EXPECT_FALSE(contains(rte_c->content, "Rte_ActivateTask(0u)"));
}

TEST(Generator, WriteActivatesTheReceiversTaskInAnotherTask) {
    model::SystemModel m = model::samples::build_engine_model();
    // The money demo, done on the model: SampleSpeed moves to a 100 ms task.
    m.mapping.tasks.push_back({model::TaskId{2}, "Task_100ms", 5, model::TaskType::Basic});
    m.mapping.alarms.push_back({model::AlarmId{2}, "Alarm_100ms", model::TaskId{2}, 100, 0});
    m.mapping.event_to_task[0].task = model::TaskId{2};

    const auto files = generator::generate(m, "test");
    const auto* rte_c = find_file(files, "Rte.c");
    ASSERT_NE(rte_c, nullptr);

    EXPECT_TRUE(contains(rte_c->content, "Rte_ActivateTask(0u); /* Task_10ms */"));
    EXPECT_TRUE(contains(rte_c->content, "{ \"Alarm_100ms\", 1u, 0u, 100u },"));
}
