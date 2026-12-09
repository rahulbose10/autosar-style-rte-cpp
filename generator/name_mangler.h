#pragma once

#include <string>

namespace rte::generator {

// True if text is a valid C identifier: a letter or underscore first, then
// letters, digits or underscores.
bool is_c_identifier(const std::string& text);

// The defined RTE function, unique in the whole ECU:
// Rte_<Kind>_<component type>_<port>_<data element>.
std::string api_name(const std::string& kind, const std::string& component,
                     const std::string& port, const std::string& element);

// The short name a component uses in its own code: Rte_<Kind>_<port>_<element>.
std::string short_api_name(const std::string& kind, const std::string& port,
                           const std::string& element);

// The buffer behind one receiving port and data element.
std::string buffer_name(const std::string& component, const std::string& port,
                        const std::string& element);

// Rte_<Component>.h
std::string header_name(const std::string& component);

// Rte_EngineSensor.h -> RTE_ENGINESENSOR_H
std::string include_guard(const std::string& file_name);


// The queue behind one receiving port and queued data element.
std::string queue_name(const std::string& component, const std::string& port,
                       const std::string& element);

// The static array that stores that queue's elements.
std::string queue_storage_name(const std::string& component, const std::string& port,
                               const std::string& element);

}  // namespace rte::generator
