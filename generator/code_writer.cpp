#include "generator/code_writer.h"

#include <cstddef>

namespace rte::generator {

void CodeWriter::line(const std::string& text) {
    text_ += std::string(static_cast<std::size_t>(indent_) * 4, ' ');
    text_ += text;
    text_ += '\n';
}

void CodeWriter::blank() {
    text_ += '\n';
}

void CodeWriter::open_block() {
    line("{");
    ++indent_;
}

void CodeWriter::close_block() {
    if (indent_ > 0) {
        --indent_;
    }
    line("}");
}

}  // namespace rte::generator
