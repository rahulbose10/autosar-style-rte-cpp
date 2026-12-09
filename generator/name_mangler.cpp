#include "generator/name_mangler.h"

#include <cctype>

namespace rte::generator {
namespace {

bool is_letter_or_underscore(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool is_digit(char c) {
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

}  // namespace

bool is_c_identifier(const std::string& text) {
    if (text.empty() || !is_letter_or_underscore(text[0])) {
        return false;
    }
    for (char c : text) {
        if (!is_letter_or_underscore(c) && !is_digit(c)) {
            return false;
        }
    }
    return true;
}

std::string api_name(const std::string& kind, const std::string& component,
                     const std::string& port, const std::string& element) {
    return "Rte_" + kind + "_" + component + "_" + port + "_" + element;
}

std::string short_api_name(const std::string& kind, const std::string& port,
                           const std::string& element) {
    return "Rte_" + kind + "_" + port + "_" + element;
}

std::string buffer_name(const std::string& component, const std::string& port,
                        const std::string& element) {
    return "Rte_Buf_" + component + "_" + port + "_" + element;
}

std::string header_name(const std::string& component) {
    return "Rte_" + component + ".h";
}

std::string include_guard(const std::string& file_name) {
    std::string guard;
    for (char c : file_name) {
        if (std::isalnum(static_cast<unsigned char>(c)) != 0) {
            guard += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        } else {
            guard += '_';
        }
    }
    return guard;
}


std::string queue_name(const std::string& component, const std::string& port,
                       const std::string& element) {
    return "Rte_Queue_" + component + "_" + port + "_" + element;
}

std::string queue_storage_name(const std::string& component, const std::string& port,
                               const std::string& element) {
    return "Rte_QStore_" + component + "_" + port + "_" + element;
}

}  // namespace rte::generator
