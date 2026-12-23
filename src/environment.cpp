#include <cctype>
#include <cstdlib>
#include <stdexcept>

#include "capiocl/environment.h"

namespace {

/// @brief Copy @p input, replacing each `${NAME}` reference with what @p lookup returns for NAME
template <typename Lookup> std::string expand(const std::string &input, const Lookup &lookup) {
    std::string output;
    std::size_t cursor = 0;
    for (auto start = input.find("${"); start != std::string::npos;
         start      = input.find("${", cursor)) {
        const auto end = input.find('}', start + 2);
        if (end == std::string::npos) {
            throw std::invalid_argument("Unterminated environment variable reference");
        }
        const auto name = input.substr(start + 2, end - start - 2);
        bool valid      = !name.empty() && !std::isdigit(static_cast<unsigned char>(name.front()));
        for (const char c : name) {
            valid = valid && (std::isalnum(static_cast<unsigned char>(c)) || c == '_');
        }
        if (!valid) {
            throw std::invalid_argument("Invalid environment variable name: '" + name + "'");
        }
        output.append(input, cursor, start - cursor);
        output += lookup(name);
        cursor = end + 1;
    }
    output.append(input, cursor, std::string::npos);
    return output;
}

} // namespace

void capiocl::environment::validate(const std::string &input) {
    expand(input, [](const std::string &) { return std::string(); });
}

bool capiocl::environment::hasLiteralText(const std::string &input) {
    return !expand(input, [](const std::string &) { return std::string(); }).empty();
}

std::string capiocl::environment::resolve(const std::string &input) {
    return expand(input, [](const std::string &name) {
        const char *value = std::getenv(name.c_str());
        if (value == nullptr) {
            throw std::invalid_argument("Environment variable is not set: " + name);
        }
        return std::string(value);
    });
}
