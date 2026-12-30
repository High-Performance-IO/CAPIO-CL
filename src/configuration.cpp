#include <stdexcept>
#include <string>
#include <utility>

#include "calf/StdOutLogger.h"
#include "calf/StlLogger.h"
#include "capiocl/configuration.h"
#include "environment.h"
#include "toml++/toml.hpp"

capiocl::configuration::CapioClConfiguration::CapioClConfiguration(
    std::unordered_map<std::string, std::string> config)
    : config(std::move(config)) {}

void load_config_to_memory(const toml::table &tbl,
                           std::unordered_map<std::string, std::string> &map,
                           const std::string &origin, const std::string &prefix = "") {
    START_LOG(calf_current_tid(), "call()");
    for (const auto &[key, value] : tbl) {
        std::string full_key;
        if (prefix.empty()) {
            full_key = std::string{key.str()};
        } else {
            full_key = prefix + "." + std::string{key.str()};
        }

        if (value.is_table()) {
            load_config_to_memory(*value.as_table(), map, origin, full_key);
        } else {
            if (value.is_string()) {
                map[full_key] =
                    capiocl::environment::expand(value.as_string()->get(), full_key, origin);
            } else if (value.is_boolean()) {
                if (value.as_boolean()->get()) {
                    map[full_key] = "true";
                } else {
                    map[full_key] = "false";
                }
            } else {
                map[full_key] = std::to_string(value.as_integer()->get());
            }
        }
    }
}

void capiocl::configuration::CapioClConfiguration::loadDefaults() {
    START_LOG(calf_current_tid(), "call()");
    this->set(defaults::DEFAULT_MONITOR_MCAST_IP);
    this->set(defaults::DEFAULT_MONITOR_MCAST_PORT);
    this->set(defaults::DEFAULT_MONITOR_HOMENODE_IP);
    this->set(defaults::DEFAULT_MONITOR_HOMENODE_PORT);
    this->set(defaults::DEFAULT_MONITOR_MCAST_DELAY);
    this->set(defaults::DEFAULT_MONITOR_FS_ENABLED);
    this->set(defaults::DEFAULT_MONITOR_FS_METADATA_DIR);
    this->set(defaults::DEFAULT_MONITOR_FS_ROOT);
    this->set(defaults::DEFAULT_MONITOR_MCAST_ENABLED);
    this->set(defaults::DEFAULT_API_MULTICAST_PORT);
    this->set(defaults::DEFAULT_API_MULTICAST_IP);
    LOG("loaded configuration defaults parameters=%zu", config.size());
}

void capiocl::configuration::CapioClConfiguration::set(const std::string &key, std::string value) {
    START_LOG(calf_current_tid(), "call()");
    config[key] = std::move(value);
}

void capiocl::configuration::CapioClConfiguration::set(const ConfigurationEntry &entry) {
    START_LOG(calf_current_tid(), "call()");
    this->set(entry.k, entry.v);
}

void capiocl::configuration::CapioClConfiguration::load(const std::filesystem::path &path) {
    START_LOG(calf_current_tid(), "call()");
    LOG("loading configuration path=%s", path.string().c_str());
    if (path.empty()) {
        throw CapioClConfigurationException("Empty pathname!");
    }

    toml::table tbl;
    try {
        tbl = toml::parse_file(path.string());
    } catch (const toml::parse_error &err) {
        LOG("failed to parse configuration path=%s error=%s", path.string().c_str(), err.what());
        throw CapioClConfigurationException(err.what());
    }

    // copy into the local configuration the parameter from the toml config file
    std::unordered_map<std::string, std::string> loaded;
    try {
        load_config_to_memory(tbl, loaded, path.string());
    } catch (const std::runtime_error &err) {
        LOG("failed to expand environment variables path=%s error=%s", path.string().c_str(),
            err.what());
        throw CapioClConfigurationException(err.what());
    }
    for (auto &[key, value] : loaded) {
        config[key] = std::move(value);
    }
    LOG("loaded configuration path=%s parameters=%zu", path.string().c_str(), config.size());
}

void capiocl::configuration::CapioClConfiguration::getParameter(const std::string &key, int *value,
                                                                int def_value) const {
    START_LOG(calf_current_tid(), "call()");
    if (config.find(key) != config.end()) {
        *value = std::stoi(config.at(key));
    } else {
        *value = def_value;
    }
}

void capiocl::configuration::CapioClConfiguration::getParameter(
    const std::string &key, std::string *value, const std::string &def_value) const {
    START_LOG(calf_current_tid(), "call()");
    if (config.find(key) != config.end()) {
        *value = config.at(key);
    } else {
        *value = def_value;
    }
}
capiocl::configuration::CapioClConfigurationException::CapioClConfigurationException(
    const std::string &msg)
    : message(msg) {
    START_LOG(calf_current_tid(), "call()");
    UPDATE_CALF_WORKFLOW_NAME("");
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_ERROR, "%s", msg.c_str());
}
