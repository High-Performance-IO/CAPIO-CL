#ifndef CAPIO_CL_RUNTIME_COMMIT_HPP
#define CAPIO_CL_RUNTIME_COMMIT_HPP

#include <arpa/inet.h>
#include <atomic>
#include <fcntl.h>
#include <fstream>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>

#define RUNTIME_COMMIT_SUITE_NAME testRuntimeCommit

namespace {
class RuntimeTestScope final {
    static std::atomic<unsigned> sequence;

    static std::string hexEncode(const std::string &value) {
        static constexpr char digits[] = "0123456789abcdef";
        std::string encoded;
        for (const unsigned char character : value) {
            encoded.push_back(digits[character >> 4]);
            encoded.push_back(digits[character & 0x0f]);
        }
        return encoded;
    }

  public:
    std::filesystem::path root;
    std::filesystem::path data;
    std::filesystem::path metadata;
    std::filesystem::path runtime_configuration;

    RuntimeTestScope()
        : root(std::filesystem::temp_directory_path() /
               ("capiocl-runtime-" + std::to_string(getpid()) + "-" + std::to_string(sequence++))),
          data(root / "data"), metadata(root / "metadata"),
          runtime_configuration(root / "runtime.toml") {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(data);
        std::ofstream(runtime_configuration) << "[capiocl.monitor.filesystem]\n"
                                             << "enabled = true\n"
                                             << "metadata_dir = \"" << metadata.string() << "\"\n\n"
                                             << "[capiocl.monitor.mcast]\n"
                                             << "enabled = false\n";
    }

    ~RuntimeTestScope() { std::filesystem::remove_all(root); }

    [[nodiscard]] capiocl::configuration::CapioClConfiguration configuration() const {
        return capiocl::configuration::CapioClConfiguration({
            {"capiocl.monitor.filesystem.metadata_dir", metadata.string()},
        });
    }

    [[nodiscard]] capiocl::configuration::CapioClConfiguration mixedConfiguration() const {
        return capiocl::configuration::CapioClConfiguration({
            {"capiocl.monitor.filesystem.enabled", "true"},
            {"capiocl.monitor.filesystem.metadata_dir", metadata.string()},
            {"capiocl.monitor.mcast.enabled", "true"},
            {"capiocl.monitor.mcast.delay_ms", "50"},
            {"capiocl.monitor.mcast.commit.ip", "224.224.226.12"},
            {"capiocl.monitor.mcast.commit.port", "26103"},
            {"capiocl.monitor.mcast.homenode.ip", "224.224.226.13"},
            {"capiocl.monitor.mcast.homenode.port", "26104"},
        });
    }

    [[nodiscard]] std::filesystem::path file(const std::string &name) const { return data / name; }

    [[nodiscard]] std::filesystem::path closeMetadata(const std::filesystem::path &path,
                                                      const std::string &name) const {
        const auto encoded =
            hexEncode(std::filesystem::absolute(path).lexically_normal().generic_string());
        auto directory = metadata / "capiocl" / "close-counts";
        for (size_t offset = 0; offset < encoded.size(); offset += 64) {
            directory /= encoded.substr(offset, 64);
        }
        return directory / name;
    }

    [[nodiscard]] std::filesystem::path closeLock(const std::filesystem::path &path) const {
        const auto encoded =
            hexEncode(std::filesystem::absolute(path).lexically_normal().generic_string());
        auto directory = metadata / "capiocl" / "close-locks";
        for (size_t offset = 0; offset < encoded.size(); offset += 64) {
            directory /= encoded.substr(offset, 64);
        }
        return directory / "lock";
    }
};

std::atomic<unsigned> RuntimeTestScope::sequence{0};

void useFilesystemMonitor(capiocl::engine::Engine &engine) {
    engine.loadConfiguration("/tmp/capio_cl_tomls/runtime_fs_only.toml");
}

void useFilesystemMonitor(capiocl::engine::Engine &engine, const RuntimeTestScope &scope) {
    engine.loadConfiguration(scope.runtime_configuration.string());
}

void useMulticastMonitor(capiocl::engine::Engine &engine) {
    engine.loadConfiguration("/tmp/capio_cl_tomls/runtime_multicast_only.toml");
}

/// What the messages of the default workflow have between the command and the payload
const std::string DEFAULT_WORKFLOW =
    std::to_string(std::string(capiocl::CAPIO_CL_DEFAULT_WF_NAME).size()) + ":" +
    capiocl::CAPIO_CL_DEFAULT_WF_NAME + " ";

void sendMulticastCount(const std::string &message) {
    const int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_NE(socket_fd, -1);
    sockaddr_in address{};
    address.sin_family      = AF_INET;
    address.sin_addr.s_addr = inet_addr("224.224.226.10");
    address.sin_port        = htons(26101);
    ASSERT_EQ(sendto(socket_fd, message.data(), message.size(), 0,
                     reinterpret_cast<sockaddr *>(&address), sizeof(address)),
              static_cast<ssize_t>(message.size()));
    close(socket_fd);
}

void configureClose(capiocl::engine::Engine &engine, const std::filesystem::path &path,
                    const long threshold) {
    engine.setCommitRule(path, capiocl::commitRules::ON_CLOSE);
    engine.setCommitedCloseNumber(path, threshold);
}

void configureFile(capiocl::engine::Engine &engine, const std::filesystem::path &path,
                   const std::vector<std::filesystem::path> &dependencies) {
    engine.setCommitRule(path, capiocl::commitRules::ON_FILE);
    if (!dependencies.empty()) {
        engine.setFileDeps(path, dependencies);
    }
}
/// An engine of workflow @p name that has only the multicast monitor
std::unique_ptr<capiocl::engine::Engine> multicastEngine(const std::string &name) {
    auto engine = std::make_unique<capiocl::engine::Engine>(false);
    engine->setWorkflowName(name);
    useMulticastMonitor(*engine);
    return engine;
}
} // namespace

TEST(RUNTIME_COMMIT_SUITE_NAME, onClosePlainAndOneCommitOnFirstClose) {
    RuntimeTestScope scope;
    for (const long threshold : {0L, 1L}) {
        const auto path = scope.file("plain-" + std::to_string(threshold));
        capiocl::engine::Engine engine(false);
        useFilesystemMonitor(engine, scope);
        configureClose(engine, path, threshold);

        EXPECT_TRUE(engine.increaseCloseCount(path));
        EXPECT_TRUE(engine.isCommitted(path));
        EXPECT_FALSE(std::filesystem::exists(scope.closeMetadata(path, "count")));
    }
}

TEST(RUNTIME_COMMIT_SUITE_NAME, countedCloseRequiresConfiguredMetadataRoot) {
    RuntimeTestScope scope;
    const auto counted = scope.file("missing-metadata");
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine);
    configureClose(engine, counted, 2);

    try {
        engine.increaseCloseCount(counted);
        FAIL() << "counted ON_CLOSE accepted a missing capiocl.monitor.filesystem.metadata_dir";
    } catch (const capiocl::monitor::MonitorException &error) {
        EXPECT_NE(std::string(error.what()).find("capiocl.monitor.filesystem.metadata_dir"),
                  std::string::npos);
    }
    EXPECT_FALSE(engine.isCommitted(counted));
    EXPECT_FALSE(std::filesystem::exists(counted.parent_path() /
                                         ("." + counted.filename().string() + ".commit")));

    const auto plain = scope.file("plain-without-metadata");
    configureClose(engine, plain, 1);
    EXPECT_TRUE(engine.increaseCloseCount(plain));
    EXPECT_TRUE(engine.isCommitted(plain));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, onCloseThresholdTwoAndNonClose) {
    RuntimeTestScope scope;
    const auto path = scope.file("threshold-two");
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureClose(engine, path, 2);

    EXPECT_FALSE(engine.increaseCloseCount(path));
    EXPECT_TRUE(std::filesystem::exists(scope.closeMetadata(path, "count")));
    EXPECT_NE(scope.closeMetadata(path, "count").parent_path(),
              scope.closeLock(path).parent_path());
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(path)));
    EXPECT_TRUE(engine.increaseCloseCount(path));
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(path)));
    EXPECT_TRUE(engine.increaseCloseCount(path));

    const auto other = scope.file("not-on-close");
    EXPECT_FALSE(engine.increaseCloseCount(other));
    EXPECT_FALSE(std::filesystem::exists(scope.closeMetadata(other, "count")));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, onCloseCountPersistsAcrossEngines) {
    RuntimeTestScope scope;
    const auto path = scope.file("persistent");
    {
        capiocl::engine::Engine engine(false);
        useFilesystemMonitor(engine, scope);
        configureClose(engine, path, 3);
        EXPECT_FALSE(engine.increaseCloseCount(path));
        EXPECT_FALSE(engine.increaseCloseCount(path));
    }
    {
        capiocl::engine::Engine engine(false);
        useFilesystemMonitor(engine, scope);
        configureClose(engine, path, 3);
        EXPECT_TRUE(engine.increaseCloseCount(path));
    }
}

TEST(RUNTIME_COMMIT_SUITE_NAME, onCloseIsThreadSafe) {
    RuntimeTestScope scope;
    const auto path = scope.file("threads");
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureClose(engine, path, 16);
    std::vector<std::thread> threads;
    for (int i = 0; i < 16; ++i) {
        threads.emplace_back([&] { engine.increaseCloseCount(path); });
    }
    for (auto &thread : threads) {
        thread.join();
    }
    EXPECT_TRUE(engine.isCommitted(path));
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(path)));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastCloseCountAcrossOriginsAndSpaces) {
    RuntimeTestScope scope;
    const auto path = scope.file("multicast path with spaces");
    capiocl::engine::Engine first(false), second(false);
    useMulticastMonitor(first);
    useMulticastMonitor(second);
    configureClose(first, path, 2);
    configureClose(second, path, 2);

    EXPECT_FALSE(first.increaseCloseCount(path));
    EXPECT_TRUE(second.increaseCloseCount(path));
    EXPECT_TRUE(first.isCommitted(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastCloseCountReconcilesLateObserver) {
    RuntimeTestScope scope;
    const auto path = scope.file("late-observer");
    capiocl::engine::Engine first(false);
    useMulticastMonitor(first);
    configureClose(first, path, 2);
    EXPECT_FALSE(first.increaseCloseCount(path));

    capiocl::engine::Engine second(false);
    useMulticastMonitor(second);
    configureClose(second, path, 2);
    EXPECT_TRUE(second.increaseCloseCount(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastSnapshotsMergeByMaximum) {
    RuntimeTestScope scope;
    const auto path = scope.file("snapshot-merge");
    capiocl::engine::Engine engine(false);
    useMulticastMonitor(engine);
    configureClose(engine, path, 6);
    usleep(50000);
    const auto normalized = std::filesystem::absolute(path).lexically_normal().string();
    sendMulticastCount("C " + DEFAULT_WORKFLOW + "injected 5 " + normalized);
    sendMulticastCount("C " + DEFAULT_WORKFLOW + "injected 2 " + normalized);

    EXPECT_TRUE(engine.increaseCloseCount(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastRejectsMalformedAndOversizedMessages) {
    RuntimeTestScope scope;
    const auto path       = scope.file("malformed-multicast");
    const auto normalized = std::filesystem::absolute(path).lexically_normal().string();
    capiocl::engine::Engine engine(false);
    useMulticastMonitor(engine);
    configureClose(engine, path, 2);
    usleep(50000);

    sendMulticastCount("!" + DEFAULT_WORKFLOW + normalized);
    sendMulticastCount("C " + DEFAULT_WORKFLOW + "injected 18446744073709551616 " + normalized);
    sendMulticastCount("C " + DEFAULT_WORKFLOW + "injected 1junk " + normalized);
    EXPECT_FALSE(engine.increaseCloseCount(path));

    const std::string oversized_path = "/" + std::string(8191, 'x');
    sendMulticastCount("! " + DEFAULT_WORKFLOW + oversized_path + "x");
    EXPECT_FALSE(engine.isCommitted(oversized_path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastConcurrentClosesReconcile) {
    RuntimeTestScope scope;
    const auto path = scope.file("concurrent-multicast");
    capiocl::engine::Engine first(false), second(false);
    useMulticastMonitor(first);
    useMulticastMonitor(second);
    configureClose(first, path, 2);
    configureClose(second, path, 2);

    std::atomic<int> ready{0};
    std::atomic<bool> start{false};
    bool first_result = false, second_result = false;
    std::thread first_close([&] {
        ++ready;
        while (!start) {
            std::this_thread::yield();
        }
        first_result = first.increaseCloseCount(path);
    });
    std::thread second_close([&] {
        ++ready;
        while (!start) {
            std::this_thread::yield();
        }
        second_result = second.increaseCloseCount(path);
    });
    while (ready != 2) {
        std::this_thread::yield();
    }
    start = true;
    first_close.join();
    second_close.join();

    EXPECT_TRUE(first_result || second_result);
    EXPECT_TRUE(first.isCommitted(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastCommitsStayInTheirWorkflow) {
    const auto path   = std::filesystem::path("/workflows/stream.dat");
    // One name is the start of the other, and has a space as the messages do
    const auto writer = multicastEngine("wf"), reader = multicastEngine("wf"),
               other = multicastEngine("wf /workflows");
    usleep(50000);
    writer->setCommitted(path);

    EXPECT_TRUE(reader->isCommitted(path));
    EXPECT_FALSE(other->isCommitted(path));
    // Neither from an answer to a query, for an engine that starts later
    EXPECT_FALSE(multicastEngine("late")->isCommitted(path));
    EXPECT_TRUE(multicastEngine("wf")->isCommitted(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastCloseCountsStayInTheirWorkflow) {
    const auto path  = std::filesystem::path("/workflows/counted.dat");
    const auto first = multicastEngine("wf"), other = multicastEngine("other"),
               second = multicastEngine("wf");
    for (const auto *engine : {&first, &other, &second}) {
        configureClose(**engine, path, 2);
    }

    EXPECT_FALSE(first->increaseCloseCount(path));
    EXPECT_FALSE(other->increaseCloseCount(path));
    EXPECT_TRUE(second->increaseCloseCount(path));
    EXPECT_FALSE(other->isCommitted(path));
}

/// An engine has joined the multicast groups when its constructor returns, so what it asks at once
/// is answered. The turns make a late join likely to be seen.
TEST(RUNTIME_COMMIT_SUITE_NAME, multicastNewEngineGetsTheAnswers) {
    const auto peer = multicastEngine("wf");
    for (int turn = 0; turn < 5; ++turn) {
        const std::string name = "/workflows/early-" + std::to_string(turn);
        peer->setCommitted(name + ".committed");
        peer->setHomeNode(name + ".home");
        configureClose(*peer, name + ".counted", 2);
        EXPECT_FALSE(peer->increaseCloseCount(name + ".counted"));

        EXPECT_TRUE(multicastEngine("wf")->isCommitted(name + ".committed"));
        EXPECT_EQ(multicastEngine("wf")->getHomeNode(name + ".home").size(), 1);
        const auto closer = multicastEngine("wf");
        configureClose(*closer, name + ".counted", 2);
        EXPECT_TRUE(closer->increaseCloseCount(name + ".counted"));
    }
}

/// Without its groups, a monitor still knows what its own engine did. The address is not of a
/// group, so joining it fails, as any address does on a host with no multicast.
TEST(RUNTIME_COMMIT_SUITE_NAME, multicastWithoutGroupsKeepsItsOwnState) {
    RuntimeTestScope scope;
    const auto toml = scope.file("no-groups.toml");
    std::ofstream(toml) << "[capiocl.monitor.mcast]\nenabled = \"true\"\ndelay_ms = 10\n"
                        << "commit.ip = \"127.0.0.1\"\ncommit.port = 12399\n"
                        << "homenode.ip = \"127.0.0.1\"\nhomenode.port = 12398\n"
                        << "[capiocl.monitor.filesystem]\nenabled = \"false\"\n";
    capiocl::engine::Engine engine(false);
    engine.loadConfiguration(toml.string());

    EXPECT_FALSE(engine.isCommitted("/workflows/alone.dat"));
    engine.setCommitted("/workflows/alone.dat");
    engine.setHomeNode("/workflows/alone.dat");
    EXPECT_TRUE(engine.isCommitted("/workflows/alone.dat"));
    EXPECT_EQ(engine.getHomeNode("/workflows/alone.dat").size(), 1);
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastHomeNodesStayInTheirWorkflow) {
    const auto path   = std::filesystem::path("/workflows/home.dat");
    const auto writer = multicastEngine("wf"), reader = multicastEngine("wf"),
               other = multicastEngine("other");
    usleep(50000);
    writer->setHomeNode(path);

    EXPECT_EQ(reader->getHomeNode(path).size(), 1);
    EXPECT_TRUE(other->getHomeNode(path).empty());
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastFollowsTheNameOfTheWorkflow) {
    const auto path   = std::filesystem::path("/workflows/renamed.dat");
    const auto before = multicastEngine("before"), after = multicastEngine("after");
    const auto engine = multicastEngine("before");
    usleep(50000);
    before->setCommitted(path);
    before->setHomeNode(path);
    EXPECT_TRUE(engine->isCommitted(path));

    engine->setWorkflowName("before"); // the same: nothing changes
    EXPECT_TRUE(engine->isCommitted(path));
    // What it knew was about the files of the other workflow
    engine->setWorkflowName("after");
    EXPECT_FALSE(engine->isCommitted(path));
    EXPECT_TRUE(engine->getHomeNode(path).empty());
    after->setCommitted(path);
    EXPECT_TRUE(engine->isCommitted(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, mixedBackendsDoNotDoubleCount) {
    RuntimeTestScope scope;
    const auto path = scope.file("mixed-backends");
    capiocl::engine::Engine engine(scope.mixedConfiguration());
    configureClose(engine, path, 2);

    EXPECT_FALSE(engine.increaseCloseCount(path));
    EXPECT_TRUE(engine.increaseCloseCount(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, simultaneousFirstCloseIsProcessSafe) {
    RuntimeTestScope scope;
    const auto path = scope.file("processes");
    int start[2];
    ASSERT_EQ(pipe(start), 0);
    std::vector<pid_t> children;
    for (int i = 0; i < 2; ++i) {
        const pid_t child = fork();
        ASSERT_NE(child, -1);
        if (child == 0) {
            close(start[1]);
            char signal;
            if (read(start[0], &signal, 1) != 1) {
                _exit(2);
            }
            try {
                capiocl::engine::Engine engine(false);
                useFilesystemMonitor(engine, scope);
                configureClose(engine, path, 2);
                engine.increaseCloseCount(path);
                _exit(0);
            } catch (...) {
                _exit(3);
            }
        }
        children.push_back(child);
    }
    close(start[0]);
    ASSERT_EQ(write(start[1], "xx", 2), 2);
    close(start[1]);
    for (const pid_t child : children) {
        int status;
        ASSERT_EQ(waitpid(child, &status, 0), child);
        EXPECT_TRUE(WIFEXITED(status));
        EXPECT_EQ(WEXITSTATUS(status), 0);
    }

    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureClose(engine, path, 2);
    EXPECT_TRUE(engine.isCommitted(path));
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(path)));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, concurrentExplicitCommitWinsBelowThreshold) {
    RuntimeTestScope scope;
    const auto path      = scope.file("explicit-race");
    const auto lock_path = scope.closeLock(path);
    std::filesystem::create_directories(lock_path.parent_path());
    int ready[2], release[2];
    ASSERT_EQ(pipe(ready), 0);
    ASSERT_EQ(pipe(release), 0);
    const pid_t locker = fork();
    ASSERT_NE(locker, -1);
    if (locker == 0) {
        close(ready[0]);
        close(release[1]);
        const int lock_fd =
            open(lock_path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (lock_fd == -1 || write(ready[1], "r", 1) != 1) {
            _exit(2);
        }
        char signal;
        if (read(release[0], &signal, 1) != 1) {
            _exit(3);
        }
        close(lock_fd);
        unlink(lock_path.c_str());
        _exit(0);
    }
    close(ready[1]);
    close(release[0]);
    char signal;
    ASSERT_EQ(read(ready[0], &signal, 1), 1);
    close(ready[0]);

    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureClose(engine, path, 10);
    std::atomic<bool> started{false};
    bool result = false;
    std::thread closer([&] {
        started = true;
        result  = engine.increaseCloseCount(path);
    });
    while (!started) {
        std::this_thread::yield();
    }
    usleep(50000);
    engine.setCommitted(path);
    ASSERT_EQ(write(release[1], "x", 1), 1);
    close(release[1]);
    closer.join();
    int status;
    ASSERT_EQ(waitpid(locker, &status, 0), locker);
    ASSERT_TRUE(WIFEXITED(status));
    ASSERT_EQ(WEXITSTATUS(status), 0);
    EXPECT_TRUE(result);
    EXPECT_FALSE(std::filesystem::exists(lock_path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, relativeAndAbsolutePathsShareRuntimeIdentity) {
    RuntimeTestScope scope;
    const auto absolute = scope.file("alias");
    const auto relative = std::filesystem::relative(absolute, std::filesystem::current_path());
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureClose(engine, relative, 2);

    EXPECT_FALSE(engine.increaseCloseCount(absolute));
    EXPECT_TRUE(engine.increaseCloseCount(relative));
    EXPECT_TRUE(engine.isCommitted(absolute));
    EXPECT_TRUE(engine.isCommitted(relative));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, onCloseRejectsMalformedAndUnsupportedCounters) {
    RuntimeTestScope scope;
    const auto malformed = scope.file("malformed");
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureClose(engine, malformed, 2);
    const auto counter = scope.closeMetadata(malformed, "count");
    std::filesystem::create_directories(counter.parent_path());
    std::ofstream(counter) << "not-a-number\n";
    EXPECT_THROW(engine.increaseCloseCount(malformed), capiocl::monitor::MonitorException);
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(malformed)));
    EXPECT_THROW(engine.setCommitedCloseNumber(malformed, -1), std::invalid_argument);
    capiocl::engine::CapioCLEntry invalid;
    invalid.commit_on_close_count = -1;
    EXPECT_THROW(engine.add(malformed, invalid), std::invalid_argument);

    const auto unsupported = scope.file("unsupported");
    capiocl::engine::Engine no_backend(false);
    configureClose(no_backend, unsupported, 2);
    EXPECT_THROW(no_backend.increaseCloseCount(unsupported), capiocl::monitor::MonitorException);
}

TEST(RUNTIME_COMMIT_SUITE_NAME, fileSystemCloseMetadataRejectsSymlinks) {
    RuntimeTestScope scope;
    const capiocl::monitor::FileSystemMonitor monitor(scope.configuration());
    const auto target = scope.root / "target";
    std::ofstream(target) << "unchanged\n";
    const auto expect_target_unchanged = [&] {
        std::ifstream input(target);
        std::string value;
        std::getline(input, value);
        EXPECT_EQ(value, "unchanged");
    };

    const auto counter_path = scope.file("counter-symlink");
    const auto counter      = scope.closeMetadata(counter_path, "count");
    std::filesystem::create_directories(counter.parent_path());
    std::filesystem::create_symlink(target, counter);
    EXPECT_THROW(monitor.increaseCloseCount(counter_path, 2), capiocl::monitor::MonitorException);
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(counter_path)));
    expect_target_unchanged();

    const auto temporary_path = scope.file("temporary-symlink");
    const auto temporary      = scope.closeMetadata(temporary_path, "count.tmp");
    std::filesystem::create_directories(temporary.parent_path());
    std::filesystem::create_symlink(target, temporary);
    EXPECT_THROW(monitor.increaseCloseCount(temporary_path, 2), capiocl::monitor::MonitorException);
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(temporary_path)));
    expect_target_unchanged();

    const auto commit_path  = scope.file("commit-symlink");
    const auto commit       = commit_path.parent_path() / ".commit-symlink.commit";
    const auto commit_count = scope.closeMetadata(commit_path, "count");
    std::filesystem::create_directories(commit_count.parent_path());
    std::ofstream(commit_count) << "1\n";
    std::filesystem::create_symlink(target, commit);
    EXPECT_THROW(monitor.increaseCloseCount(commit_path, 2), capiocl::monitor::MonitorException);
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(commit_path)));
    expect_target_unchanged();
}

TEST(RUNTIME_COMMIT_SUITE_NAME, fileSystemCloseCounterRejectsTrailingDataAndOverflow) {
    RuntimeTestScope scope;
    const capiocl::monitor::FileSystemMonitor monitor(scope.configuration());

    const auto trailing_path = scope.file("trailing");
    const auto trailing      = scope.closeMetadata(trailing_path, "count");
    std::filesystem::create_directories(trailing.parent_path());
    std::ofstream(trailing) << "1 trailing\n";
    EXPECT_THROW(monitor.increaseCloseCount(trailing_path, 2), capiocl::monitor::MonitorException);
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(trailing_path)));
    std::ifstream trailing_input(trailing);
    std::string trailing_value;
    std::getline(trailing_input, trailing_value);
    EXPECT_EQ(trailing_value, "1 trailing");

    const auto overflow_path = scope.file("overflow");
    const auto overflow      = scope.closeMetadata(overflow_path, "count");
    std::filesystem::create_directories(overflow.parent_path());
    std::ofstream(overflow) << std::numeric_limits<long>::max() << '\n';
    EXPECT_THROW(monitor.increaseCloseCount(overflow_path, 2), capiocl::monitor::MonitorException);
    EXPECT_FALSE(std::filesystem::exists(scope.closeLock(overflow_path)));
    std::ifstream input(overflow);
    long persisted = 0;
    input >> persisted;
    EXPECT_EQ(persisted, std::numeric_limits<long>::max());
}

TEST(RUNTIME_COMMIT_SUITE_NAME, multicastOversizedOutboundCommitIsLocallyRecorded) {
    RuntimeTestScope scope;
    capiocl::engine::Engine engine(false);
    useMulticastMonitor(engine);
    const std::filesystem::path oversized = "/" + std::string(8192, 'x');

    EXPECT_NO_THROW(engine.setCommitted(oversized));
    EXPECT_TRUE(engine.isCommitted(oversized));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, earlyEmptyCloseAndWildcardDependencyRemainUncommitted) {
    RuntimeTestScope scope;
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);

    EXPECT_FALSE(engine.increaseCloseCount({}));
    const auto path = scope.file("wildcard-dependency");
    configureFile(engine, path, {scope.file("*")});
    EXPECT_FALSE(engine.isCommitted(path));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, lockAcquisitionErrorsDoNotSpin) {
    if (geteuid() == 0) {
        GTEST_SKIP() << "permission failure cannot be induced as root";
    }
    RuntimeTestScope scope;
    const auto path = scope.file("lock-error");
    const auto lock = scope.closeLock(path);
    std::filesystem::create_directories(lock.parent_path());
    ASSERT_EQ(chmod(lock.parent_path().c_str(), 0500), 0);

    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureClose(engine, path, 2);
    EXPECT_THROW(engine.increaseCloseCount(path), capiocl::monitor::MonitorException);

    ASSERT_EQ(chmod(lock.parent_path().c_str(), 0700), 0);
    EXPECT_FALSE(std::filesystem::exists(lock));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, onFileChainAndFanIn) {
    RuntimeTestScope scope;
    const auto a = scope.file("a");
    const auto b = scope.file("b");
    const auto c = scope.file("c");
    const auto d = scope.file("d");
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureFile(engine, a, {b, c});
    configureFile(engine, b, {d});

    engine.setCommitted(d);
    EXPECT_FALSE(engine.isCommitted(a));
    engine.setCommitted(c);
    EXPECT_TRUE(engine.isCommitted(a));
    EXPECT_TRUE(engine.isCommitted(b));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, onFileEmptyAndCyclesRemainUncommitted) {
    RuntimeTestScope scope;
    const auto empty = scope.file("empty");
    const auto self  = scope.file("self");
    const auto a     = scope.file("a");
    const auto b     = scope.file("b");
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureFile(engine, empty, {});
    configureFile(engine, self, {self});
    configureFile(engine, a, {b});
    configureFile(engine, b, {a});

    EXPECT_FALSE(engine.isCommitted(empty));
    EXPECT_FALSE(engine.isCommitted(self));
    EXPECT_FALSE(engine.isCommitted(a));
    EXPECT_FALSE(engine.isCommitted(b));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, onFileCycleResolvesFromRawSeed) {
    RuntimeTestScope scope;
    const auto a = scope.file("a");
    const auto b = scope.file("b");
    capiocl::engine::Engine engine(false);
    useFilesystemMonitor(engine, scope);
    configureFile(engine, a, {b});
    configureFile(engine, b, {a});

    engine.setCommitted(a);
    EXPECT_TRUE(engine.isCommitted(b));
    EXPECT_TRUE(engine.isCommitted(a));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, fileSystemRootPlacesVirtualPathsUnderIt) {
    RuntimeTestScope scope;
    const capiocl::monitor::FileSystemMonitor monitor(capiocl::configuration::CapioClConfiguration({
        {"capiocl.monitor.filesystem.metadata_dir", scope.metadata.string()},
        {"capiocl.monitor.filesystem.root", scope.data.string()},
    }));

    monitor.setCommitted("/d/f");
    EXPECT_TRUE(std::filesystem::exists(scope.data / "d" / ".f.commit"));
    EXPECT_TRUE(monitor.isCommitted("/d/f"));
    EXPECT_FALSE(monitor.isCommitted("/d/g"));

    monitor.setHomeNode("/d/g");
    EXPECT_TRUE(std::filesystem::exists(scope.data / "d" / ".g.home_node"));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, fileSystemCloseCountersAreSharedAcrossRoots) {
    RuntimeTestScope scope;
    // The same directory under two mount points: two roots, one metadata directory
    const auto first  = scope.root / "first";
    const auto second = scope.root / "second";
    std::filesystem::create_directories(first);
    std::filesystem::create_directories(second);
    const auto monitor_on = [&](const std::filesystem::path &root) {
        return capiocl::monitor::FileSystemMonitor(capiocl::configuration::CapioClConfiguration({
            {"capiocl.monitor.filesystem.metadata_dir", scope.metadata.string()},
            {"capiocl.monitor.filesystem.root", root.string()},
        }));
    };
    const auto on_first  = monitor_on(first);
    const auto on_second = monitor_on(second);

    EXPECT_EQ(on_first.increaseCloseCount("/f", 2), false);
    EXPECT_EQ(on_second.increaseCloseCount("/f", 2), true);
    EXPECT_TRUE(std::filesystem::exists(second / ".f.commit"));
}

TEST(RUNTIME_COMMIT_SUITE_NAME, engineStartsFileSystemMonitorLater) {
    RuntimeTestScope scope;
    capiocl::engine::Engine engine(capiocl::configuration::CapioClConfiguration({
        {"capiocl.monitor.filesystem.enabled", "false"},
        {"capiocl.monitor.mcast.enabled", "false"},
    }));
    std::ofstream(scope.data / ".f.commit");
    EXPECT_FALSE(engine.isCommitted("/f"));

    EXPECT_TRUE(engine.startFileSystemMonitor(scope.data, scope.metadata));
    EXPECT_TRUE(engine.isCommitted("/f"));
    EXPECT_FALSE(engine.startFileSystemMonitor(scope.root, scope.metadata));
}

#endif // CAPIO_CL_RUNTIME_COMMIT_HPP
