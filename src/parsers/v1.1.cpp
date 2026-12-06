#include "calf/StdOutLogger.h"
#include "calf/StlLogger.h"
#include "capio_cl_json_schemas.hpp"
#include "capiocl.hpp"
#include "capiocl/engine.h"
#include "capiocl/parser.h"
#include "document.h"

capiocl::engine::Engine *capiocl::parser::Parser::available_parsers::parse_v1_1(
    const std::filesystem::path &source, const std::filesystem::path &resolve_prefix,
    bool store_only_in_memory, const configuration::CapioClConfiguration *config) {

    START_LOG(calf_current_tid(), "call()");

    // ---- Load document ----
    const jsoncons::json doc = document::load(source);
    validate_json(doc, schema_v1_1);

    // ---- CAPIO-CL TOML CONFIGURATION: the file named by the document, then the caller's ----
    configuration::CapioClConfiguration runtime;
    const bool has_file   = doc.contains("configuration");
    // a tool which only reads documents can ask not to load the TOML file they name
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

    // ---- workflow name ----
    std::string workflow_name = doc["name"].as<std::string>();
    // the name of the document wins over the TOML file: only the caller overrides it
    if (config != nullptr) {
        config->getParameter("capiocl.workflow_name", &workflow_name, workflow_name);
    }
    engine->setWorkflowName(workflow_name);
    UPDATE_CALF_WORKFLOW_NAME(workflow_name);
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Parsing configuration for workflow: %s",
                     workflow_name.c_str());

    // ---- IO_Graph ----
    for (const auto &app : doc["IO_Graph"].array_range()) {
        std::string app_name = app["name"].as<std::string>();
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Parsing config for app: %s", app_name.c_str());

        // ---- input_stream ----
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Parsing input_stream for app: %s", app_name.c_str());
        for (const auto &itm : app["input_stream"].array_range()) {
            auto file_path = resolve(itm.as<std::string>(), resolve_prefix);
            engine->newFile(file_path);
            engine->addConsumer(file_path, app_name);
        }

        // ---- output_stream ----
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Parsing output_stream for app: %s",
                         app_name.c_str());
        for (const auto &itm : app["output_stream"].array_range()) {
            auto file_path = resolve(itm.as<std::string>(), resolve_prefix);
            engine->newFile(file_path);
            engine->addProducer(file_path, app_name);
        }

        // ---- streaming ----
        if (app.contains("streaming")) {
            CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Parsing streaming section for app: %s",
                             app_name.c_str());
            for (const auto &stream_item : app["streaming"].array_range()) {
                bool is_file = true;
                std::vector<std::filesystem::path> streaming_names;
                std::vector<std::filesystem::path> file_deps;
                std::string commit_rule;
                std::string fire_rule;
                long int n_close = 0;
                int64_t n_files  = 0;

                if (stream_item.contains("name")) {
                    for (const auto &nm : stream_item["name"].array_range()) {
                        auto nm_resolved = resolve(nm.as<std::string>(), resolve_prefix);
                        streaming_names.push_back(nm_resolved);
                    }
                } else {
                    // At this point we have dirname, as either name or dirname is required
                    // This is checked by the JSON schema validation phase
                    is_file = false;
                    for (const auto &nm : stream_item["dirname"].array_range()) {
                        auto nm_resolved = resolve(nm.as<std::string>(), resolve_prefix);
                        streaming_names.push_back(nm_resolved);
                    }
                }

                // Commit rule (optional)
                if (stream_item.contains("committed")) {
                    auto committed = stream_item["committed"].as<std::string>();
                    auto pos       = committed.find(':');
                    if (pos != std::string::npos) {
                        // If we reach here, we are certain that the commit rule is on_close
                        // as the json schema enforces the rule that the :n is allowed only for
                        // the on_close commit rule.

                        size_t num_len;
                        std::string count_str = committed.substr(pos + 1);
                        n_close               = std::stoi(count_str, &num_len);

                        // clean up committed
                        committed = committed.substr(0, pos);
                    }

                    commit_rule = committed;

                    if (commit_rule == commitRules::ON_FILE) {
                        for (const auto &dep : stream_item["file_deps"].array_range()) {
                            auto dep_resolved = resolve(dep.as<std::string>(), resolve_prefix);
                            file_deps.push_back(dep_resolved);
                        }
                    }
                } else {
                    commit_rule = commitRules::ON_TERMINATION;
                }

                // Firing rule (optional)
                if (stream_item.contains("mode")) {
                    fire_rule = stream_item["mode"].as<std::string>();
                } else {
                    fire_rule = fireRules::NO_UPDATE;
                }

                // n_files (optional)
                if (stream_item.contains("n_files") && !is_file) {
                    n_files = stream_item["n_files"].as<int64_t>();
                }

                for (auto &path : streaming_names) {
                    if (n_files != 0) {
                        engine->setDirectoryFileCount(path, n_files);
                    }
                    if (is_file) {
                        engine->setFile(path);
                    } else {
                        engine->setDirectory(path);
                    }

                    engine->setCommitRule(path, commit_rule);
                    engine->setFireRule(path, fire_rule);
                    engine->setCommitedCloseNumber(path, n_close);
                    engine->setFileDeps(path, file_deps);
                }
            }
        }
    }

    // ---- permanent ----
    if (doc.contains("permanent")) {
        for (const auto &item : doc["permanent"].array_range()) {
            std::filesystem::path path = resolve(item.as<std::string>(), resolve_prefix);
            engine->newFile(path);
            engine->setPermanent(path, true);
        }
    }

    // ---- exclude ----
    if (doc.contains("exclude")) {
        for (const auto &item : doc["exclude"].array_range()) {
            std::filesystem::path path = resolve(item.as<std::string>(), resolve_prefix);
            engine->newFile(path);
            engine->setExclude(path, true);
        }
    }

    // ---- storage ----
    if (doc.contains("storage")) {
        const auto &storage = doc["storage"];

        if (storage.contains("memory")) {
            for (const auto &f : storage["memory"].array_range()) {
                std::string file_str = f.as<std::string>();
                engine->setStoreFileInMemory(file_str);
            }
        } else {
            CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING, "No MEM storage section found");
        }

        if (storage.contains("fs")) {
            for (const auto &f : storage["fs"].array_range()) {
                std::string file_str = f.as<std::string>();
                engine->setStoreFileInFileSystem(file_str);
            }
        } else {
            CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING, "No FS storage section found");
        }
    } else {
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING, "No STORAGE storage section found");
    }

    // ---- Store only in memory ----
    if (store_only_in_memory) {
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Storing all files in memory");
        engine->setAllStoreInMemory();
    }

    LOG("parsed v1.1 source=%s workflow=%s entries=%zu memory_only=%d", source.string().c_str(),
        workflow_name.c_str(), engine->size(), static_cast<int>(store_only_in_memory));
    return engine;
}
