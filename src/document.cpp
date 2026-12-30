#include <algorithm>
#include <cctype>
#include <fstream>
#include <regex>
#include <sstream>

#include <yaml-cpp/yaml.h>

#include "calf/StdOutLogger.h"
#include "calf/StlLogger.h"
#include "capiocl.hpp"
#include "capiocl/parser.h"
#include "document.h"
#include "environment.h"

namespace {

/// @brief Maximum nesting of a YAML document. Also stops self referencing aliases.
constexpr int MAX_YAML_DEPTH = 64;

/// @brief Type an unquoted YAML scalar, following the YAML 1.2 core schema
jsoncons::json plainScalar(const std::string &value) {
    static const std::regex integer("[-+]?[0-9]+");
    static const std::regex real("[-+]?(\\.[0-9]+|[0-9]+(\\.[0-9]*)?)([eE][-+]?[0-9]+)?");

    // shortcut: matches any letter case ("tRUE" too), YAML 1.2 only allows true/True/TRUE
    std::string lower = value;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](const unsigned char c) { return std::tolower(c); });

    if (value.empty() || value == "~" || lower == "null") {
        return jsoncons::json::null();
    }
    if (lower == "true") {
        return jsoncons::json(true);
    }
    if (lower == "false") {
        return jsoncons::json(false);
    }
    try {
        if (std::regex_match(value, integer)) {
            return jsoncons::json(static_cast<int64_t>(std::stoll(value)));
        }
        if (std::regex_match(value, real)) {
            return jsoncons::json(std::stod(value));
        }
    } catch (const std::out_of_range &) {
        // too large to be a number: keep it as a string
    }
    return jsoncons::json(value);
}

jsoncons::json toJson(const YAML::Node &node, const int depth, const std::string &origin,
                      const std::string &path) {
    if (depth > MAX_YAML_DEPTH) {
        throw capiocl::parser::ParserException("YAML document is nested too deeply!");
    }
    switch (node.Type()) {
    case YAML::NodeType::Scalar: {
        const std::string expanded = capiocl::environment::expand(node.Scalar(), path, origin);
        // "?" is the tag of unquoted scalars: quoted and explicitly tagged ones stay strings
        return node.Tag() == "?" ? plainScalar(expanded) : jsoncons::json(expanded);
    }
    case YAML::NodeType::Sequence: {
        jsoncons::json array = jsoncons::json::array();
        std::size_t index    = 0;
        for (const auto &item : node) {
            array.push_back(
                toJson(item, depth + 1, origin, path + "[" + std::to_string(index) + "]"));
            ++index;
        }
        return array;
    }
    case YAML::NodeType::Map: {
        jsoncons::json object = jsoncons::json::object();
        for (const auto &item : node) {
            if (!item.first.IsScalar()) {
                throw capiocl::parser::ParserException("YAML mapping keys must be strings!");
            }
            const std::string raw_key  = item.first.Scalar();
            const std::string key_path = path.empty() ? raw_key : path + "." + raw_key;
            const std::string key      = capiocl::environment::expand(raw_key, key_path, origin);
            if (object.contains(key)) {
                throw capiocl::parser::ParserException("Duplicate YAML key: " + key);
            }
            const std::string value_path = path.empty() ? key : path + "." + key;
            object.insert_or_assign(key, toJson(item.second, depth + 1, origin, value_path));
        }
        return object;
    }
    default:
        return jsoncons::json::null();
    }
}

jsoncons::json expandJson(const jsoncons::json &node, const std::string &origin,
                          const std::string &path) {
    if (node.is_string()) {
        return jsoncons::json(capiocl::environment::expand(node.as<std::string>(), path, origin));
    }
    if (node.is_array()) {
        jsoncons::json array = jsoncons::json::array();
        std::size_t index    = 0;
        for (const auto &item : node.array_range()) {
            array.push_back(expandJson(item, origin, path + "[" + std::to_string(index) + "]"));
            ++index;
        }
        return array;
    }
    if (node.is_object()) {
        jsoncons::json object = jsoncons::json::object();
        for (const auto &member : node.object_range()) {
            const std::string raw_key  = std::string(member.key());
            const std::string key_path = path.empty() ? raw_key : path + "." + raw_key;
            const std::string key      = capiocl::environment::expand(raw_key, key_path, origin);
            if (object.contains(key)) {
                throw capiocl::parser::ParserException("Duplicate JSON key: " + key);
            }
            const std::string value_path = path.empty() ? key : path + "." + key;
            object.insert_or_assign(key, expandJson(member.value(), origin, value_path));
        }
        return object;
    }
    return node;
}

void emit(const jsoncons::ojson &value, YAML::Emitter &out);

std::string escapeEnvReferences(const std::string &value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '$' && i + 1 < value.size() && value[i + 1] == '{') {
            escaped += "$${";
            ++i;
            continue;
        }
        escaped += value[i];
    }
    return escaped;
}

void emitString(const std::string &value, YAML::Emitter &out) {
    const std::string encoded = escapeEnvReferences(value);
    // quote strings that would otherwise be read back as another type
    if (!plainScalar(encoded).is_string()) {
        out << YAML::DoubleQuoted;
    }
    out << encoded;
}

void emit(const jsoncons::ojson &value, YAML::Emitter &out) {
    if (value.is_object()) {
        if (value.empty()) {
            out << YAML::Flow;
        }
        out << YAML::BeginMap;
        for (const auto &member : value.object_range()) {
            out << YAML::Key;
            emitString(std::string(member.key()), out);
            out << YAML::Value;
            emit(member.value(), out);
        }
        out << YAML::EndMap;
    } else if (value.is_array()) {
        if (value.empty()) {
            out << YAML::Flow;
        }
        out << YAML::BeginSeq;
        for (const auto &item : value.array_range()) {
            emit(item, out);
        }
        out << YAML::EndSeq;
    } else if (value.is_bool()) {
        out << value.as<bool>();
    } else if (value.is_int64() || value.is_uint64()) {
        out << value.as<int64_t>();
    } else if (value.is_double()) {
        out << value.as<double>();
    } else if (value.is_null()) {
        out << YAML::Null;
    } else {
        emitString(value.as<std::string>(), out);
    }
}

} // namespace

bool capiocl::document::isYamlPath(const std::filesystem::path &path) {
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](const unsigned char c) { return std::tolower(c); });
    return extension == ".yaml" || extension == ".yml";
}

jsoncons::json capiocl::document::load(const std::filesystem::path &source) {
    START_LOG(calf_current_tid(), "call()");
    std::ifstream file(source);
    if (!file.is_open()) {
        LOG("failed to open document source=%s", source.string().c_str());
        throw parser::ParserException("Failed to open file!");
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    const auto content = buffer.str();

    bool is_yaml = isYamlPath(source);
    // the serializer writes YAML whatever the extension: a .json file may hold YAML
    if (!is_yaml) {
        const auto first = content.find_first_not_of(" \t\r\n");
        is_yaml = first == std::string::npos || (content[first] != '{' && content[first] != '/');
    }

    if (!is_yaml) {
        const auto parsed = jsoncons::json::parse(content);
        try {
            return expandJson(parsed, source.string(), "");
        } catch (const parser::ParserException &) {
            throw;
        } catch (const std::runtime_error &e) {
            LOG("failed to expand environment variables source=%s error=%s",
                source.string().c_str(), e.what());
            throw parser::ParserException(e.what());
        }
    }

    try {
        const auto documents = YAML::LoadAll(content);
        if (documents.size() != 1) {
            throw parser::ParserException("Expected exactly one YAML document!");
        }
        return toJson(documents.front(), 0, source.string(), "");
    } catch (const YAML::Exception &e) {
        LOG("failed to decode YAML source=%s error=%s", source.string().c_str(), e.what());
        throw parser::ParserException(std::string("Invalid YAML: ") + e.what());
    } catch (const parser::ParserException &) {
        throw;
    } catch (const std::runtime_error &e) {
        LOG("failed to expand environment variables source=%s error=%s", source.string().c_str(),
            e.what());
        throw parser::ParserException(e.what());
    }
}

void capiocl::document::writeYaml(const jsoncons::ojson &doc, std::ostream &out) {
    YAML::Emitter emitter;
    emit(doc, emitter);
    out << emitter.c_str() << std::endl;
}
