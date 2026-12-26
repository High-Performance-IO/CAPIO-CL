#ifndef CAPIO_CL_ENGINE_H
#define CAPIO_CL_ENGINE_H
#include <jsoncons/basic_json.hpp>
#include <map>
#include <shared_mutex>
#include <vector>

#include "capiocl.hpp"
#include "capiocl/api.h"
#include "capiocl/monitor.h"
#include "capiocl/serializer.h"

/// @brief Namespace containing the CAPIO-CL Engine
namespace capiocl::engine {

/// @brief Internal CAPIO-CL Engine storage entity. Each CapioCLEntry is an entry for a given
/// file handled by CAPIO-CL
struct CapioCLEntry final {
    // LCOV_EXCL_START
    ///@brief Producers of file
    std::vector<std::string> producers;
    ///@brief consumers of file
    std::vector<std::string> consumers;
    ///@brief Dependencies for Commit
    std::vector<std::filesystem::path> file_dependencies;
    ///@brief Commit rule
    std::string commit_rule            = commitRules::ON_TERMINATION;
    ///@brief Fire rule
    std::string fire_rule              = fireRules::UPDATE;
    ///@brief Expected number of files in directory
    long directory_children_count      = 0;
    ///@brief Expected close count
    long commit_on_close_count         = 0;
    /// @brief whether to update or not directory item count
    bool enable_directory_count_update = true;
    /// @brief Store in memory or on the file system
    bool store_in_memory               = false;
    /// @brief whether the file should persiste after workflow termination
    bool permanent                     = false;
    /// @brief whether to ignore this entry
    bool excluded                      = false;
    /// @brief whether this entry is a file or a directory
    bool is_file                       = true;
    /// @brief Home node policy: empty if unset, "create", or the name of a node
    std::string home_node;
    /// @brief Default initial buffer size in bytes for a file (4 GiB)
    static constexpr std::size_t DEFAULT_INITIAL_SIZE = 4ULL * 1024 * 1024 * 1024;
    /// @brief Initial buffer size in bytes
    std::size_t initial_size                          = DEFAULT_INITIAL_SIZE;
    // LCOV_EXCL_STOP

    /**
     * Generate a new CapioClEntry from a JSON input
     * @param in string with JSON to be parsed
     * @return CapioClEntry with the input values
     */
    static CapioCLEntry fromJson(const std::string &in);

    /// @brief Serialize this entry to a JSON object returned as string to be sent over network
    [[nodiscard]] std::string toJson() const;

    /// @brief add a new CapioClEntry to this one
    CapioCLEntry &operator+=(const CapioCLEntry &rhs);

    /// @brief add a new CapioClEntry to this one
    CapioCLEntry operator+(const CapioCLEntry &rhs);

    /// @brief check for equality of rules
    bool operator==(const CapioCLEntry &other);

    /// @brief check for inequality
    bool operator!=(const CapioCLEntry &other);
};

/**
 * @brief Engine for managing CAPIO-CL configuration entries.
 * The CapioCLEngine class stores and manages configuration rules for files
 * and directories as defined in the CAPIO-CL configuration file.
 * It maintains producers, consumers, commit rules, fire rules, and other
 * metadata associated with files or directories.
 * Each entry in the configuration associates a path with:
 * - Producers and consumers
 * - Commit and fire rules
 * - Flags such as permanent, excluded, directory/file type
 * - Commit-on-close counters and expected directory file counts
 * - File dependencies
 * - Regex matchers for globbing
 * - Storage policy (in-memory or on filesystem)
 */
class Engine final {
    friend class serializer::Serializer;
    friend class parser::Parser;

    /// @brief Synchronization variable for locking
    mutable std::shared_mutex _shared_mutex;

    /// @brief Whether current engine instance should store all files in memory
    bool store_all_in_memory = false;

    ///@brief Configuration imported from CAPIO-CL config TOML file
    configuration::CapioClConfiguration configuration;

    /// @brief TOML file named by the parsed document, empty if it names none. The file is not
    /// necessarily loaded: see the capiocl.load_configuration_file parameter of the parser.
    std::string _configuration_file;

    /// @brief Configure the monitor backend from the currently loaded configuration
    void configureMonitorBackends();

    /// @brief Monitor instance to check runtime information of CAPIO-CL files
    monitor::Monitor monitor;

    /// @brief Whether a FileSystemMonitor is registered in monitor
    bool filesystem_monitor_registered = false;

    /// @brief Node name variable used to handle home node policies
    std::string node_name;

    /// @brief Name of the current workflow name
    std::string workflow_name;

    /// @brief CAPIO-CL APIs Web Server
    std::unique_ptr<api::CapioClApiServer> webapi_server;

    /// @brief Hash map used to store the configuration from CAPIO-CL
    mutable std::unordered_map<std::string, CapioCLEntry> _capio_cl_entries;

    /// @brief Named groups of paths, by alias name
    std::map<std::string, std::vector<std::filesystem::path>> _aliases;

    /**
     * @brief Keys of #_capio_cl_entries that contain a glob character, mapped to their normalized
     * form.
     *
     * #_capio_cl_entries holds an entry for every path seen so far. A key without a glob character
     * only matches itself, so lookups check the entry of the path itself and then only these keys.
     */
    mutable std::unordered_map<std::string, std::string> _glob_patterns;

    /**
     * @brief Normalized forms of the keys of #_capio_cl_entries without a glob character, for the
     * keys whose normalized form differs from the key, such as relative paths. Each maps to those
     * keys. #_newFile uses it to find the entry a new path inherits from.
     */
    mutable std::unordered_map<std::string, std::vector<std::string>> _normalized_aliases;

    /**
     * @brief Check whether a path contains a glob character, and so may match other paths.
     * @param path Path or pattern to check
     * @return true if @p path contains '*', '?' or '['
     */
    static bool _isGlobPattern(const std::string &path);

    /**
     * @brief Add a key of #_capio_cl_entries to #_glob_patterns and #_normalized_aliases. Call it
     * after inserting the key.
     * @param path Key just inserted in #_capio_cl_entries
     */
    void _addToGlobIndex(const std::string &path) const;

    /**
     * @brief Remove a key of #_capio_cl_entries from #_glob_patterns and #_normalized_aliases. Call
     * it after erasing the key.
     * @param path Key just erased from #_capio_cl_entries
     */
    void _removeFromGlobIndex(const std::string &path) const;

    /**
     * @brief Check whether an application is listed for a path, in the path's own entry or in the
     * entry of any pattern matching the path. The caller must hold #_shared_mutex.
     * @param path File path
     * @param app_name Application name
     * @param list Which list of the entries to search: &CapioCLEntry::producers or
     * &CapioCLEntry::consumers
     * @return true if @p app_name is in @p list of one of those entries
     */
    bool _isAppListed(const std::string &path, const std::string &app_name,
                      std::vector<std::string> CapioCLEntry::*list) const;

    /**
     * @brief Utility method to truncate a string to its last @p n characters. This is only used
     * within the print method
     *
     * If the string is longer than @p n, it prefixes the result with "[..]".
     *
     * @param str Input string.
     * @param n Number of characters to keep from the end.
     * @return Truncated string with "[..]" prefix.
     */
    static std::string truncateLastN(const std::string &str, const std::size_t n) {
        if (str.length() > n) {
            return "[..] " + str.substr(str.length() - n);
        }
        return str;
    }

    /**
     * @brief Set the whole entry of a path, replacing any previous one. Unlike add(), the parent
     * directory count is updated when the path is new.
     * @param path File path name
     * @param entry Entry to store
     */
    void _setEntry(const std::filesystem::path &path, const CapioCLEntry &entry) const;

    /**
     * @brief Insert a new empty default file in #_capio_cl_entries
     * @param path File path name
     */
    void _newFile(const std::filesystem::path &path) const;

    /**
     * @brief Updates the number of entries in the parent directory of the given path.
     *
     * @note The computed value remains valid only until `setDirectoryFileCount()` is called.
     * Once `setDirectoryFileCount()` is used, this method is no longer responsible for computing
     * the number of files within a directory. This is because, when the user explicitly sets
     * the expected number of files in a directory, it becomes impossible to determine whether
     * that provided count includes or excludes the files automatically computed from CAPIO-CL
     * information, or if it includes also all future created CAPIO-CL file entries or not.
     *
     * @param path The path whose parent directory entry count should be updated.
     */
    void compute_directory_entry_count(const std::filesystem::path &path) const;

  public:
    /// @brief Class constructor
    explicit Engine(bool use_default_settings = true);

    /// @brief Class constructor storing CAPIO-CL configuration from external sources.
    explicit Engine(const configuration::CapioClConfiguration &config);

    /// @brief Print the current CAPIO-CL configuration.
    void print() const;

    /**
     * @brief Check whether a file is contained in the configuration.
     * The lookup is performed by exact match or by regex globbing.
     *
     * @param file Path of the file to check.
     * @return true if the file is contained, false otherwise.
     */
    bool contains(const std::filesystem::path &file) const;

    /// @brief return the number of entries in the current configuration
    size_t size() const;

    /**
     * @brief Add a new CAPIO-CL configuration entry.
     *
     * @param path Path of the file or directory.
     * @param producers List of producer applications.
     * @param consumers List of consumer applications.
     * @param commit_rule Commit rule to apply.
     * @param fire_rule Fire rule to apply.
     * @param permanent Whether the file/directory is permanent.
     * @param exclude Whether the file/directory is excluded.
     * @param dependencies List of dependent files.
     */
    void add(std::filesystem::path &path, std::vector<std::string> &producers,
             std::vector<std::string> &consumers, const std::string &commit_rule,
             const std::string &fire_rule, bool permanent, bool exclude,
             std::vector<std::filesystem::path> &dependencies);

    /**
     * Add a new CapioClEntry to the internal Database
     * @param path The path of the CapioCLEnty
     * @param entry the new entry to add
     */
    void add(const std::filesystem::path &path, const CapioCLEntry &entry) const;

    /**
     * @brief Add a new producer to a file entry.
     *
     * @param path File path.
     * @param producer Application name of the producer.
     */
    void addProducer(const std::filesystem::path &path, std::string &producer);

    /**
     * @brief Add a new consumer to a file entry.
     *
     * @param path File path.
     * @param consumer Application name of the consumer.
     */
    void addConsumer(const std::filesystem::path &path, std::string &consumer);

    /**
     * @brief Add a new file dependency, when rule is commit_on_file
     *As a side effect, the file identified by path, has the commit rule set to Commit on Files
     *
     * @param path targeted file path
     * @param file_dependency the new file for this the path is subject to commit rule
     */
    void addFileDependency(const std::filesystem::path &path,
                           std::filesystem::path &file_dependency);

    /**
     * @brief Create a new CAPIO file entry. Commit and fire rules are automatically computed using
     * the longest prefix match from the configuration.
     *
     * @param path Path of the new file.
     */
    void newFile(const std::filesystem::path &path) const;

    /**
     * @brief Remove a file from the configuration.
     * @param path Path of the file to remove.
     */
    void remove(const std::filesystem::path &path) const;

    /**
     * @brief Set the commit rule of a file.
     * @param path File path.
     * @param commit_rule Commit rule string.
     * @throw std::invalid_argument if commit rule is not a valid CAPIO-CL commit rule
     */
    void setCommitRule(const std::filesystem::path &path, const std::string &commit_rule);

    /**
     * @brief Set the fire rule of a file.
     * @param path File path.
     * @param fire_rule Fire rule string.
     * @throw std::invalid_argument if fire rule is not a valid CAPIO-CL Firing rule
     */
    void setFireRule(const std::filesystem::path &path, const std::string &fire_rule);

    /**
     * @brief Mark a file as permanent or not.
     * @param path File path.
     * @param value true to mark permanent, false otherwise.
     */
    void setPermanent(const std::filesystem::path &path, bool value);

    /**
     * @brief Mark a file as excluded or not.
     * @param path File path.
     * @param value true to exclude, false otherwise.
     */
    void setExclude(const std::filesystem::path &path, bool value);

    /**
     * @brief Mark a path as a directory.
     * @param path Path to mark.
     */
    void setDirectory(const std::filesystem::path &path);

    /**
     * @brief Mark a path as a file.
     * @param path Path to mark.
     */
    void setFile(const std::filesystem::path &path);

    /**
     * @brief Set the commit-on-close counter. The file will be committed after @p num close
     * operations.
     * @param path File path.
     * @param num Number of close operations before commit.
     */
    void setCommitedCloseNumber(const std::filesystem::path &path, long num);

    /**
     * @brief Sets the expected number of files in a directory.
     *
     * @note When using this method, `capiocl::Engine` will no longer automatically compute
     * the number of files contained within the directory specified by @p path. This is because
     * there is no way to determine whether the user-provided count includes or excludes the files
     * automatically detected by CAPIO-CL. Also, there is no way to know whether the provided number
     * is already inclusive of the possible future generated children files.
     *
     * @param path The directory path.
     * @param num The expected number of files in the directory.
     */

    void setDirectoryFileCount(const std::filesystem::path &path, long num);

    /**
     * @brief Set the dependencies of a file. This method as a side effect sets the commit rule to
     * Commit on Files.
     * @param path File path.
     * @param dependencies List of dependent files.
     */
    void setFileDeps(const std::filesystem::path &path,
                     const std::vector<std::filesystem::path> &dependencies);

    /**
     * @brief Store the file in memory only.
     * @param path File path.
     */
    void setStoreFileInMemory(const std::filesystem::path &path);

    /// @brief set all files to be stored in memory. Once this method is called, all new files will
    ///        be stored in memory unless afterward an explicit call to setStoreFileInFileSystem()
    ///        is issued targeting the newly created file
    void setAllStoreInMemory();

    /**
     * @brief Store the file on the file system.
     * @param path File path.
     */
    void setStoreFileInFileSystem(const std::filesystem::path &path);

    /**
     * Set current workflow name
     * @param name Name of the workflow
     */
    void setWorkflowName(const std::string &name);

    /**
     * @brief Get the expected number of files in a directory.
     * @param path Directory path.
     * @return Expected file count.
     */
    long getDirectoryFileCount(const std::filesystem::path &path) const;

    /// @brief Get the commit rule of a file.
    std::string getCommitRule(const std::filesystem::path &path) const;

    /// @brief Get the fire rule of a file.
    std::string getFireRule(const std::filesystem::path &path) const;

    /// @brief Get the producers of a file.
    std::vector<std::string> getProducers(const std::filesystem::path &path) const;

    /// @brief Get the consumers of a file.
    std::vector<std::string> getConsumers(const std::filesystem::path &path) const;

    /// @brief Get the commit-on-close counter for a file.
    long getCommitCloseCount(const std::filesystem::path &path) const;

    /// @brief Get file dependencies.
    std::vector<std::filesystem::path>
    getCommitOnFileDependencies(const std::filesystem::path &path) const;

    /// @brief Get the list of files stored in memory.
    std::vector<std::string> getFileToStoreInMemory() const;

    /// @brief Get the home node of a file.
    std::set<std::string> getHomeNode(const std::filesystem::path &path) const;

    /// @brief Set the home node for a given path
    void setHomeNode(const std::filesystem::path &path) const;

    /**
     * @brief Set the home node policy of a path
     * @param path File path
     * @param policy Empty to unset, "create", or the name of a node
     */
    void setHomeNodePolicy(const std::filesystem::path &path, const std::string &policy);

    /// @brief Get the home node policy of a path, as configured
    std::string getHomeNodePolicy(const std::filesystem::path &path) const;

    /// @brief Set the initial buffer size in bytes for a given path
    void setInitialSize(const std::filesystem::path &path, std::size_t size);

    /// @brief Get the initial buffer size in bytes of a path (defaults to 4 GiB)
    std::size_t getInitialSize(const std::filesystem::path &path) const;

    /**
     * @brief Define a named group of paths. Aliases are expanded when parsing a configuration:
     * the engine keeps them so that they can be serialized again.
     * @param name Name of the alias
     * @param paths Paths grouped by the alias
     * @throw std::invalid_argument if the name or the list of paths is empty
     */
    void setAlias(const std::string &name, const std::vector<std::filesystem::path> &paths);

    /// @brief Get the aliases defined in this engine, by name
    std::map<std::string, std::vector<std::filesystem::path>> getAliases() const;

    /// @brief Get current workflow name loaded from memory
    const std::string &getWorkflowName() const;

    /**
     * @brief Check if a process is a producer for a file.
     * @param path File path.
     * @param app_name Application name.
     * @return true if the process is a producer, false otherwise.
     */
    bool isProducer(const std::filesystem::path &path, const std::string &app_name) const;

    /**
     * @brief Check if a process is a consumer for a file.
     * @param path File path.
     * @param app_name Application name.
     * @return true if the process is a consumer, false otherwise.
     */
    bool isConsumer(const std::filesystem::path &path, const std::string &app_name) const;

    /**
     * @brief Check if a file is firable, that is fire rule is no_update.
     * @param path File path.
     * @return true if the file is firable, false otherwise.
     */
    bool isFirable(const std::filesystem::path &path) const;

    /**
     * @brief Check if a path refers to a file.
     * @param path File path.
     * @return true if the path is a file, false otherwise.
     */
    bool isFile(const std::filesystem::path &path) const;

    /**
     * @brief Check if a path is excluded.
     * @param path File path.
     * @return true if excluded, false otherwise.
     */
    bool isExcluded(const std::filesystem::path &path) const;

    /**
     * @brief Check if a path is a directory.
     * @param path Directory path.
     * @return true if directory, false otherwise.
     */
    bool isDirectory(const std::filesystem::path &path) const;

    /**
     * @brief Check if a file is stored in memory.
     * @param path File path to query
     * @return true if stored in memory, false otherwise.
     */
    bool isStoredInMemory(const std::filesystem::path &path) const;

    /**
     * @brief Check if file should remain on file system after workflow terminates
     * @param path File path to query
     * @return True if file should persist on storage after workflow termination.
     */
    bool isPermanent(const std::filesystem::path &path) const;

    /**
     * Check whether the path is committed or not
     * @param path
     * @return
     */
    bool isCommitted(const std::filesystem::path &path) const;

    /**
     * @brief Record one qualified logical close for an ON_CLOSE path.
     * Filesystem-backed counts greater than one require
     * capiocl.monitor.filesystem.metadata_dir to identify a trusted, unique-per-run directory with
     * coherent atomic exclusive create/unlink. Multicast counts are volatile and eventual.
     * @return true when the path is effectively committed after this call.
     */
    bool increaseCloseCount(const std::filesystem::path &path) const;

    /**
     * Set file indicated by path as committed
     * @param path
     */
    void setCommitted(const std::filesystem::path &path) const;

    /**
     * Get all the paths that are presents within the Current instance of Engine
     * @return
     */
    std::vector<std::string> getPaths() const;

    /**
     * @brief Check for equality between two instances of Engine
     * @param other reference to another Engine class instance
     * @return true if both this instance and other are equivalent. false otherwise.
     */
    bool operator==(const Engine &other) const;

    /**
     * Load a CAPIO-CL TOML configuration file
     * @param path
     */
    void loadConfiguration(const std::string &path);

    /**
     * Use default CAPIO-CL TOML configuration.
     */
    void useDefaultConfiguration();

    /**
     * Start the thread involved in the handling of dynamic changes to CapioCL configuration.
     * Runtime parameters to the server are specified within the CapioCLConfiguration
     */
    void startApiServer();

    /**
     * Start the filesystem monitor now, if none is registered yet: for a program that learns where
     * the tokens go only after the engine is created.
     *
     * @param root real directory of the virtual `/` (capiocl.monitor.filesystem.root)
     * @param metadata_dir directory of the close counters
     * (capiocl.monitor.filesystem.metadata_dir)
     * @return whether it was started: false if a filesystem monitor was already registered
     */
    bool startFileSystemMonitor(const std::filesystem::path &root,
                                const std::filesystem::path &metadata_dir);
};

} // namespace capiocl::engine

#endif // CAPIO_CL_ENGINE_H
