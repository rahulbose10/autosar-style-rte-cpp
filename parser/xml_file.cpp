#include "parser/xml_file.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

namespace rte::parser {
namespace {

std::string format_error(const std::string& file, std::size_t line,
                         const std::string& message) {
    std::ostringstream out;
    out << file;
    if (line != 0) {
        out << ":" << line;
    }
    out << ": " << message;
    return out.str();
}

}  // namespace

ParseError::ParseError(const std::string& file, std::size_t line,
                       const std::string& message)
    : std::runtime_error(format_error(file, line, message)),
      file_(file),
      line_(line) {}

XmlFile::XmlFile(const std::string& path) : path_(path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw ParseError(path, 0, "cannot open file");
    }
    text_.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());

    pugi::xml_parse_result result = doc_.load_buffer(text_.data(), text_.size());
    if (!result) {
        throw ParseError(path_, line_at(result.offset), result.description());
    }
}

std::size_t XmlFile::line_at(std::ptrdiff_t offset) const {
    if (offset < 0) {
        return 0;
    }
    const std::ptrdiff_t size = static_cast<std::ptrdiff_t>(text_.size());
    const auto end = text_.begin() + std::min(offset, size);
    return static_cast<std::size_t>(std::count(text_.begin(), end, '\n')) + 1;
}

std::size_t XmlFile::line_of(pugi::xml_node node) const {
    return line_at(node.offset_debug());
}

void XmlFile::fail(pugi::xml_node node, const std::string& message) const {
    throw ParseError(path_, line_of(node), message);
}

}  // namespace rte::parser
