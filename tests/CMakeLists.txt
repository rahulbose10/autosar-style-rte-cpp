add_executable(test_sanity test_sanity.cpp)

target_link_libraries(test_sanity PRIVATE GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(test_sanity)

add_executable(test_metamodel test_metamodel.cpp)
target_link_libraries(test_metamodel PRIVATE rte_model GTest::gtest_main)
target_compile_options(test_metamodel PRIVATE -Wall -Wextra)
gtest_discover_tests(test_metamodel)

add_executable(test_parser test_parser.cpp)
target_link_libraries(test_parser PRIVATE rte_parser GTest::gtest_main)
target_compile_options(test_parser PRIVATE -Wall -Wextra)
# Tests run from the build folder, so they need the absolute path of the
# source folder to find examples/ and tests/data/.
target_compile_definitions(test_parser PRIVATE RTE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gtest_discover_tests(test_parser)

add_executable(test_validator test_validator.cpp)
target_link_libraries(test_validator PRIVATE rte_validator rte_parser GTest::gtest_main)
target_compile_options(test_validator PRIVATE -Wall -Wextra)
target_compile_definitions(test_validator PRIVATE RTE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gtest_discover_tests(test_validator)
