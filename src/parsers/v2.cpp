#include <algorithm>
#include <cctype>
#include <map>

#include "calf/StdOutLogger.h"
#include "calf/StlLogger.h"
#include "capio_cl_json_schemas.hpp"
#include "capiocl.hpp"
#include "capiocl/configuration.h"
#include "capiocl/engine.h"
#include "capiocl/environment.h"
#include "capiocl/parser.h"
#include "document.h"

namespace {

/// @brief Read a list of application names, without whitespace and duplicates
std::vector<std::string> applications(const jsoncons::json &rule, const char *key) {
    std::vector<std::string> names;
    if (!rule.contains(key)) {
        return names;
    }
    for (const auto &item : rule[key].array_range()) {
        auto name = item.as<std::string>();
        name.erase(std::remove_if(name.begin(), name.end(),
                                  [](const unsigned char c) { return std::isspace(c); }),
                   name.end());
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    }
    return names;
}

/// @brief Flatten the configuration block into the keys used by a TOML configuration file
void flatten(const jsoncons::json &block, const std::string &prefix,
             std::unordered_map<std::string, std::string> &keys) {
    for (const auto &member : block.object_range()) {
        const auto key = prefix + "." + std::string(member.key());
        if (member.value().is_object()) {
            flatten(member.value(), key, keys);
        } else {
            keys[key] = member.value().as<std::string>();
        }
    }
}

/// @brief Read the crypto field. Environment references are checked but kept unresolved.
capiocl::engine::CryptoConfig cryptoConfig(const jsoncons::json &crypto) {
    if (crypto.is_bool()) {
        return {};
    }
    try {
        if (crypto.is_string()) {
            return capiocl::engine::CryptoConfig(crypto.as<std::string>());
        }
        return capiocl::engine::CryptoConfig(crypto["algorithm"].as<std::string>(),
                                             crypto["block_size"].as<int64_t>(),
                                             crypto.get_value_or<std::string>("key", ""));
    } catch (const std::invalid_argument &e) {
        throw capiocl::parser::ParserException(std::string("Invalid crypto section: ") + e.what());
    }
}

} // namespace

capiocl::engine::Engine *capiocl::parser::Parser::available_parsers::parse_v2(
    const std::filesystem::path &source, const std::filesystem::path &resolve_prefix,
    bool store_only_in_memory, const configuration::CapioClConfiguration *config) {

    START_LOG(calf_current_tid(), "call()");

    const auto doc = document::load(source);
    if (doc.is_object() && doc.contains("configuration") && doc["configuration"].is_string()) {
        throw ParserException("In CAPIO-CL 2.0 configuration is a block of runtime parameters, "
                              "not the path of a TOML file");
    }
    validate_json(doc, schema_v2);

    // ---- runtime configuration ----
    // The parameters of the document, overridden by those provided by the caller
    configuration::CapioClConfiguration runtime;
    const bool has_block = doc.contains("configuration");
    if (has_block) {
        flatten(doc["configuration"], "capiocl", runtime.config);
    }
    if (config != nullptr) {
        for (const auto &[key, value] : config->config) {
            runtime.config[key] = value;
        }
    }

    auto engine = std::unique_ptr<engine::Engine>(
        config == nullptr && !has_block ? new engine::Engine(true) : new engine::Engine(runtime));
    if (has_block) {
        engine->_document_configuration = doc["configuration"].to_string();
    }

    std::string prefix, memory_only;
    runtime.getParameter("capiocl.resolve_path", &prefix, resolve_prefix.string());
    runtime.getParameter("capiocl.store_all_in_memory", &memory_only,
                         store_only_in_memory ? "true" : "false");

    // ---- workflow name ----
    std::string workflow_name = doc["name"].as<std::string>();
    if (config != nullptr) {
        config->getParameter("capiocl.workflow_name", &workflow_name, workflow_name);
    }
    engine->setWorkflowName(workflow_name);
    UPDATE_CALF_WORKFLOW_NAME(workflow_name);
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Parsing configuration for workflow: %s",
                     workflow_name.c_str());

    // ---- aliases ----
    std::map<std::string, std::vector<std::filesystem::path>> aliases;
    if (doc.contains("aliases")) {
        for (const auto &member : doc["aliases"].object_range()) {
            auto &paths = aliases[std::string(member.key())];
            for (const auto &item : member.value().array_range()) {
                const auto file = item.as<std::string>();
                if (doc["aliases"].contains(file)) {
                    throw ParserException("Aliases cannot reference other aliases: " + file);
                }
                paths.push_back(resolve(file, prefix));
            }
        }
    }
    for (const auto &[name, paths] : aliases) {
        engine->setAlias(name, paths);
    }

    // A reference is either the name of an alias, or a path
    const auto expand = [&](const std::string &reference) {
        if (const auto alias = aliases.find(reference); alias != aliases.end()) {
            return alias->second;
        }
        return std::vector<std::filesystem::path>{resolve(reference, prefix)};
    };

    // ---- graph ----
    // Sorted by path, so that directories are inserted before their content and count it
    std::map<std::string, engine::CapioCLEntry> entries;
    for (const auto &item : doc["graph"].array_range()) {
        const auto &member = *item.object_range().begin();
        const auto target  = std::string(member.key());
        const auto &rule   = member.value();

        engine::CapioCLEntry entry;
        entry.producers = applications(rule, "producers");
        entry.consumers = applications(rule, "consumers");
        entry.excluded  = rule.get_value_or<bool>("exclude", false);
        entry.is_file   = rule.get_value_or<std::string>("type", "file") == "file";

        if (rule.contains("streaming")) {
            const auto &streaming = rule["streaming"];
            auto commit =
                streaming.get_value_or<std::string>("commit", commitRules::ON_TERMINATION);
            if (const auto pos = commit.find(':'); pos != std::string::npos) {
                // the schema only allows a count on on_close
                entry.commit_on_close_count = std::stol(commit.substr(pos + 1));
                commit                      = commit.substr(0, pos);
            }
            entry.commit_rule =
                commit == "n_files" ? commitRules::ON_N_FILES : commitRules::sanitize(commit);
            // as in V1.1, a streaming section without mode means no_update
            entry.fire_rule = streaming.get_value_or<std::string>("mode", fireRules::NO_UPDATE);
            if (streaming.contains("n_files")) {
                entry.directory_children_count      = streaming["n_files"].as<int64_t>();
                entry.enable_directory_count_update = false;
            }
            if (streaming.contains("file_deps")) {
                auto &deps = entry.file_dependencies;
                for (const auto &item : streaming["file_deps"].array_range()) {
                    for (const auto &dep : expand(item.as<std::string>())) {
                        if (std::find(deps.begin(), deps.end(), dep) == deps.end()) {
                            deps.push_back(dep);
                        }
                    }
                }
            }
        }

        if (rule.contains("storage")) {
            const auto &storage   = rule["storage"];
            entry.store_in_memory = storage.get_value_or<std::string>("media", "fs") == "memory";
            entry.permanent       = storage.get_value_or<bool>("permanent", false);
            entry.home_node       = storage.get_value_or<std::string>("home_node", "");
            if (storage.contains("crypto")) {
                entry.crypto = cryptoConfig(storage["crypto"]);
                if (entry.crypto.hasLiteralKey()) {
                    // the key itself is not printed
                    CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING,
                                     "Crypto key of %s is written in clear text. Use a ${NAME} "
                                     "environment reference instead",
                                     target.c_str());
                }
            }
        }

        for (const auto &path : expand(target)) {
            if (!entries.emplace(path.string(), entry).second) {
                throw ParserException("Path declared more than once in graph: " + path.string());
            }
        }
    }

    for (const auto &[path, entry] : entries) {
        engine->_setEntry(path, entry);
    }
    // Dependencies without a rule of their own get an entry once all the rules are known
    for (const auto &[path, entry] : entries) {
        for (const auto &dependency : entry.file_dependencies) {
            engine->newFile(dependency);
        }
    }

    // ---- Store only in memory ----
    if (memory_only == "true") {
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Storing all files in memory");
        engine->setAllStoreInMemory();
    }

    LOG("parsed v2 source=%s workflow=%s entries=%zu memory_only=%d", source.string().c_str(),
        workflow_name.c_str(), engine->size(), static_cast<int>(memory_only == "true"));
    return engine.release();
}
