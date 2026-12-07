add_executable(test_sanity test_sanity.cpp)

target_link_libraries(test_sanity PRIVATE GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(test_sanity)

add_executable(test_metamodel test_metamodel.cpp)
target_link_libraries(test_metamodel PRIVATE rte_model GTest::gtest_main)
target_compile_options(test_metamodel PRIVATE -Wall -Wextra)
gtest_discover_tests(test_metamodel)
