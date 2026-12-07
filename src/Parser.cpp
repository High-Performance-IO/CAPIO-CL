#include <filesystem>

#include "calf/StdOutLogger.h"
#include "calf/StlLogger.h"
#include "capio_cl_json_schemas.hpp"
#include "capiocl.hpp"
#include "capiocl/configuration.h"
#include "capiocl/engine.h"
#include "capiocl/parser.h"
#include "document.h"

capiocl::parser::ParserException::ParserException(const std::string &msg) : message(msg) {
    START_LOG(calf_current_tid(), "call()");
    UPDATE_CALF_WORKFLOW_NAME("");
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_ERROR, "%s", msg.c_str());
}

jsoncons::jsonschema::json_schema<jsoncons::json>
capiocl::parser::Parser::loadSchema(const char *data) {
    START_LOG(calf_current_tid(), "call()");
    return jsoncons::jsonschema::make_json_schema(jsoncons::json::parse(data));
}

std::filesystem::path capiocl::parser::Parser::resolve(std::filesystem::path path,
                                                       const std::filesystem::path &prefix) {
    START_LOG(calf_current_tid(), "call()");
    UPDATE_CALF_WORKFLOW_NAME("");
    if (prefix.empty()) {
        return path;
    }

    if (path.is_absolute()) {
        return path;
    }

    auto resolved = prefix / path;
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING, "Path %s IS RELATIVE! Resolved to: %s", path.c_str(),
                     resolved.c_str());

    return resolved;
}

void capiocl::parser::Parser::validate_json(const jsoncons::json &doc, const char *str_schema) {
    START_LOG(calf_current_tid(), "call()");
    jsoncons::jsonschema::json_schema<jsoncons::json> schema = loadSchema(str_schema);
    try {
        // throws jsoncons::jsonschema::validation_error on failure
        schema.validate(doc);
    } catch (const jsoncons::jsonschema::validation_error &e) {
        LOG("JSON validation failed error=%s", e.what());
        UPDATE_CALF_WORKFLOW_NAME("");
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_ERROR, "%s", e.what());
        throw ParserException("JSON validation failed!");
    }
}

const std::vector<capiocl::parser::Parser::Release> &capiocl::parser::Parser::releases() {
    static const std::vector<Release> all = {
        {CAPIO_CL_VERSION::V1, schema_v1, &available_parsers::parse_v1},
        {CAPIO_CL_VERSION::V1_1, schema_v1_1, &available_parsers::parse_v1_1},
        {CAPIO_CL_VERSION::V2, schema_v2, &available_parsers::parse_v2},
    };
    return all;
}

std::vector<std::string> capiocl::parser::Parser::getVersions() {
    std::vector<std::string> versions;
    for (const auto &release : releases()) {
        versions.emplace_back(release.version);
    }
    return versions;
}

std::string capiocl::parser::Parser::getDeclaredVersion(const std::filesystem::path &source) {
    START_LOG(calf_current_tid(), "call()");
    jsoncons::json doc;
    try {
        doc = document::load(source);
    } catch (const jsoncons::json_exception &e) {
        LOG("failed to decode JSON source=%s error=%s", source.string().c_str(), e.what());
        throw;
    }
    if (!doc.is_object() || !doc.contains("version")) {
        return CAPIO_CL_VERSION::V1;
    }
    return doc["version"].as<std::string>();
}

bool capiocl::parser::Parser::validate(const std::filesystem::path &source,
                                       const std::string &version, std::string *reason) {
    START_LOG(calf_current_tid(), "call()");
    const auto fail = [reason](const std::string &why) {
        if (reason != nullptr) {
            *reason = why;
        }
        return false;
    };

    const char *schema = nullptr;
    for (const auto &release : releases()) {
        if (version == release.version) {
            schema = release.schema;
        }
    }
    if (schema == nullptr) {
        return fail("unknown CAPIO-CL version " + version);
    }

    try {
        loadSchema(schema).validate(document::load(source));
    } catch (const jsoncons::jsonschema::validation_error &e) {
        return fail(e.what());
    } catch (const std::exception &e) {
        return fail(e.what());
    }
    return true;
}

capiocl::engine::Engine *
capiocl::parser::Parser::parse(const configuration::CapioClConfiguration &config) {

    START_LOG(calf_current_tid(), "call()");

    std::string source, resolve_prefix, store_only_in_memory, dynamic_api_enabled;
    config.getParameter("capiocl.config_path", &source, "");
    config.getParameter("capiocl.resolve_path", &resolve_prefix, "");
    config.getParameter("capiocl.store_all_in_memory", &store_only_in_memory, "false");
    config.getParameter("capiocl.dynamic_api.enabled", &dynamic_api_enabled, "false");

    LOG("parse requested source=%s resolve_prefix=%s memory_only=%s", source.c_str(),
        resolve_prefix.c_str(), store_only_in_memory.c_str());

    if (source.empty()) {
        auto *engine = new engine::Engine(config);
        if (store_only_in_memory == "true") {
            engine->setAllStoreInMemory();
        }
        if (dynamic_api_enabled == "true") {
            engine->startApiServer();
        }
        return engine;
    }

    const std::string capio_cl_release = getDeclaredVersion(source);

    UPDATE_CALF_WORKFLOW_NAME("");
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Parsing CAPIO-CL config file for version:  %s",
                     capio_cl_release.c_str());

    engine::Engine *engine = nullptr;
    for (const auto &release : releases()) {
        if (capio_cl_release == release.version) {
            engine = release.parse(source, resolve_prefix, store_only_in_memory == "true", &config);
            break;
        }
    }
    if (engine == nullptr) {
        LOG("unsupported specification version=%s source=%s", capio_cl_release.c_str(),
            source.c_str());
        throw ParserException("Invalid CAPIO-CL specification version!");
    }

    // a document may enable the API too: ask the configuration the engine ended up with
    engine->configuration.getParameter("capiocl.dynamic_api.enabled", &dynamic_api_enabled,
                                       "false");
    if (dynamic_api_enabled == "true") {
        engine->startApiServer();
    }
    return engine;
}

capiocl::engine::Engine *
capiocl::parser::Parser::makeEngine(const jsoncons::json &doc,
                                    const configuration::CapioClConfiguration *config,
                                    configuration::CapioClConfiguration &runtime) {
    const bool has_file   = doc.contains("configuration");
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
    auto engine =
        config == nullptr && !load ? new engine::Engine(true) : new engine::Engine(runtime);
    if (has_file) {
        engine->_configuration_file = doc["configuration"].as<std::string>();
    }
    return engine;
}
