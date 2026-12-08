#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

#include <pugixml.hpp>

namespace rte::parser {

// An error in an input file. what() reads "file:line: message", the same
// shape compilers use, so editors and terminals can jump to it.
class ParseError : public std::runtime_error {
public:
    ParseError(const std::string& file, std::size_t line, const std::string& message);

    const std::string& file() const { return file_; }
    std::size_t line() const { return line_; }  // 0 when there is no line

private:
    std::string file_;
    std::size_t line_;
};

// One loaded XML file. It keeps its own copy of the text, because pugixml
// only reports byte offsets and line numbers are counted from that text.
class XmlFile {
public:
    // Reads and parses the file. Throws ParseError if the file cannot be
    // opened or is not well-formed XML.
    explicit XmlFile(const std::string& path);

    const std::string& path() const { return path_; }
    pugi::xml_node root() const { return doc_.document_element(); }

    // 1-based line where the node starts, or 0 if unknown.
    std::size_t line_of(pugi::xml_node node) const;

    // Throws a ParseError pointing at the node's line.
    [[noreturn]] void fail(pugi::xml_node node, const std::string& message) const;

private:
    std::size_t line_at(std::ptrdiff_t offset) const;

    std::string path_;
    std::string text_;
    pugi::xml_document doc_;
};

}  // namespace rte::parser
