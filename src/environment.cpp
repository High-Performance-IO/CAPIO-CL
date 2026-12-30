#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>

#include "environment.h"

namespace {

bool isAsciiAlpha(const char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

bool isAsciiDigit(const char c) { return c >= '0' && c <= '9'; }

std::string formatPrefix(const std::string &origin, const std::string &key) {
    if (key.empty()) {
        return origin + ": ";
    }
    return origin + ": '" + key + "' ";
}

} // namespace

bool capiocl::environment::isValidName(const std::string_view name) {
    if (name.empty()) {
        return false;
    }
    if (!isAsciiAlpha(name.front()) && name.front() != '_') {
        return false;
    }
    for (std::size_t i = 1; i < name.size(); ++i) {
        if (!isAsciiAlpha(name[i]) && !isAsciiDigit(name[i]) && name[i] != '_') {
            return false;
        }
    }
    return true;
}

std::string capiocl::environment::expand(const std::string &text, const std::string &key,
                                         const std::string &origin) {
    std::string expanded;
    expanded.reserve(text.size());

    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '$' && i + 2 < text.size() && text[i + 1] == '$' && text[i + 2] == '{') {
            expanded += "${";
            i += 3;
            continue;
        }
        if (text[i] == '$' && i + 1 < text.size() && text[i + 1] == '{') {
            const auto close = text.find('}', i + 2);
            if (close == std::string::npos) {
                throw std::runtime_error(formatPrefix(origin, key) +
                                         "has an unclosed environment variable reference");
            }
            const auto name = text.substr(i + 2, close - (i + 2));
            if (!isValidName(name)) {
                throw std::runtime_error(formatPrefix(origin, key) +
                                         "has invalid environment variable name '" + name + "'");
            }
            const char *value = std::getenv(name.c_str());
            if (value == nullptr) {
                throw std::runtime_error(formatPrefix(origin, key) +
                                         "references unset environment variable '" + name + "'");
            }
            expanded += value;
            i = close + 1;
            continue;
        }
        expanded += text[i];
        ++i;
    }
    return expanded;
}
