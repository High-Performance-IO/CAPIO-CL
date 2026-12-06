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

jsoncons::json toJson(const YAML::Node &node, const int depth) {
    if (depth > MAX_YAML_DEPTH) {
        throw capiocl::parser::ParserException("YAML document is nested too deeply!");
    }
    switch (node.Type()) {
    case YAML::NodeType::Scalar:
        // "?" is the tag of unquoted scalars: quoted and explicitly tagged ones stay strings
        return node.Tag() == "?" ? plainScalar(node.Scalar()) : jsoncons::json(node.Scalar());
    case YAML::NodeType::Sequence: {
        jsoncons::json array = jsoncons::json::array();
        for (const auto &item : node) {
            array.push_back(toJson(item, depth + 1));
        }
        return array;
    }
    case YAML::NodeType::Map: {
        jsoncons::json object = jsoncons::json::object();
        for (const auto &item : node) {
            if (!item.first.IsScalar()) {
                throw capiocl::parser::ParserException("YAML mapping keys must be strings!");
            }
            const auto &key = item.first.Scalar();
            if (object.contains(key)) {
                throw capiocl::parser::ParserException("Duplicate YAML key: " + key);
            }
            object.insert_or_assign(key, toJson(item.second, depth + 1));
        }
        return object;
    }
    default:
        return jsoncons::json::null();
    }
}

void emit(const jsoncons::ojson &value, YAML::Emitter &out);

void emitString(const std::string &value, YAML::Emitter &out) {
    // quote strings that would otherwise be read back as another type
    if (!plainScalar(value).is_string()) {
        out << YAML::DoubleQuoted;
    }
    out << value;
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
        return jsoncons::json::parse(content);
    }

    try {
        const auto documents = YAML::LoadAll(content);
        if (documents.size() != 1) {
            throw parser::ParserException("Expected exactly one YAML document!");
        }
        return toJson(documents.front(), 0);
    } catch (const YAML::Exception &e) {
        LOG("failed to decode YAML source=%s error=%s", source.string().c_str(), e.what());
        throw parser::ParserException(std::string("Invalid YAML: ") + e.what());
    }
}

void capiocl::document::writeYaml(const jsoncons::ojson &doc, std::ostream &out) {
    YAML::Emitter emitter;
    emit(doc, emitter);
    out << emitter.c_str() << std::endl;
}

capiocl::engine::Engine *
capiocl::document::makeEngine(const jsoncons::json &doc,
                              const configuration::CapioClConfiguration *config,
                              configuration::CapioClConfiguration &runtime) {
    const bool has_file = doc.contains("configuration");
    std::string load_file = "true";
    if (config != nullptr) {
        config->getParameter("capiocl.load_configuration_file", &load_file, load_file);
    }
    const bool load = has_file && load_file != "false";
    if (load) {
        const auto toml_config_path = doc["configuration"].as<std::string>();
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Using TOML configuration file: %s",
                         toml_config_path.c_str());
        runtime.load(toml_config_path);
    }
    if (config != nullptr) {
        for (const auto &[key, value] : config->config) {
            runtime.config[key] = value;
        }
    }
    auto engine = config == nullptr && !load ? new engine::Engine(true) : new engine::Engine(runtime);
    if (has_file) {
        engine->_configuration_file = doc["configuration"].as<std::string>();
    }
    return engine;
}
