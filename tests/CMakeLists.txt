add_executable(test_sanity test_sanity.cpp)

target_link_libraries(test_sanity PRIVATE GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(test_sanity)
