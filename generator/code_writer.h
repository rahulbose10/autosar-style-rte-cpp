#pragma once

#include <string>

namespace rte::generator {

// Builds generated source text line by line and keeps track of indentation,
// so the generator never counts spaces by hand. Four spaces per level.
class CodeWriter {
public:
    void line(const std::string& text);  // one line at the current indent
    void blank();                        // an empty line, no trailing spaces
    void open_block();                   // "{", then indent one level
    void close_block();                  // unindent one level, then "}"

    const std::string& text() const { return text_; }

private:
    std::string text_;
    int indent_ = 0;
};

}  // namespace rte::generator
