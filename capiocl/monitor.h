#ifndef CAPIO_CL_MONITOR_H
#define CAPIO_CL_MONITOR_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <set>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "configuration.h"

/// @brief Namespace containing the CAPIO-CL Monitor components
namespace capiocl::monitor {

/// @brief Buffer size used to store a null-terminated host name.
inline constexpr std::size_t HOSTNAME_BUFFER_SIZE = 1024;

/// @brief Maximum path storage used in multicast monitor messages.
inline constexpr std::size_t PATH_BUFFER_SIZE = 4096;

/// @brief Constant value for when a home node is not found
static const std::string NO_HOME_NODE = "<NONE>";

/**
 * @brief Custom exception thrown when parsing a CAPIO-CL configuration file by Parser
 */
class MonitorException final : public std::exception {
    std::string message{};

  public:
    /**
     * @brief Construct a new CAPIO-CL Exception
     * @param msg Error Message that raised this exception
     */
    explicit MonitorException(const std::string &msg);

    /**
     * Get the description of the error causing the exception
     * @return
     */
    [[nodiscard]] const char *what() const noexcept override { return message.c_str(); }
};

/**
 * @brief Abstract interface for monitoring the commit state of files in CAPIO-CL.
 *
 * This class defines a common API for components that track whether files
 * have been marked as "committed" in the CAPIO-CL runtime. Implementations may
 * monitor commit state using different backends (e.g., filesystem signals or
 * multicast synchronization).
 *
 * The class is thread-safe through `committed_lock`, protecting `_committed_files`
 * which stores the list of committed file paths.
 */
class MonitorInterface {
  protected:
    /**
     * @brief Mutex protecting access to the committed file list.
     */
    mutable std::mutex committed_lock;

    /**
     * @brief Mutex protecting access to the home nodes list.
     */
    mutable std::mutex home_node_lock;

    /**
     * @brief List of committed file paths stored as strings.
     */
    mutable std::vector<std::string> _committed_files;

    /**
     * @brief Lookup table to get home node staring from path.
     * Key = file path;
     * Value = hostname of home node.
     */
    mutable std::unordered_map<std::string, std::string> _home_nodes;

    /**
     * @brief hostname of the current instance
     */
    mutable char _hostname[HOSTNAME_BUFFER_SIZE] = {0};

  public:
    /**
     * @brief Virtual destructor for safe polymorphic deletion.
     */
    virtual ~MonitorInterface() = default;

    /**
     * @brief Check whether the given file has been committed.
     *
     * @param path Path to the file being queried.
     * @return true if the file is recorded as committed, false otherwise.
     */
    virtual bool isCommitted(const std::filesystem::path &path) const;

    /**
     * @brief Mark the given file as committed.
     *
     * @param path Path to the file to mark as committed.
     */
    virtual void setCommitted(const std::filesystem::path &path) const;

    /**
     * @brief Atomically record a close and commit when @p threshold is reached.
     * @return the committed state, or std::nullopt when this backend has no persistent counter.
     */
    virtual std::optional<bool> increaseCloseCount(const std::filesystem::path &path,
                                                   long threshold) const;

    /**
     * Set the current hostname as  the home node for a given path
     * @param path
     */
    virtual void setHomeNode(const std::filesystem::path &path) const;

    /**
     * Get the home node for a given path as reported by the implementation of this interface
     * @param path
     * @return the home node responsible for the given path
     */
    virtual std::string getHomeNode(const std::filesystem::path &path) const;

    /**
     * @brief Set the name of the workflow that the engine works on.
     *
     * Does nothing by default: only for the backends that share a channel with other workflows.
     *
     * @param name name of the workflow
     */
    virtual void setWorkflowName(const std::string &name) const;
};

/**
 * @brief Monitor implementation that synchronizes file commit state via multicast messages.
 *
 * MulticastMonitor exchanges commit events between distributed processes using
 * multicast network messages. When one process commits a file, it broadcasts a message
 * so that other collaborators update their commit state.
 *
 * A background thread (`commit_listener_thread`) listens for notifications from
 * the network to update the internal commit list.
 */
class MulticastMonitor final : public MonitorInterface {

    /**
     * @brief The workflow whose messages are sent and accepted.
     *
     * Engines of any workflow may use the same multicast groups. Each message is
     * "<command> <size of the name>:<name> <payload>", and those of other workflows are discarded.
     * The size tells where the name ends, whatever it contains.
     */
    struct Workflow {
        std::string prefix; ///< What the messages have between the command and the payload
        /// Held by a listener while it handles a message, so that nothing of the old workflow is
        /// recorded after a change
        std::shared_mutex mutex;

        /// @brief The prefix of the messages of workflow @p name
        static std::string prefixOf(const std::string &name);
        /// @brief A copy of the prefix, which may change
        std::string current();
    };
    mutable Workflow workflow;

    static constexpr int MESSAGE_SIZE = 2 + (2 * PATH_BUFFER_SIZE); ///< Max network message size.

    /// @brief A socket that receives the messages of a multicast group, closed when destroyed
    struct GroupSocket {
        int descriptor = -1; ///< -1 if the group was not joined

        GroupSocket()                               = default;
        GroupSocket(const GroupSocket &)            = delete;
        GroupSocket &operator=(const GroupSocket &) = delete;
        ~GroupSocket();

        /// @brief Join the group @p ip_addr on port @p ip_port, and tell whether that worked
        bool join(const std::string &ip_addr, int ip_port);
    };
    GroupSocket commit_socket, home_node_socket;

    /**
     * @brief Background threads used to listen for commit messages and for home nodes. One whose
     * group was not joined does not run.
     */
    std::thread commit_thread, home_node_thread;

    /**
     * @brief Multicast group IP address.
     */
    std::string MULTICAST_COMMIT_ADDR;

    std::string MULTICAST_HOME_NODE_ADDR;

    /// @brief variable to terminate execution
    std::atomic<bool> terminate = false;

    /// Per-path maximum close-count snapshot observed from each origin.
    mutable std::unordered_map<std::string, std::unordered_map<std::string, std::uint64_t>>
        close_counts;
    mutable std::mutex close_count_lock;
    std::string close_count_origin;

    /// @brief Multicast poll timeout interval
    static constexpr int MULTICAST_THREAD_POLL_INTERVAL = 250;

    /**
     * @brief Multicast port number.
     */
    int MULTICAST_COMMIT_PORT{};

    int MULTICAST_HOME_NODE_PORT{};

    ///@brief Delay in milliseconds before checking again for a status change
    int MULTICAST_DELAY_MILLIS{};

    /**
     * @brief Supported network command types for commit messages.
     */
    typedef enum { SET = '!', GET = '?', COUNT_SET = 'C', COUNT_GET = 'Q' } MESSAGE_COMMANDS;

    /**
     * @brief Send a commit or request message over multicast.
     *
     * @param ip_addr Destination multicast address.
     * @param ip_port Destination multicast port.
     * @param payload Message payload.
     * @param action The type of message to send (COMMIT or REQUEST).
     */
    static void _send_message(const std::string &ip_addr, int ip_port, const std::string &payload,
                              MESSAGE_COMMANDS action);

    /**
     * @brief Background thread function to listen for commit messages.
     *
     * This function runs continuously while @p continue_execution remains true.
     * When commit events are received, the corresponding file paths are recorded
     * into @p committed_files.
     *
     * @param committed_files Vector storing committed file paths.
     * @param lock Mutex protecting shared access to committed_files.
     * @param close_counts Close counts of each path, by the engine that sent them.
     * @param close_count_lock Mutex protecting shared access to close_counts.
     * @param socket Socket that joined the group of the commits.
     * @param ip_addr Multicast commit listen address.
     * @param ip_port Multicast commit listen port.
     * @param terminate Atomic Boolean flag to terminate thread
     * @param workflow Workflow whose messages are accepted
     */
    static void
    commit_listener(std::vector<std::string> &committed_files, std::mutex &lock,
                    std::unordered_map<std::string, std::unordered_map<std::string, std::uint64_t>>
                        &close_counts,
                    std::mutex &close_count_lock, int socket, const std::string &ip_addr,
                    int ip_port, const std::atomic<bool> *terminate, Workflow &workflow);

    /**
     * @brief Background thread function to listen for commit messages.
     *
     * This function runs continuously while @p continue_execution remains true.
     * When commit events are received, the corresponding file paths are recorded
     * into @p committed_files.
     *
     * @param home_nodes Vector storing committed file paths.
     * @param lock Mutex protecting shared access to committed_files.
     * @param socket Socket that joined the group of the home nodes.
     * @param ip_addr Multicast home node listen address.
     * @param ip_port Multicast home node listen port.
     * @param terminate Atomic Boolean flag to terminate thread
     * @param workflow Workflow whose messages are accepted
     */
    static void home_node_listener(std::unordered_map<std::string, std::string> &home_nodes,
                                   std::mutex &lock, int socket, const std::string &ip_addr,
                                   int ip_port, const std::atomic<bool> *terminate,
                                   Workflow &workflow);

  public:
    /**
     * @brief Construct a multicast-based monitor.
     *
     *@param config const reference to CAPIO-CL configuration
     *@param workflow_name name of the workflow: the monitor ignores the messages of other ones
     */
    explicit MulticastMonitor(const capiocl::configuration::CapioClConfiguration &config,
                              const std::string &workflow_name = CAPIO_CL_DEFAULT_WF_NAME);

    /**
     * @brief Destructor; stops listener thread and cleans resources.
     */
    ~MulticastMonitor() override;

    /// @brief Follow another workflow, and forget what is known of the files of the previous one
    void setWorkflowName(const std::string &name) const override;

    bool isCommitted(const std::filesystem::path &path) const override;
    void setCommitted(const std::filesystem::path &path) const override;
    std::optional<bool> increaseCloseCount(const std::filesystem::path &path,
                                           long threshold) const override;
    void setHomeNode(const std::filesystem::path &path) const override;
    std::string getHomeNode(const std::filesystem::path &path) const override;
};

/**
 * @brief Monitor implementation that represents commit state using the filesystem.
 *
 * FileSystemMonitor uses token files on disk to record when a file is committed.
 * A committed file `<path>` is associated with a token file whose name is computed
 * from the path. Existence of the token file implies commit state.
 *
 * With capiocl.monitor.filesystem.root set, paths are virtual: `/` is that directory, and the
 * token of `/d/f` is `<root>/d/.f.commit`. Close counters stay keyed by the virtual path, so
 * monitors that see the same directory under different mount points share them.
 */
class FileSystemMonitor final : public MonitorInterface {

    typedef enum { COMMIT, HOME_NODE } CAPIO_CL_COMMIT_TOKEN_TYPES;
    std::filesystem::path metadata_root;
    /// @brief The real directory of the virtual `/` (capiocl.monitor.filesystem.root), or empty
    std::filesystem::path root;

    /**
     * @brief Compute the token filename used to represent the commit state of the given file.
     *
     * @param path The original file path.
     * @param type Type of token to generate
     * @return A filesystem path representing the commit token.
     */
    [[nodiscard]] std::filesystem::path
    compute_capiocl_token_name(const std::filesystem::path &path,
                               CAPIO_CL_COMMIT_TOKEN_TYPES type = COMMIT) const;

    /**
     * @brief Create the commit token for a file.
     *
     * This creates an empty token file in the filesystem.
     *
     * @param path Path of the committed file.
     */
    void generate_commit_token(const std::filesystem::path &path) const;

    /**
     * @brief Generate a token containing the home node for given path
     *
     * This creates a token file containing the homenode in the filesystem.
     *
     * @param path
     * @param home_node
     */
    void generate_home_node_token(const std::filesystem::path &path,
                                  const std::string &home_node) const;

  public:
    /**
     * @brief Construct a filesystem-based commit monitor.
     */
    FileSystemMonitor();

    /**
     * @brief Construct a filesystem-based monitor using runtime configuration.
     * @param config Configuration containing the filesystem metadata directory, and the root
     * directory of the virtual paths, if any.
     */
    explicit FileSystemMonitor(const configuration::CapioClConfiguration &config);

    /**
     * @brief Destructor for FileSystemMonitor.
     */
    ~FileSystemMonitor() override = default;

    bool isCommitted(const std::filesystem::path &path) const override;
    void setCommitted(const std::filesystem::path &path) const override;
    std::optional<bool> increaseCloseCount(const std::filesystem::path &path,
                                           long threshold) const override;
    void setHomeNode(const std::filesystem::path &path) const override;
    std::string getHomeNode(const std::filesystem::path &path) const override;
};

/**
 * @brief Class to monitor runtime dependent information on CAPIO-CL related paths, such as
 * commitment status and Home Node Policies
 */
class Monitor {
    friend class Engine;
    friend class MonitorInterface;

    std::vector<const MonitorInterface *> interfaces;
    /// @brief Backends can be registered while other threads use them
    mutable std::shared_mutex interfaces_mutex;

  public:
    /**
     * Check whether a file is committed or not. First look into _committed_files. If not found
     * then look into the file system for a committed token. If the committed token is not found
     * then return false.
     *
     * @param path path to check for the commit status
     * @return
     */
    [[nodiscard]] bool isCommitted(const std::filesystem::path &path) const;

    /**
     * Set a file to be committed. First send a multicast message, and then generate a
     * commit token
     *
     * @param path Path of file to commit
     */
    void setCommitted(std::filesystem::path path) const;

    /// @brief Record a close independently in every counter-capable backend.
    [[nodiscard]] bool increaseCloseCount(const std::filesystem::path &path, long threshold) const;

    /**
     * Tell all registered backends the name of the workflow
     * @param name
     */
    void setWorkflowName(const std::string &name) const;

    /**
     * Add a new backend for monitor. Must be a derived class from MonitorInterface
     * @param interface
     */
    void registerMonitorBackend(const MonitorInterface *interface);

    /**
     * set the home node for given path to the current hostname, by calling the setHomeNode method
     * for all registered Monitor backends.
     * @param path
     */
    void setHomeNode(const std::filesystem::path &path) const;

    /**
     * Get set of home nodes from all registered backends
     * @param path
     * @return
     */
    [[nodiscard]] std::set<std::string> getHomeNode(const std::filesystem::path &path) const;

    ~Monitor();
};
} // namespace capiocl::monitor

#endif // CAPIO_CL_MONITOR_H
