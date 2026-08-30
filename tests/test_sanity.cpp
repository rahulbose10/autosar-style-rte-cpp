#include <gtest/gtest.h>
#include <variant>
#include <string>

// Sanity check 1: the toolchain compiles and links GoogleTest at all.
TEST(Sanity, ToolchainWorks) {
    EXPECT_EQ(2 + 2, 4);
}

// Sanity check 2: std::variant works. This is NOT decoration --
// BUILD 1 models PortInterface as "SenderReceiver OR ClientServer"
// using std::variant, so prove the compiler supports it now,
// before it is buried inside the metamodel.
TEST(Sanity, VariantIsAvailable) {
    std::variant<int, std::string> v = 42;
    EXPECT_EQ(std::get<int>(v), 42);

    v = std::string("client-server");
    EXPECT_EQ(std::get<std::string>(v), "client-server");
}
