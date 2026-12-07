#include <algorithm>
#include <fnmatch.h>
#include <memory>
#include <sstream>
#include <unordered_set>

#include "calf/StdOutLogger.h"
#include "calf/StlLogger.h"
#include "capiocl.hpp"
#include "capiocl/configuration.h"
#include "capiocl/engine.h"
#include "capiocl/monitor.h"

/// @brief Class to implement a shared mutex lock guard
template <typename SharedMutex> class shared_lock_guard {
  public:
    /// @brief Constructor: acquire semaphore shared
    explicit shared_lock_guard(SharedMutex &m) : mutex_(m) {
        START_LOG(calf_current_tid(), "call()");
        mutex_.lock_shared();
    }
    /// @brief Destructor: release resources
    ~shared_lock_guard() {
        START_LOG(calf_current_tid(), "call()");
        mutex_.unlock_shared();
    }

    shared_lock_guard(const shared_lock_guard &)            = delete;
    shared_lock_guard &operator=(const shared_lock_guard &) = delete;

  private:
    /// @brief Reference to mutex
    SharedMutex &mutex_;
};

namespace {
std::filesystem::path normalize_runtime_path(const std::filesystem::path &path) {
    return std::filesystem::absolute(path).lexically_normal();
}

} // namespace

void capiocl::engine::Engine::print() const {
    START_LOG(calf_current_tid(), "call()");
    UPDATE_CALF_WORKFLOW_NAME(workflow_name);
    // First message
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, " ");
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "Composition of expected CAPIO FS: ");

    // Table header lines
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "*%s*", std::string(134, '=').c_str());
    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "|%s|", std::string(134, ' ').c_str());

    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO,
                     "|     Parsed configuration file for workflow: \033[1;36m %s%s \033[0m |",
                     workflow_name.c_str(), std::string(86 - workflow_name.length(), ' ').c_str());

    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "|%s|", std::string(134, ' ').c_str());

    CALF_PRINT_COLOR(
        CALF_CLI_LEVEL_INFO,
        "|     File color legend:     \033[48;5;034m  \033[0m File stored in memory%s|",
        std::string(82, ' ').c_str());

    CALF_PRINT_COLOR(
        CALF_CLI_LEVEL_INFO,
        "|                            \033[48;5;172m  \033[0m File stored on file system%s|",
        std::string(77, ' ').c_str());

    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "|%s|", std::string(134, ' ').c_str());

    CALF_PRINT_COLOR(
        CALF_CLI_LEVEL_INFO, "|%s|%s|%s|%s|%s|%s|%s|%s|%s|", std::string(6, '=').c_str(),
        std::string(19, '=').c_str(), std::string(19, '=').c_str(), std::string(20, '=').c_str(),
        std::string(20, '=').c_str(), std::string(12, '=').c_str(), std::string(11, '=').c_str(),
        std::string(9, '=').c_str(), std::string(10, '=').c_str());

    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO,
                     "| Kind | Filename          | Producer step     | Consumer step      |  "
                     "Commit Rule       |  Fire Rule | Permanent | Exclude | n_files  |");

    CALF_PRINT_COLOR(
        CALF_CLI_LEVEL_INFO, "|%s|%s|%s|%s|%s|%s|%s|%s|%s|", std::string(6, '=').c_str(),
        std::string(19, '=').c_str(), std::string(19, '=').c_str(), std::string(20, '=').c_str(),
        std::string(20, '=').c_str(), std::string(12, '=').c_str(), std::string(11, '=').c_str(),
        std::string(9, '=').c_str(), std::string(10, '=').c_str());

    // Iterate over _locations
    for (auto &itm : _capio_cl_entries) {
        std::string color_preamble =
            itm.second.store_in_memory ? "\033[38;5;034m" : "\033[38;5;172m";
        std::string color_post = "\033[0m";

        std::string name_trunc = truncateLastN(itm.first, 12);
        std::string kind;
        if (itm.second.is_file) {
            kind = "F";
        } else {
            kind = "D";
        }

        std::ostringstream base_line;
        base_line << "|   " << color_preamble << kind << color_post << "  | " << color_preamble;
        base_line << name_trunc << color_post << std::setfill(' ');
        base_line << std::setw(20 - name_trunc.length()) << "| ";

        auto producers = itm.second.producers;
        auto consumers = itm.second.consumers;
        auto rowCount  = std::max(producers.size(), consumers.size());

        std::string n_files = std::to_string(itm.second.directory_children_count);
        if (itm.second.directory_children_count < 1) {
            n_files = "N.A.";
        }

        for (std::size_t i = 0; i <= rowCount; i++) {
            std::ostringstream line;

            if (i == 0) {
                line << base_line.str();
            } else {
                line << "|      |                   | ";
            }

            if (i < producers.size()) {
                auto prod1 = truncateLastN(producers.at(i), 12);
                line << prod1 << std::setfill(' ') << std::setw(20 - prod1.length()) << " | ";
            } else {
                line << std::setfill(' ') << std::setw(20) << " | ";
            }

            if (i < consumers.size()) {
                auto cons1 = truncateLastN(consumers.at(i), 12);
                line << " " << cons1 << std::setfill(' ') << std::setw(20 - cons1.length())
                     << " | ";
            } else {
                line << std::setfill(' ') << std::setw(21) << " | ";
            }

            if (i == 0) {
                std::string commit_rule = itm.second.commit_rule, fire_rule = itm.second.fire_rule;
                bool exclude = itm.second.excluded, permanent = itm.second.permanent;

                line << " " << commit_rule << std::setfill(' ');
                line << std::setw(20 - commit_rule.length()) << " | " << fire_rule;
                line << std::setfill(' ') << std::setw(13 - fire_rule.length()) << " | ";
                line << "    " << (permanent ? "YES" : "NO ") << "   |   ";
                line << (exclude ? "YES" : "NO ");
                line << "   | " << n_files << std::setw(10 - n_files.length()) << " |";
            } else {
                line << std::setfill(' ') << std::setw(20) << "|" << std::setfill(' ');
                line << std::setw(13) << "|" << std::setfill(' ') << std::setw(12) << "|";
                line << std::setfill(' ') << std::setw(10) << "|" << std::setw(11) << "|";
            }

            CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "%s", line.str().c_str());
        }

        CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, "*%s*", std::string(134, '~').c_str());
    }

    CALF_PRINT_COLOR(CALF_CLI_LEVEL_INFO, " ");
}

capiocl::engine::Engine::Engine(const bool use_default_settings) {
    START_LOG(calf_current_tid(), "call()");
    node_name = std::string(1024, '\0');
    gethostname(node_name.data(), node_name.size());
    node_name.resize(std::strlen(node_name.c_str()));

    this->workflow_name = CAPIO_CL_DEFAULT_WF_NAME;
    LOG("selected workflow name=%s source=default node=%s", workflow_name.c_str(),
        node_name.c_str());

    if (use_default_settings) {
        this->useDefaultConfiguration();
    }
}
capiocl::engine::Engine::Engine(const configuration::CapioClConfiguration &config) {
    START_LOG(calf_current_tid(), "call()");

    this->configuration = config;

    node_name = std::string(1024, '\0');
    gethostname(node_name.data(), node_name.size());
    node_name.resize(std::strlen(node_name.c_str()));

    this->configuration.getParameter("capiocl.workflow_name", &this->workflow_name,
                                     CAPIO_CL_DEFAULT_WF_NAME);
    LOG("selected workflow name=%s source=environment node=%s", workflow_name.c_str(),
        node_name.c_str());
    configureMonitorBackends();
}

void capiocl::engine::Engine::_newFile(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    if (_capio_cl_entries.find(path) == _capio_cl_entries.end()) {
        std::string commit = commitRules::ON_TERMINATION;
        std::string fire   = fireRules::UPDATE;

        // The path has no entry, so a key without a glob character matches it only through its
        // normalized form: those are in _normalized_aliases. Every other match is a pattern.
        std::string matchKey;
        size_t matchSize    = 0;
        const auto consider = [&](const std::string &key) {
            if (key.length() > matchSize) {
                matchSize = key.length();
                matchKey  = key;
            }
        };
        for (const auto &[pattern, normalized_pattern] : _glob_patterns) {
            if (fnmatch(pattern.c_str(), path.c_str(), FNM_NOESCAPE) == 0 ||
                fnmatch(normalized_pattern.c_str(), path.c_str(), FNM_NOESCAPE) == 0) {
                consider(pattern);
            }
        }
        if (const auto alias = _normalized_aliases.find(path.string());
            alias != _normalized_aliases.end()) {
            for (const auto &key : alias->second) {
                consider(key);
            }
        }

        CapioCLEntry entry;
        entry.commit_rule = commit;
        entry.fire_rule   = fire;

        if (matchSize > 0) {
            const auto &data = _capio_cl_entries.at(matchKey);

            // Duplicate CapioCLEntry object and register it to new resolved path
            // This is achieved by not using & operator
            entry = data;
            if (store_all_in_memory) {
                entry.store_in_memory = true;
            } else {
                entry.store_in_memory = data.store_in_memory;
            }
        } else {
            entry.store_in_memory = store_all_in_memory;
        }
        LOG("creating entry path=%s source=%s commit_rule=%s fire_rule=%s memory=%d",
            path.string().c_str(), matchSize > 0 ? matchKey.c_str() : "defaults",
            entry.commit_rule.c_str(), entry.fire_rule.c_str(),
            static_cast<int>(entry.store_in_memory));
        _capio_cl_entries.emplace(path, std::move(entry));
        _addToGlobIndex(path.string());
        this->compute_directory_entry_count(path);
    }
}

void capiocl::engine::Engine::_setEntry(const std::filesystem::path &path,
                                        const CapioCLEntry &entry) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }
    std::lock_guard lg(_shared_mutex);
    if (const auto [itm, inserted] = _capio_cl_entries.insert_or_assign(path, entry); inserted) {
        _addToGlobIndex(path.string());
        compute_directory_entry_count(path);
    }
    LOG("set entry path=%s", path.string().c_str());
}

void capiocl::engine::Engine::setHomeNodePolicy(const std::filesystem::path &path,
                                                const std::string &policy) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }
    std::lock_guard lg(_shared_mutex);
    _newFile(path);
    _capio_cl_entries.at(path).home_node = policy;
}

std::string capiocl::engine::Engine::getHomeNodePolicy(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return {};
    }
    std::lock_guard lg(_shared_mutex);
    _newFile(path);
    return _capio_cl_entries.at(path).home_node;
}

void capiocl::engine::Engine::setCryptoConfig(const std::filesystem::path &path,
                                              const CryptoConfig &crypto) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }
    std::lock_guard lg(_shared_mutex);
    _newFile(path);
    _capio_cl_entries.at(path).crypto = crypto;
}

capiocl::engine::CryptoConfig
capiocl::engine::Engine::getCryptoConfig(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return {};
    }
    std::lock_guard lg(_shared_mutex);
    _newFile(path);
    return _capio_cl_entries.at(path).crypto;
}

void capiocl::engine::Engine::setAlias(const std::string &name,
                                       const std::vector<std::filesystem::path> &paths) {
    START_LOG(calf_current_tid(), "call()");
    if (name.empty() || paths.empty()) {
        throw std::invalid_argument("An alias requires a name and at least one path");
    }
    std::lock_guard lg(_shared_mutex);
    _aliases[name] = paths;
    LOG("set alias name=%s paths=%zu", name.c_str(), paths.size());
}

std::map<std::string, std::vector<std::filesystem::path>>
capiocl::engine::Engine::getAliases() const {
    START_LOG(calf_current_tid(), "call()");
    shared_lock_guard slg(_shared_mutex);
    return _aliases;
}

bool capiocl::engine::Engine::_isGlobPattern(const std::string &path) {
    return path.find_first_of("*?[") != std::string::npos;
}

void capiocl::engine::Engine::_addToGlobIndex(const std::string &path) const {
    const auto normalized = normalize_runtime_path(path).string();
    if (_isGlobPattern(path)) {
        _glob_patterns[path] = normalized;
    } else if (normalized != path) {
        _normalized_aliases[normalized].push_back(path);
    }
}

void capiocl::engine::Engine::_removeFromGlobIndex(const std::string &path) const {
    if (_isGlobPattern(path)) {
        _glob_patterns.erase(path);
        return;
    }
    const auto normalized = normalize_runtime_path(path).string();
    if (const auto alias = _normalized_aliases.find(normalized);
        alias != _normalized_aliases.end()) {
        auto &keys = alias->second;
        keys.erase(std::remove(keys.begin(), keys.end(), path), keys.end());
        if (keys.empty()) {
            _normalized_aliases.erase(alias);
        }
    }
}

bool capiocl::engine::Engine::_isAppListed(const std::string &path, const std::string &app_name,
                                           std::vector<std::string> CapioCLEntry::*list) const {
    START_LOG(calf_current_tid(), "call()");
    const auto lists_app = [&](const CapioCLEntry &entry) {
        const auto &apps = entry.*list;
        return std::find(apps.begin(), apps.end(), app_name) != apps.end();
    };

    if (const auto itm = _capio_cl_entries.find(path);
        itm != _capio_cl_entries.end() && lists_app(itm->second)) {
        LOG("matched path=%s on its own entry application=%s", path.c_str(), app_name.c_str());
        return true;
    }
    for (const auto &[pattern, normalized] : _glob_patterns) {
        if (pattern != path && fnmatch(pattern.c_str(), path.c_str(), FNM_NOESCAPE) == 0 &&
            lists_app(_capio_cl_entries.at(pattern))) {
            LOG("matched path=%s pattern=%s application=%s", path.c_str(), pattern.c_str(),
                app_name.c_str());
            return true;
        }
    }
    return false;
}

void capiocl::engine::Engine::compute_directory_entry_count(
    const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (const auto parent = path.parent_path(); !parent.empty()) {
        if (const auto &entry = _capio_cl_entries.find(parent); entry != _capio_cl_entries.end()) {
            if (entry->second.enable_directory_count_update) {
                entry->second.directory_children_count++;
                entry->second.is_file = false;
                LOG("updated directory path=%s children=%ld", parent.string().c_str(),
                    entry->second.directory_children_count);
            } else {
                return;
            }
        }
    } else {
        return;
    }
}

bool capiocl::engine::Engine::contains(const std::filesystem::path &file) const {
    START_LOG(calf_current_tid(), "call()");
    shared_lock_guard slg(_shared_mutex);
    if (_capio_cl_entries.find(file) != _capio_cl_entries.end()) {
        return true;
    }
    return std::any_of(_glob_patterns.begin(), _glob_patterns.end(), [&](auto const &pattern) {
        return fnmatch(pattern.first.c_str(), file.c_str(), FNM_NOESCAPE) == 0;
    });
}

size_t capiocl::engine::Engine::size() const {
    START_LOG(calf_current_tid(), "call()");
    shared_lock_guard slg(_shared_mutex);
    return this->_capio_cl_entries.size();
}

void capiocl::engine::Engine::add(std::filesystem::path &path, std::vector<std::string> &producers,
                                  std::vector<std::string> &consumers,
                                  const std::string &commit_rule, const std::string &fire_rule,
                                  bool permanent, bool exclude,
                                  std::vector<std::filesystem::path> &dependencies) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }
    std::lock_guard lg(_shared_mutex);
    this->_newFile(path);

    CapioCLEntry &entry     = _capio_cl_entries.at(path);
    entry.producers         = producers;
    entry.consumers         = consumers;
    entry.commit_rule       = commit_rule;
    entry.fire_rule         = fire_rule;
    entry.permanent         = permanent;
    entry.excluded          = exclude;
    entry.file_dependencies = dependencies;
    LOG("configured entry path=%s producers=%zu consumers=%zu dependencies=%zu commit_rule=%s "
        "fire_rule=%s permanent=%d excluded=%d",
        path.string().c_str(), entry.producers.size(), entry.consumers.size(),
        entry.file_dependencies.size(), entry.commit_rule.c_str(), entry.fire_rule.c_str(),
        static_cast<int>(entry.permanent), static_cast<int>(entry.excluded));
}
void capiocl::engine::Engine::add(const std::filesystem::path &path,
                                  const CapioCLEntry &entry) const {
    START_LOG(calf_current_tid(), "call()");
    if (entry.commit_on_close_count < 0) {
        throw std::invalid_argument("ON_CLOSE threshold cannot be negative");
    }
    std::lock_guard lg(_shared_mutex);

    if (_capio_cl_entries.find(path) == _capio_cl_entries.end()) {
        _capio_cl_entries[path] = entry;
        _addToGlobIndex(path.string());
        LOG("inserted entry path=%s", path.string().c_str());
    } else {
        _capio_cl_entries[path] += entry;
        LOG("merged entry path=%s", path.string().c_str());
    }
}

void capiocl::engine::Engine::newFile(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::lock_guard lg(_shared_mutex);
    this->_newFile(path);
}

long capiocl::engine::Engine::getDirectoryFileCount(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return 0;
    }
    {
        shared_lock_guard slg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.directory_children_count;
        }
    }
    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return getDirectoryFileCount(path);
}

void capiocl::engine::Engine::addProducer(const std::filesystem::path &path,
                                          std::string &producer) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);

        producer.erase(remove_if(producer.begin(), producer.end(), isspace), producer.end());

        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            auto &vec = itm->second.producers;
            if (std::find(vec.begin(), vec.end(), producer) == vec.end()) {
                vec.emplace_back(producer);
                LOG("added producer path=%s producer=%s count=%zu", path.string().c_str(),
                    producer.c_str(), vec.size());
                return;
            } else {
                return;
            }
        }
    }

    this->newFile(path);
    this->addProducer(path, producer);
}

void capiocl::engine::Engine::addConsumer(const std::filesystem::path &path,
                                          std::string &consumer) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);
        consumer.erase(remove_if(consumer.begin(), consumer.end(), isspace), consumer.end());
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            auto &vec = itm->second.consumers;
            if (std::find(vec.begin(), vec.end(), consumer) == vec.end()) {
                vec.emplace_back(consumer);
                LOG("added consumer path=%s consumer=%s count=%zu", path.string().c_str(),
                    consumer.c_str(), vec.size());
            }
            return;
        }
    }

    this->newFile(path);
    this->addConsumer(path, consumer);
}

void capiocl::engine::Engine::addFileDependency(const std::filesystem::path &path,
                                                std::filesystem::path &file_dependency) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            auto &vec = itm->second.file_dependencies;
            if (std::find(vec.begin(), vec.end(), file_dependency) == vec.end()) {
                vec.emplace_back(file_dependency);
                LOG("added dependency path=%s dependency=%s count=%zu", path.string().c_str(),
                    file_dependency.string().c_str(), vec.size());
            }
            return;
        }
    }
    this->newFile(path);
    this->setCommitRule(path, commitRules::ON_FILE);
    this->addFileDependency(path, file_dependency);
}

void capiocl::engine::Engine::setCommitRule(const std::filesystem::path &path,
                                            const std::string &commit_rule) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    const auto commit = commitRules::sanitize(commit_rule);
    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (itm->second.commit_rule != commit) {
                LOG("changing commit rule path=%s old=%s new=%s", path.string().c_str(),
                    itm->second.commit_rule.c_str(), commit.c_str());
            }
            itm->second.commit_rule = commit;
            return;
        }
    }
    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    this->setCommitRule(path, commit);
}

std::string capiocl::engine::Engine::getCommitRule(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return commitRules::ON_TERMINATION;
    }

    {
        shared_lock_guard slg(_shared_mutex);

        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.commit_rule;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return getCommitRule(path);
}

std::string capiocl::engine::Engine::getFireRule(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return fireRules::NO_UPDATE;
    }

    {
        shared_lock_guard slg(_shared_mutex);

        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.fire_rule;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return getFireRule(path);
}

void capiocl::engine::Engine::setFireRule(const std::filesystem::path &path,
                                          const std::string &fire_rule) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    const auto fire = fireRules::sanitize(fire_rule);

    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (itm->second.fire_rule != fire) {
                LOG("changing fire rule path=%s old=%s new=%s", path.string().c_str(),
                    itm->second.fire_rule.c_str(), fire.c_str());
            }
            itm->second.fire_rule = fire;
            return;
        }
        this->_newFile(path);
    }

    setFireRule(path, fire);
}

bool capiocl::engine::Engine::isFirable(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }

    {
        shared_lock_guard slg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.fire_rule == fireRules::NO_UPDATE;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return isFirable(path);
}

void capiocl::engine::Engine::setPermanent(const std::filesystem::path &path, bool value) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (itm->second.permanent != value) {
                LOG("changing permanent path=%s old=%d new=%d", path.string().c_str(),
                    static_cast<int>(itm->second.permanent), static_cast<int>(value));
            }
            itm->second.permanent = value;
            return;
        }
        this->_newFile(path);
    }
    setPermanent(path, value);
}

bool capiocl::engine::Engine::isPermanent(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }

    {
        shared_lock_guard slg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.permanent;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return isPermanent(path);
}

bool capiocl::engine::Engine::isCommitted(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::unordered_map<std::string, bool> resolved;
    std::unordered_set<std::string> visiting;

    const auto evaluate = [&](auto &&self, const std::filesystem::path &candidate) -> bool {
        if (candidate.empty() || candidate.string().find_first_of("*?[") != std::string::npos) {
            return false;
        }
        const auto normalized = normalize_runtime_path(candidate);
        const auto key        = normalized.string();
        if (monitor.isCommitted(normalized)) {
            resolved[key] = true;
            return true;
        }

        if (const auto result = resolved.find(key); result != resolved.end()) {
            return result->second;
        }
        if (visiting.find(key) != visiting.end()) {
            return false;
        }
        visiting.insert(key);

        CapioCLEntry entry;
        {
            std::lock_guard lock(_shared_mutex);
            _newFile(normalized);
            entry = _capio_cl_entries.at(normalized);
        }

        bool committed = false;
        if (entry.commit_rule == commitRules::ON_FILE && !entry.file_dependencies.empty()) {
            committed = std::all_of(entry.file_dependencies.begin(), entry.file_dependencies.end(),
                                    [&](const auto &dependency) { return self(self, dependency); });
            if (committed) {
                setCommitted(normalized);
            }
        }
        visiting.erase(key);
        resolved[key] = committed;
        return committed;
    };

    return evaluate(evaluate, path);
}

bool capiocl::engine::Engine::increaseCloseCount(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return false;
    }
    const auto normalized = normalize_runtime_path(path);
    if (monitor.isCommitted(normalized)) {
        return true;
    }

    CapioCLEntry entry;
    {
        std::lock_guard lock(_shared_mutex);
        _newFile(normalized);
        entry = _capio_cl_entries.at(normalized);
    }
    const auto &rule     = entry.commit_rule;
    const long threshold = entry.commit_on_close_count;

    if (rule != commitRules::ON_CLOSE) {
        return isCommitted(normalized);
    }
    if (threshold <= 1) {
        setCommitted(normalized);
        return monitor.isCommitted(normalized);
    }
    return monitor.increaseCloseCount(normalized, threshold) || isCommitted(normalized);
}

void capiocl::engine::Engine::setCommitted(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    monitor.setCommitted(path);
    LOG("dispatched committed update path=%s", path.string().c_str());
}

std::vector<std::string> capiocl::engine::Engine::getPaths() const {
    START_LOG(calf_current_tid(), "call()");
    shared_lock_guard slg(_shared_mutex);

    std::vector<std::string> paths;
    for (const auto &[k, v] : _capio_cl_entries) {
        paths.push_back(k);
    }
    return paths;
}

void capiocl::engine::Engine::setExclude(const std::filesystem::path &path, const bool value) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }
    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (itm->second.excluded != value) {
                LOG("changing excluded path=%s old=%d new=%d", path.string().c_str(),
                    static_cast<int>(itm->second.excluded), static_cast<int>(value));
            }
            itm->second.excluded = value;
            return;
        }
        this->_newFile(path);
    }
    setExclude(path, value);
}

void capiocl::engine::Engine::setDirectory(const std::filesystem::path &path) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (itm->second.is_file) {
                LOG("changing entry type path=%s old=file new=directory", path.string().c_str());
            }
            itm->second.is_file = false;
            return;
        }
        this->_newFile(path);
    }
    setDirectory(path);
}

void capiocl::engine::Engine::setFile(const std::filesystem::path &path) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (!itm->second.is_file) {
                LOG("changing entry type path=%s old=directory new=file", path.string().c_str());
            }
            itm->second.is_file = true;
            return;
        }
        this->_newFile(path);
    }
    setFile(path);
}

bool capiocl::engine::Engine::isFile(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }

    {
        shared_lock_guard slg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.is_file;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return isFile(path);
}

bool capiocl::engine::Engine::isDirectory(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }
    return !isFile(path);
}

void capiocl::engine::Engine::setCommitedCloseNumber(const std::filesystem::path &path,
                                                     const long num) {
    START_LOG(calf_current_tid(), "call()");
    if (num < 0) {
        throw std::invalid_argument("ON_CLOSE threshold cannot be negative");
    }
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (itm->second.commit_on_close_count != num) {
                LOG("changing commit-close count path=%s old=%ld new=%ld", path.string().c_str(),
                    itm->second.commit_on_close_count, num);
            }
            itm->second.commit_on_close_count = num;
            return;
        }
        this->_newFile(path);
    }
    setCommitedCloseNumber(path, num);
}

void capiocl::engine::Engine::setDirectoryFileCount(const std::filesystem::path &path,
                                                    const long num) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            itm->second.is_file                       = false;
            itm->second.directory_children_count      = num;
            itm->second.enable_directory_count_update = false;
            LOG("fixed directory count path=%s count=%ld automatic_updates=disabled",
                path.string().c_str(), num);
            return;
        }
        this->_newFile(path);
    }
    this->setDirectoryFileCount(path, num);
}

void capiocl::engine::Engine::remove(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::lock_guard lg(_shared_mutex);

    if (const auto itm = _capio_cl_entries.find(path); itm == _capio_cl_entries.end()) {
        return;
    }
    _capio_cl_entries.erase(path);
    _removeFromGlobIndex(path.string());
    LOG("removed entry path=%s", path.string().c_str());
}

std::vector<std::string>
capiocl::engine::Engine::getConsumers(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::lock_guard lg(_shared_mutex);

    if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
        return itm->second.consumers;
    }
    return {};
}

bool capiocl::engine::Engine::isConsumer(const std::filesystem::path &path,
                                         const std::string &app_name) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }

    {
        shared_lock_guard slg(_shared_mutex);
        if (_isAppListed(path.string(), app_name, &CapioCLEntry::consumers)) {
            return true;
        }
        if (_capio_cl_entries.find(path) != _capio_cl_entries.end()) {
            return false;
        }
    }
    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }

    return false;
}

std::vector<std::string>
capiocl::engine::Engine::getProducers(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return {};
    }

    {
        shared_lock_guard slg(_shared_mutex);

        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.producers;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return getProducers(path);
}

bool capiocl::engine::Engine::isProducer(const std::filesystem::path &path,
                                         const std::string &app_name) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }
    {
        shared_lock_guard slg(_shared_mutex);
        if (_isAppListed(path.string(), app_name, &CapioCLEntry::producers)) {
            return true;
        }
        if (_capio_cl_entries.find(path) != _capio_cl_entries.end()) {
            return false;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return false;
}

void capiocl::engine::Engine::setFileDeps(const std::filesystem::path &path,
                                          const std::vector<std::filesystem::path> &dependencies) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    if (dependencies.empty()) {
        return;
    }

    for (const auto &itm : dependencies) {
        newFile(itm);
    }

    {
        std::lock_guard lg(_shared_mutex);

        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            itm->second.file_dependencies = dependencies;
            LOG("replaced dependencies path=%s count=%zu", path.string().c_str(),
                dependencies.size());
            return;
        }
        this->_newFile(path);
    }
    setFileDeps(path, dependencies);
}

long capiocl::engine::Engine::getCommitCloseCount(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return 0;
    }

    {
        shared_lock_guard slg(_shared_mutex);

        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.commit_on_close_count;
        }
    }
    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return getCommitCloseCount(path);
}

std::vector<std::filesystem::path>
capiocl::engine::Engine::getCommitOnFileDependencies(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    shared_lock_guard slg(_shared_mutex);

    if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
        return itm->second.file_dependencies;
    }
    return {};
}

void capiocl::engine::Engine::setStoreFileInMemory(const std::filesystem::path &path) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }

    {
        std::lock_guard lg(_shared_mutex);

        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (!itm->second.store_in_memory) {
                LOG("changing storage path=%s target=memory", path.string().c_str());
            }
            itm->second.store_in_memory = true;
            return;
        }
        this->_newFile(path);
    }
    setStoreFileInMemory(path);
}

void capiocl::engine::Engine::setAllStoreInMemory() {
    START_LOG(calf_current_tid(), "call()");
    {
        std::lock_guard lg(_shared_mutex);
        this->store_all_in_memory = true;
    }

    const auto paths = getPaths();
    for (const auto &path : paths) {
        this->setStoreFileInMemory(path);
    }
    LOG("enabled global memory storage updated_entries=%zu", paths.size());
}

void capiocl::engine::Engine::setWorkflowName(const std::string &name) {
    START_LOG(calf_current_tid(), "call()");
    std::lock_guard lg(_shared_mutex);
    if (this->workflow_name != name) {
        LOG("changing workflow name old=%s new=%s", this->workflow_name.c_str(), name.c_str());
    }
    this->workflow_name = name;
}

const std::string &capiocl::engine::Engine::getWorkflowName() const {
    START_LOG(calf_current_tid(), "call()");
    shared_lock_guard slg(_shared_mutex);
    return this->workflow_name;
}

void capiocl::engine::Engine::setStoreFileInFileSystem(const std::filesystem::path &path) {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return;
    }
    {
        std::lock_guard lg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            if (itm->second.store_in_memory) {
                LOG("changing storage path=%s target=filesystem", path.string().c_str());
            }
            itm->second.store_in_memory = false;
            return;
        }
        this->_newFile(path);
    }
    setStoreFileInFileSystem(path);
}

bool capiocl::engine::Engine::isStoredInMemory(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }

    {
        shared_lock_guard slg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.store_in_memory;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return isStoredInMemory(path);
}

std::vector<std::string> capiocl::engine::Engine::getFileToStoreInMemory() const {
    START_LOG(calf_current_tid(), "call()");
    std::vector<std::string> files;

    shared_lock_guard slg(_shared_mutex);

    for (const auto &[path, file] : _capio_cl_entries) {
        if (file.store_in_memory) {
            files.push_back(path);
        }
    }

    return files;
}

std::set<std::string>
capiocl::engine::Engine::getHomeNode(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    return monitor.getHomeNode(path);
}

void capiocl::engine::Engine::setHomeNode(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    monitor.setHomeNode(path);
    LOG("dispatched home-node update path=%s node=%s", path.string().c_str(), node_name.c_str());
}

bool capiocl::engine::Engine::isExcluded(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    if (path.empty()) {
        return true;
    }
    {
        shared_lock_guard slg(_shared_mutex);
        if (const auto itm = _capio_cl_entries.find(path); itm != _capio_cl_entries.end()) {
            return itm->second.excluded;
        }
    }

    {
        std::lock_guard lg(_shared_mutex);
        this->_newFile(path);
    }
    return isExcluded(path);
}

bool capiocl::engine::Engine::operator==(const Engine &other) const {
    START_LOG(calf_current_tid(), "call()");
    const auto &other_entries = other._capio_cl_entries;

    if (this->_capio_cl_entries.size() != other_entries.size()) {
        return false;
    }

    for (auto &[this_path, this_itm] : this->_capio_cl_entries) {
        if (other_entries.find(this_path) == other_entries.end()) {
            return false;
        }

        if (auto other_itm = other_entries.at(this_path); this_itm != other_itm) {
            return false;
        }
    }
    return true;
}
void capiocl::engine::Engine::loadConfiguration(const std::string &path) {
    START_LOG(calf_current_tid(), "call()");
    UPDATE_CALF_WORKFLOW_NAME(workflow_name);
    configuration.load(path);
    LOG("loaded engine configuration path=%s", path.c_str());

    configureMonitorBackends();
}

void capiocl::engine::Engine::configureMonitorBackends() {
    START_LOG(calf_current_tid(), "call()");

    std::string multicast_monitor_enabled, fs_monitor_enabled;

    configuration.getParameter("capiocl.monitor.mcast.enabled", &multicast_monitor_enabled,
                               "false");

    LOG("configuration key=capiocl.monitor.mcast.enabled value=%s",
        multicast_monitor_enabled.c_str());

    if (multicast_monitor_enabled == "true") {
        monitor.registerMonitorBackend(new monitor::MulticastMonitor(configuration));
        LOG("registered monitor backend=multicast");
    } else {
        LOG("skipped monitor backend=multicast reason=disabled");
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING, "Skipping registration of  MulticastMonitor");
    }

    configuration.getParameter("capiocl.monitor.filesystem.enabled", &fs_monitor_enabled, "false");

    LOG("configuration fallback key=capiocl.monitor.filesystem.enabled value=%s",
        fs_monitor_enabled.c_str());

    if (fs_monitor_enabled == "true") {
        monitor.registerMonitorBackend(new monitor::FileSystemMonitor(configuration));
        filesystem_monitor_registered = true;
        LOG("registered monitor backend=filesystem");
    } else {
        LOG("skipped monitor backend=filesystem reason=disabled");
        CALF_PRINT_COLOR(CALF_CLI_LEVEL_WARNING, "Skipping registration of  FileSystemMonitor");
    }
}

void capiocl::engine::Engine::useDefaultConfiguration() {
    START_LOG(calf_current_tid(), "call()");
    configuration.loadDefaults();

    // TODO: add a vector with registered instances of backends to avoid multiple instantiations
    monitor.registerMonitorBackend(new monitor::MulticastMonitor(configuration));
    monitor.registerMonitorBackend(new monitor::FileSystemMonitor(configuration));
    filesystem_monitor_registered = true;
    LOG("loaded default configuration monitor_backends=multicast,filesystem");
}

bool capiocl::engine::Engine::startFileSystemMonitor(const std::filesystem::path &root,
                                                     const std::filesystem::path &metadata_dir) {
    START_LOG(calf_current_tid(), "call(root=%s, metadata_dir=%s)", root.c_str(),
              metadata_dir.c_str());
    const std::unique_lock lock(_shared_mutex);
    if (filesystem_monitor_registered) {
        return false;
    }
    configuration.set(configuration::defaults::DEFAULT_MONITOR_FS_ROOT.k, root.string());
    configuration.set(configuration::defaults::DEFAULT_MONITOR_FS_METADATA_DIR.k,
                      metadata_dir.string());
    monitor.registerMonitorBackend(new monitor::FileSystemMonitor(configuration));
    filesystem_monitor_registered = true;
    LOG("registered monitor backend=filesystem at runtime");
    return true;
}

void capiocl::engine::Engine::startApiServer() {
    START_LOG(calf_current_tid(), "call()");
    webapi_server = std::make_unique<api::CapioClApiServer>(this, configuration);
    LOG("started API server");
}

capiocl::engine::CapioCLEntry capiocl::engine::CapioCLEntry::fromJson(const std::string &in) {
    START_LOG(calf_current_tid(), "call()");
    jsoncons::json j = jsoncons::json::parse(in);
    CapioCLEntry entry;

    // Mapping JSON keys to struct members
    if (j.contains("producers")) {
        entry.producers = j["producers"].as<std::vector<std::string>>();
    }
    if (j.contains("consumers")) {
        entry.consumers = j["consumers"].as<std::vector<std::string>>();
    }

    if (j.contains("file_dependencies")) {
        for (const auto &path_str : j["file_dependencies"].array_range()) {
            entry.file_dependencies.emplace_back(path_str.as<std::string>());
        }
    }

    entry.commit_rule = j.get_value_or<std::string>("commit_rule", entry.commit_rule);
    entry.fire_rule   = j.get_value_or<std::string>("fire_rule", entry.fire_rule);
    entry.directory_children_count =
        j.get_value_or<long>("directory_children_count", entry.directory_children_count);
    entry.commit_on_close_count =
        j.get_value_or<long>("commit_on_close_count", entry.commit_on_close_count);
    entry.enable_directory_count_update =
        j.get_value_or<bool>("enable_directory_count_update", entry.enable_directory_count_update);
    entry.store_in_memory = j.get_value_or<bool>("store_in_memory", entry.store_in_memory);
    entry.permanent       = j.get_value_or<bool>("permanent", entry.permanent);
    entry.excluded        = j.get_value_or<bool>("excluded", entry.excluded);
    entry.is_file         = j.get_value_or<bool>("is_file", entry.is_file);
    entry.home_node       = j.get_value_or<std::string>("home_node", entry.home_node);
    if (j.contains("crypto")) {
        const auto &crypto = j["crypto"];
        entry.crypto       = CryptoConfig(crypto.get_value_or<std::string>("algorithm", ""),
                                          crypto.get_value_or<long>("block_size", 0),
                                          crypto.get_value_or<std::string>("key", ""));
    }

    LOG("decoded entry producers=%zu consumers=%zu dependencies=%zu commit_rule=%s fire_rule=%s",
        entry.producers.size(), entry.consumers.size(), entry.file_dependencies.size(),
        entry.commit_rule.c_str(), entry.fire_rule.c_str());
    return entry;
}

std::string capiocl::engine::CapioCLEntry::toJson() const {
    START_LOG(calf_current_tid(), "call()");
    jsoncons::json j;
    j["producers"] = producers;
    j["consumers"] = consumers;

    jsoncons::json deps = jsoncons::json::array();
    for (const auto &p : file_dependencies) {
        deps.push_back(p.string());
    }
    j["file_dependencies"] = deps;

    j["commit_rule"]                   = commit_rule;
    j["fire_rule"]                     = fire_rule;
    j["directory_children_count"]      = directory_children_count;
    j["commit_on_close_count"]         = commit_on_close_count;
    j["enable_directory_count_update"] = enable_directory_count_update;
    j["store_in_memory"]               = store_in_memory;
    j["permanent"]                     = permanent;
    j["excluded"]                      = excluded;
    j["is_file"]                       = is_file;
    if (!home_node.empty()) {
        j["home_node"] = home_node;
    }
    if (crypto.isEnabled()) {
        jsoncons::json settings;
        settings["algorithm"]  = crypto.getRawAlgorithm();
        settings["block_size"] = crypto.getBlockSize();
        settings["key"]        = crypto.getRawKey();
        j["crypto"]            = settings;
    }

    return j.to_string();
}

capiocl::engine::CapioCLEntry &capiocl::engine::CapioCLEntry::operator+=(const CapioCLEntry &rhs) {
    START_LOG(calf_current_tid(), "call()");
    auto merge_vec = [](std::vector<std::string> &dest, const std::vector<std::string> &src) {
        dest.insert(dest.end(), src.begin(), src.end());
    };

    merge_vec(this->producers, rhs.producers);
    merge_vec(this->consumers, rhs.consumers);

    this->file_dependencies.insert(this->file_dependencies.end(), rhs.file_dependencies.begin(),
                                   rhs.file_dependencies.end());

    this->directory_children_count += rhs.directory_children_count;
    this->commit_on_close_count += rhs.commit_on_close_count;

    this->enable_directory_count_update &= rhs.enable_directory_count_update;
    this->store_in_memory |= rhs.store_in_memory;
    this->permanent |= rhs.permanent;
    this->excluded |= rhs.excluded;
    this->is_file &= rhs.is_file;

    this->commit_rule = rhs.commit_rule;
    this->fire_rule   = rhs.fire_rule;
    if (!rhs.home_node.empty()) {
        this->home_node = rhs.home_node;
    }
    if (rhs.crypto.isEnabled()) {
        this->crypto = rhs.crypto;
    }

    return *this;
}

capiocl::engine::CapioCLEntry capiocl::engine::CapioCLEntry::operator+(const CapioCLEntry &rhs) {
    START_LOG(calf_current_tid(), "call()");
    CapioCLEntry result = *this;
    result += rhs;
    return result;
}

bool capiocl::engine::CapioCLEntry::operator==(const CapioCLEntry &other) {
    START_LOG(calf_current_tid(), "call()");
    if (this->commit_rule != other.commit_rule || this->fire_rule != other.fire_rule ||
        this->permanent != other.permanent || this->excluded != other.excluded ||
        this->is_file != other.is_file ||
        this->commit_on_close_count != other.commit_on_close_count ||
        this->directory_children_count != other.directory_children_count ||
        this->store_in_memory != other.store_in_memory ||
        this->enable_directory_count_update != other.enable_directory_count_update ||
        this->home_node != other.home_node || this->crypto != other.crypto) {
        return false;
    }

    const auto this_producer = this->producers;
    auto other_producer      = other.producers;
    if (this_producer.size() != other_producer.size()) {
        return false;
    }
    for (const auto &entry : this_producer) {
        if (std::find(other_producer.begin(), other_producer.end(), entry) ==
            other_producer.end()) {
            return false;
        }
    }

    const auto this_consumer = this->consumers;
    auto other_consumer      = other.consumers;
    if (this_consumer.size() != other_consumer.size()) {
        return false;
    }
    for (const auto &entry : this_consumer) {
        if (std::find(other_consumer.begin(), other_consumer.end(), entry) ==
            other_consumer.end()) {
            return false;
        }
    }

    const auto this_deps = this->file_dependencies;
    auto other_deps      = other.file_dependencies;
    if (this_deps.size() != other_deps.size()) {
        return false;
    }
    for (const auto &entry : this_deps) {
        if (std::find(other_deps.begin(), other_deps.end(), entry) == other_deps.end()) {
            return false;
        }
    }

    return true;
}

bool capiocl::engine::CapioCLEntry::operator!=(const CapioCLEntry &other) {
    START_LOG(calf_current_tid(), "call()");
    return !(*this == other);
}
