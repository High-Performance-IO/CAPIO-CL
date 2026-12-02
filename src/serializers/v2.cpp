#include <algorithm>
#include <fstream>
#include <jsoncons/json.hpp>
#include <unordered_set>

#include "calf/StdOutLogger.h"
#include "calf/StlLogger.h"
#include "capio_cl_json_schemas.hpp"
#include "capiocl.hpp"
#include "capiocl/engine.h"
#include "capiocl/parser.h"
#include "capiocl/serializer.h"
#include "document.h"

namespace {

jsoncons::ojson stringArray(const std::vector<std::string> &values) {
    jsoncons::ojson array = jsoncons::ojson::array();
    for (const auto &value : values) {
        array.push_back(value);
    }
    return array;
}

using Aliases = std::map<std::string, std::vector<std::filesystem::path>>;

/// @brief Replace the dependencies forming a whole alias with the name of the alias
std::vector<std::string> dependencyReferences(const std::vector<std::filesystem::path> &deps,
                                              const Aliases &aliases) {
    std::vector<std::string> references;
    auto remaining = deps;
    for (const auto &[name, paths] : aliases) {
        const auto is_dependency = [&remaining](const auto &path) {
            return std::find(remaining.begin(), remaining.end(), path) != remaining.end();
        };
        if (!std::all_of(paths.begin(), paths.end(), is_dependency)) {
            continue;
        }
        for (const auto &path : paths) {
            remaining.erase(std::remove(remaining.begin(), remaining.end(), path), remaining.end());
        }
        references.push_back(name);
    }
    for (const auto &dep : remaining) {
        references.push_back(dep.string());
    }
    return references;
}

/// @brief Build the v2 rule describing an entry
jsoncons::ojson toRule(const capiocl::engine::CapioCLEntry &entry, const Aliases &aliases) {
    jsoncons::ojson rule = jsoncons::ojson::object();

    // entries that are only excluded use the short form
    auto defaults     = capiocl::engine::CapioCLEntry();
    defaults.excluded = true;
    if (defaults == entry && entry.file_dependencies.empty()) {
        rule["exclude"] = true;
        return rule;
    }

    if (entry.excluded) {
        rule["exclude"] = true;
    }
    rule["type"]      = entry.is_file ? "file" : "dir";
    rule["producers"] = stringArray(entry.producers);
    rule["consumers"] = stringArray(entry.consumers);

    jsoncons::ojson streaming = jsoncons::ojson::object();
    if (entry.commit_on_close_count > 0) {
        if (entry.commit_rule != capiocl::commitRules::ON_CLOSE) {
            CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING,
                             "Commit rule is not ON_CLOSE but close count > 0. Using ON_CLOSE");
        }
        streaming["commit"] = std::string(capiocl::commitRules::ON_CLOSE) + ":" +
                              std::to_string(entry.commit_on_close_count);
    } else if (entry.commit_rule == capiocl::commitRules::ON_N_FILES) {
        streaming["commit"] = "n_files";
    } else {
        streaming["commit"] = entry.commit_rule;
    }
    // counts computed by the engine are computed again when parsing: only keep the fixed ones
    if (entry.commit_rule == capiocl::commitRules::ON_N_FILES ||
        (!entry.is_file && !entry.enable_directory_count_update)) {
        streaming["n_files"] = static_cast<int64_t>(entry.directory_children_count);
    }
    if (entry.commit_rule == capiocl::commitRules::ON_FILE || !entry.file_dependencies.empty()) {
        streaming["file_deps"] =
            stringArray(dependencyReferences(entry.file_dependencies, aliases));
    }
    streaming["mode"] = entry.fire_rule;
    rule["streaming"] = std::move(streaming);

    jsoncons::ojson storage = jsoncons::ojson::object();
    storage["media"]        = entry.store_in_memory ? "memory" : "fs";
    storage["permanent"]    = entry.permanent;
    if (entry.crypto.isEnabled()) {
        // environment references are written as they are: secrets never reach the file
        jsoncons::ojson crypto = jsoncons::ojson::object();
        crypto["algorithm"]    = entry.crypto.getRawAlgorithm();
        crypto["block_size"]   = static_cast<int64_t>(entry.crypto.getBlockSize());
        if (!entry.crypto.getRawKey().empty()) {
            crypto["key"] = entry.crypto.getRawKey();
        }
        storage["crypto"] = std::move(crypto);
    }
    if (!entry.home_node.empty()) {
        storage["home_node"] = entry.home_node;
    }
    rule["storage"] = std::move(storage);

    return rule;
}

} // namespace

void capiocl::serializer::Serializer::available_serializers::serialize_v2(
    const engine::Engine &engine, const std::filesystem::path &filename, const bool compress) {
    START_LOG(calf_current_tid(), "call()");
    UPDATE_CALF_WORKFLOW_NAME(engine.getWorkflowName());

    auto files = engine._capio_cl_entries;
    if (compress) {
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING, "Using configuration compression to directories!");
        decltype(files) compressed;
        for (const auto &[path, source] : compressedPaths(engine)) {
            compressed.emplace(path, files.at(source));
        }
        files = std::move(compressed);
    }

    const auto aliases = engine.getAliases();

    // A path or member spelled like an alias would be read back as that alias
    for (const auto &[name, paths] : aliases) {
        bool ambiguous = files.find(name) != files.end();
        for (const auto &path : paths) {
            ambiguous = ambiguous || aliases.find(path.string()) != aliases.end();
        }
        if (ambiguous) {
            throw SerializerException("Alias name is also used as a path: " + name);
        }
    }

    // Rules keyed by path, or by alias when all of its paths share the same rule
    std::map<std::string, capiocl::engine::CapioCLEntry> rules;
    std::unordered_set<std::string> grouped;
    for (const auto &[name, paths] : aliases) {
        const auto first     = files.find(paths.front().string());
        const auto same_rule = [&](const auto &path) {
            const auto file = files.find(path.string());
            return file != files.end() && grouped.count(path.string()) == 0 &&
                   first->second == file->second;
        };
        if (first == files.end() || !std::all_of(paths.begin(), paths.end(), same_rule)) {
            continue;
        }
        rules.emplace(name, first->second);
        for (const auto &path : paths) {
            grouped.insert(path.string());
        }
    }
    for (const auto &[path, entry] : files) {
        if (grouped.count(path) == 0) {
            rules.emplace(path, entry);
        }
    }

    jsoncons::ojson graph = jsoncons::ojson::array();
    for (const auto &[target, entry] : rules) {
        jsoncons::ojson item = jsoncons::ojson::object();
        item[target]         = toRule(entry, aliases);
        graph.push_back(std::move(item));
    }

    jsoncons::ojson doc = jsoncons::ojson::object();
    doc["version"]      = CAPIO_CL_VERSION::V2;
    doc["name"]         = engine.getWorkflowName();
    if (!engine._document_configuration.empty()) {
        auto block = jsoncons::ojson::parse(engine._document_configuration);
        // paths are written already resolved: a prefix would be applied to them twice
        block.erase("resolve_path");
        if (!block.empty()) {
            doc["configuration"] = std::move(block);
        }
    }
    if (!aliases.empty()) {
        jsoncons::ojson block = jsoncons::ojson::object();
        for (const auto &[name, paths] : aliases) {
            std::vector<std::string> members;
            for (const auto &path : paths) {
                members.push_back(path.string());
            }
            block[name] = stringArray(members);
        }
        doc["aliases"] = std::move(block);
    }
    doc["graph"] = std::move(graph);

    // Do not write files that could not be parsed back
    try {
        parser::Parser::validate_json(jsoncons::json::parse(doc.to_string()), schema_v2);
    } catch (const parser::ParserException &) {
        throw SerializerException("Engine content cannot be expressed in CAPIO-CL 2.0");
    }

    std::ofstream out(filename);
    if (!out.is_open()) {
        LOG("failed to open serialization output=%s", filename.string().c_str());
        throw SerializerException("Failed to open output file: " + filename.string());
    }
    if (document::isYamlPath(filename)) {
        document::writeYaml(doc, out);
    } else {
        out << jsoncons::pretty_print(doc) << std::endl;
    }
    if (!out.good()) {
        throw SerializerException("Failed to write output file: " + filename.string());
    }
    LOG("serialized v2 workflow=%s output=%s entries=%zu", engine.getWorkflowName().c_str(),
        filename.string().c_str(), files.size());
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Configuration serialized to %s",
                     filename.string().c_str());
}
