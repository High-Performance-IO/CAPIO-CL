#ifndef CAPIO_CL_TEST_V2_HPP
#define CAPIO_CL_TEST_V2_HPP

#include <fstream>
#include <sstream>

#include "capiocl/environment.h"

#define V2_SUITE_NAME TestV2

namespace v2_test {

const std::filesystem::path EXAMPLE_DIR = "/tmp/capio_cl_jsons/V2.0";

inline void write(const std::filesystem::path &path, const std::string &content) {
    std::ofstream out(path);
    out << content;
}

inline std::string read(const std::filesystem::path &path) {
    std::ifstream in(path);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

/// @brief Parse a v2 YAML document made of a header and the given graph
inline std::unique_ptr<capiocl::engine::Engine> parseGraph(const std::string &graph) {
    const std::filesystem::path path("./v2_graph.yaml");
    write(path, "version: \"2.0\"\nname: test\ngraph:\n" + graph);
    std::unique_ptr<capiocl::engine::Engine> engine(parseConfiguration(path));
    std::filesystem::remove(path);
    return engine;
}

} // namespace v2_test

TEST(V2_SUITE_NAME, testExample) {
    for (const auto *name : {"example.yaml", "example.json"}) {
        const std::unique_ptr<capiocl::engine::Engine> engine(
            parseConfiguration(v2_test::EXAMPLE_DIR / name));

        EXPECT_EQ(engine->getWorkflowName(), "genomics_pipeline");
        EXPECT_EQ(engine->size(), 9);

        const std::string reads = "data/raw/reads.fastq", bam = "data/aligned/sample.bam";
        EXPECT_TRUE(engine->isProducer(reads, "sequencer"));
        EXPECT_TRUE(engine->isConsumer(reads, "aligner"));
        EXPECT_EQ(engine->getCommitRule(reads), capiocl::commitRules::ON_CLOSE);
        EXPECT_EQ(engine->getFireRule(reads), capiocl::fireRules::NO_UPDATE);
        EXPECT_TRUE(engine->isStoredInMemory(reads));
        EXPECT_TRUE(engine->isPermanent(reads));
        EXPECT_EQ(engine->getHomeNodePolicy(reads), "create");
        EXPECT_EQ(engine->getCryptoConfig(reads).getAlgorithm(), "aes-256");
        EXPECT_EQ(engine->getCryptoConfig(reads).getBlockSize(),
                  capiocl::engine::CryptoConfig::DEFAULT_BLOCK_SIZE);

        EXPECT_EQ(engine->getCommitCloseCount(bam), 4);

        const auto deps = engine->getCommitOnFileDependencies(bam + ".bai");
        ASSERT_EQ(deps.size(), 1);
        EXPECT_EQ(deps.front(), bam);
        EXPECT_FALSE(engine->isStoredInMemory(bam + ".bai"));

        EXPECT_EQ(engine->getHomeNodePolicy("data/variants/chr1.vcf"), "node01");
        EXPECT_FALSE(engine->getCryptoConfig("data/variants/chr1.vcf").isEnabled());

        EXPECT_TRUE(engine->isDirectory("data/qc_reports"));
        EXPECT_EQ(engine->getCommitRule("data/qc_reports"), capiocl::commitRules::ON_N_FILES);
        EXPECT_EQ(engine->getDirectoryFileCount("data/qc_reports"), 10);
        EXPECT_FALSE(engine->isDirectory(reads));

        EXPECT_TRUE(engine->isExcluded("run.log"));
        EXPECT_TRUE(engine->isExcluded("tmp/scratch"));
    }
}

TEST(V2_SUITE_NAME, testYamlAndJsonExamplesAreEquivalent) {
    const std::unique_ptr<capiocl::engine::Engine> yaml(
        parseConfiguration(v2_test::EXAMPLE_DIR / "example.yaml"));
    const std::unique_ptr<capiocl::engine::Engine> json(
        parseConfiguration(v2_test::EXAMPLE_DIR / "example.json"));
    EXPECT_TRUE(*yaml == *json);
}

TEST(V2_SUITE_NAME, testRoundTripIsAlwaysYaml) {
    const std::unique_ptr<capiocl::engine::Engine> engine(
        parseConfiguration(v2_test::EXAMPLE_DIR / "example.yaml"));
    for (const auto *name : {"./v2_dump.yaml", "./v2_dump.yml", "./v2_dump.json"}) {
        capiocl::serializer::Serializer::dump(*engine, name, false, capiocl::CAPIO_CL_VERSION::V2);
        EXPECT_NE(v2_test::read(name).front(), '{');
        const std::unique_ptr<capiocl::engine::Engine> parsed(parseConfiguration(name));
        EXPECT_TRUE(*engine == *parsed);
        std::filesystem::remove(name);
    }
}

TEST(V2_SUITE_NAME, testStringsLookingLikeOtherTypesSurviveYaml) {
    capiocl::engine::Engine engine;
    engine.setWorkflowName("2.0");
    for (std::string name : {"true", "null", "123", "*.log", "a: b", "# c", "~", "x\ny"}) {
        engine.addProducer(name, name);
    }
    capiocl::serializer::Serializer::dump(engine, "./v2_odd.yaml", false,
                                          capiocl::CAPIO_CL_VERSION::V2);
    const std::unique_ptr<capiocl::engine::Engine> parsed(parseConfiguration("./v2_odd.yaml"));
    EXPECT_EQ(parsed->getWorkflowName(), "2.0");
    EXPECT_TRUE(engine == *parsed);
    std::filesystem::remove("./v2_odd.yaml");
}

TEST(V2_SUITE_NAME, testHomeNodeSurvivesEntryJson) {
    capiocl::engine::CapioCLEntry source;
    source.home_node = "node01";
    EXPECT_EQ(capiocl::engine::CapioCLEntry::fromJson(source.toJson()).home_node, "node01");
}

TEST(V2_SUITE_NAME, testCryptoEnvironmentIsResolvedAtRunTime) {
    unsetenv("CAPIO_CL_TEST_KEY");
    const auto engine = v2_test::parseGraph("  - secret:\n"
                                            "      type: file\n"
                                            "      storage:\n"
                                            "        crypto:\n"
                                            "          algorithm: aes-256\n"
                                            "          block_size: 16384\n"
                                            "          key: ${CAPIO_CL_TEST_KEY}\n");

    EXPECT_EQ(engine->getCryptoConfig("secret").getBlockSize(), 16384);
    EXPECT_EQ(engine->getCryptoConfig("secret").getRawKey(), "${CAPIO_CL_TEST_KEY}");
    EXPECT_THROW(auto unused = engine->getCryptoConfig("secret").getKey(), std::invalid_argument);
    EXPECT_FALSE(engine->getCryptoConfig("secret").hasLiteralKey());

    setenv("CAPIO_CL_TEST_KEY", "s3cr3t-value", 1);
    EXPECT_EQ(engine->getCryptoConfig("secret").getKey(), "s3cr3t-value");
    setenv("CAPIO_CL_TEST_KEY", "rotated", 1);
    EXPECT_EQ(engine->getCryptoConfig("secret").getKey(), "rotated");

    // the reference is written as it is: the secret never reaches the file
    const std::filesystem::path name("./v2_secret.yaml");
    capiocl::serializer::Serializer::dump(*engine, name, false, capiocl::CAPIO_CL_VERSION::V2);
    const auto content = v2_test::read(name);
    EXPECT_NE(content.find("${CAPIO_CL_TEST_KEY}"), std::string::npos);
    EXPECT_EQ(content.find("rotated"), std::string::npos);
    const std::unique_ptr<capiocl::engine::Engine> parsed(parseConfiguration(name));
    EXPECT_TRUE(*engine == *parsed);
    std::filesystem::remove(name);

    const auto entry = capiocl::engine::CapioCLEntry::fromJson([&] {
        capiocl::engine::CapioCLEntry source;
        source.crypto    = engine->getCryptoConfig("secret");
        source.home_node = "node01";
        return source.toJson();
    }());
    EXPECT_TRUE(entry.crypto == engine->getCryptoConfig("secret"));
    EXPECT_EQ(entry.home_node, "node01");
    unsetenv("CAPIO_CL_TEST_KEY");
}

TEST(V2_SUITE_NAME, testEnvironmentSyntax) {
    setenv("CAPIO_CL_A", "1", 1);
    setenv("CAPIO_CL_B", "${CAPIO_CL_A}", 1);
    EXPECT_EQ(capiocl::environment::resolve("x-${CAPIO_CL_A}-${CAPIO_CL_B}$"),
              "x-1-${CAPIO_CL_A}$");
    for (const auto *input : {"${", "${}", "${1A}", "${A B}"}) {
        EXPECT_THROW(capiocl::environment::validate(input), std::invalid_argument) << input;
    }
    unsetenv("CAPIO_CL_A");
    unsetenv("CAPIO_CL_B");
}

TEST(V2_SUITE_NAME, testInvalidDocuments) {
    const std::vector<std::string> graphs = {
        "  - a: {}\n",
        "  - a: {exclude: false}\n",
        "  - {a: {type: file}, b: {type: file}}\n",
        "  - a: {type: file}\n  - a: {type: dir}\n",
        "  - a: {type: file, type: dir}\n",
        "  - a: {type: file, streaming: {commit: on_close:0}}\n",
        "  - a: {type: file, streaming: {commit: on_file}}\n",
        "  - a: {type: dir, streaming: {commit: n_files}}\n",
        "  - a: {type: file, streaming: {commit: n_files, n_files: 2}}\n",
        "  - a: {type: file, storage: {crypto: true}}\n",
        "  - a: {type: file, storage: {crypto: {algorithm: aes-256}}}\n",
        "  - a: {type: file, storage: {crypto: {block_size: 16}}}\n",
        "  - a: {type: file, storage: {crypto: {algorithm: a, block_size: 0}}}\n",
        "  - a: {type: file, storage: {crypto: {algorithm: a, block_size: 1, key: '${'}}}\n",
        "  - a: {type: file, unknown: 1}\n",
        "  - a: [unterminated\n",
        "  - a: {type: file}\n---\nversion: \"2.0\"\n",
        "  - &loop [*loop]\n",
    };
    for (const auto &graph : graphs) {
        EXPECT_THROW(v2_test::parseGraph(graph), capiocl::parser::ParserException) << graph;
    }
}

TEST(V2_SUITE_NAME, testDirectoryCountsItsContent) {
    const auto engine = v2_test::parseGraph("  - out/b: {type: file}\n"
                                            "  - out/a: {type: file}\n"
                                            "  - out: {type: dir}\n"
                                            "  - fixed: {type: dir, streaming: {n_files: 7}}\n"
                                            "  - plain: {type: file}\n");
    EXPECT_EQ(engine->getDirectoryFileCount("out"), 2);
    EXPECT_EQ(engine->getDirectoryFileCount("fixed"), 7);
    EXPECT_TRUE(engine->isFile("plain"));
}

TEST(V2_SUITE_NAME, testUnserializableEngine) {
    capiocl::engine::Engine engine;
    engine.setCommitRule("a", capiocl::commitRules::ON_N_FILES);
    EXPECT_THROW(capiocl::serializer::Serializer::dump(engine, "./v2_bad.yaml", false,
                                                       capiocl::CAPIO_CL_VERSION::V2),
                 capiocl::serializer::SerializerException);
    EXPECT_FALSE(std::filesystem::exists("./v2_bad.yaml"));
    EXPECT_THROW(capiocl::engine::CryptoConfig("aes-256", 0), std::invalid_argument);
}

TEST(V2_SUITE_NAME, testLegacyVersionsInYaml) {
    v2_test::write("./v1_1.yaml", "version: 1.1\nname: legacy\nIO_Graph:\n"
                                  "  - name: app\n    input_stream: [in]\n"
                                  "    output_stream: [out]\n");
    const std::unique_ptr<capiocl::engine::Engine> engine(parseConfiguration("./v1_1.yaml"));
    EXPECT_TRUE(engine->isConsumer("in", "app"));
    EXPECT_TRUE(engine->isProducer("out", "app"));
    std::filesystem::remove("./v1_1.yaml");
}

TEST(V2_SUITE_NAME, testLiteralKeyIsAcceptedWithWarning) {
    const auto warning = std::string("written in clear text");
    const auto parse   = [](const std::string &key) {
        testing::internal::CaptureStdout();
        const auto engine = v2_test::parseGraph(
            "  - secret: {type: file, storage: {crypto: {algorithm: a, block_size: 8, key: '" +
            key + "'}}}\n");
        const auto output = testing::internal::GetCapturedStdout();
        EXPECT_EQ(engine->getCryptoConfig("secret").getRawKey(), key);
        return output;
    };

    for (const auto *key : {"hunter2", "prefix-${CAPIO_CL_KEY}"}) {
        const auto output = parse(key);
        EXPECT_NE(output.find(warning), std::string::npos) << output;
        EXPECT_EQ(output.find("hunter2"), std::string::npos);
    }
    EXPECT_EQ(parse("${CAPIO_CL_KEY}").find(warning), std::string::npos);
}

TEST(V2_SUITE_NAME, testStreamingModeDefaultsAsInV1_1) {
    const auto engine = v2_test::parseGraph("  - a: {type: file, streaming: {commit: on_close}}\n"
                                            "  - b: {type: file}\n"
                                            "  - c: {type: file, streaming: {mode: update}}\n");
    EXPECT_EQ(engine->getFireRule("a"), capiocl::fireRules::NO_UPDATE);
    EXPECT_EQ(engine->getFireRule("b"), capiocl::fireRules::UPDATE);
    EXPECT_EQ(engine->getFireRule("c"), capiocl::fireRules::UPDATE);
}

TEST(V2_SUITE_NAME, testAliases) {
    const std::filesystem::path path("./v2_alias.yaml");
    v2_test::write(path,
                   "version: \"2.0\"\n"
                   "name: aliased\n"
                   "aliases:\n"
                   "  inputs: [in/a, in/b]\n"
                   "graph:\n"
                   "  - inputs: {type: file, producers: [gen]}\n"
                   "  - out: {type: file, streaming: {commit: on_file, file_deps: [inputs, x]}}\n");
    const std::unique_ptr<capiocl::engine::Engine> engine(parseConfiguration(path, "/data"));

    EXPECT_FALSE(engine->contains("/data/inputs"));
    for (const auto *file : {"/data/in/a", "/data/in/b"}) {
        EXPECT_TRUE(engine->isProducer(file, "gen"));
    }
    const std::vector<std::filesystem::path> expected = {"/data/in/a", "/data/in/b", "/data/x"};
    EXPECT_EQ(engine->getCommitOnFileDependencies("/data/out"), expected);
    EXPECT_EQ(engine->getAliases().at("inputs").size(), 2);

    for (const auto *name : {"./v2_alias_dump.yaml", "./v2_alias_dump.yml"}) {
        capiocl::serializer::Serializer::dump(*engine, name);
        const auto content = v2_test::read(name);
        EXPECT_NE(content.find("aliases"), std::string::npos);
        const std::unique_ptr<capiocl::engine::Engine> parsed(parseConfiguration(name));
        EXPECT_TRUE(*engine == *parsed);
        EXPECT_EQ(parsed->getAliases(), engine->getAliases());
        std::filesystem::remove(name);
    }

    // paths of an alias which no longer share a rule are written one by one
    engine->setPermanent("/data/in/a", true);
    capiocl::serializer::Serializer::dump(*engine, path);
    const std::unique_ptr<capiocl::engine::Engine> parsed(parseConfiguration(path));
    EXPECT_TRUE(*engine == *parsed);
    std::filesystem::remove(path);
}

TEST(V2_SUITE_NAME, testInvalidAliases) {
    for (const std::string body :
         {"aliases: {g: []}\ngraph: []\n", "aliases: {g: [h], h: [a]}\ngraph: []\n",
          "aliases: {g: [a]}\ngraph:\n  - g: {type: file}\n  - a: {type: file}\n"}) {
        v2_test::write("./v2_bad_alias.yaml", "version: \"2.0\"\nname: t\n" + body);
        EXPECT_THROW(parseConfiguration("./v2_bad_alias.yaml"), capiocl::parser::ParserException)
            << body;
    }
    std::filesystem::remove("./v2_bad_alias.yaml");
}

TEST(V2_SUITE_NAME, testDirectoryFileCountOnlyChangesItsTarget) {
    capiocl::engine::Engine engine;
    engine.newFile("a");
    engine.setDirectoryFileCount("dir", 3);
    EXPECT_TRUE(engine.isFile("a"));
    EXPECT_TRUE(engine.isDirectory("dir"));
}

TEST(V2_SUITE_NAME, testIsFileOnUnseenPath) {
    capiocl::engine::Engine engine;
    EXPECT_TRUE(engine.isFile("never_seen"));
    EXPECT_FALSE(engine.isDirectory("never_seen_either"));
}

TEST(V2_SUITE_NAME, testConfigurationFile) {
    const std::filesystem::path toml("./v2_runtime.toml"), path("./v2_configuration.yaml");
    v2_test::write(toml, "[capiocl]\nworkflow_name = \"from_toml\"\n"
                         "resolve_path = \"run\"\nstore_all_in_memory = true\n"
                         "[capiocl.monitor.mcast]\nenabled = false\n"
                         "[capiocl.monitor.filesystem]\nenabled = false\n");
    v2_test::write(path, "version: \"2.0\"\nname: test\nconfiguration: " + toml.string() +
                             "\ngraph:\n  - a: {type: file}\n");

    // the parameters come from the TOML file named by the document, but the name of the
    // document wins over the one of the file
    const std::unique_ptr<capiocl::engine::Engine> engine(capiocl::parser::Parser::parse(
        capiocl::configuration::CapioClConfiguration({{"capiocl.config_path", path.string()}})));
    EXPECT_EQ(engine->getWorkflowName(), "test");
    EXPECT_TRUE(engine->contains("run/a"));
    EXPECT_TRUE(engine->isStoredInMemory("run/a"));

    // parameters provided by the caller win over those of the file
    const std::unique_ptr<capiocl::engine::Engine> overridden(capiocl::parser::Parser::parse(
        capiocl::configuration::CapioClConfiguration({{"capiocl.config_path", path.string()},
                                                      {"capiocl.resolve_path", "other"},
                                                      {"capiocl.store_all_in_memory", "false"},
                                                      {"capiocl.workflow_name", "from_caller"}})));
    EXPECT_EQ(overridden->getWorkflowName(), "from_caller");
    EXPECT_TRUE(overridden->contains("other/a"));
    EXPECT_FALSE(overridden->isStoredInMemory("other/a"));

    // a file which does not exist is an error...
    std::filesystem::remove(toml);
    const capiocl::configuration::CapioClConfiguration missing(
        {{"capiocl.config_path", path.string()}});
    EXPECT_ANY_THROW(capiocl::parser::Parser::parse(missing));

    // ...unless the caller asks not to load it, as a tool which only reads documents does. The
    // file is still named by the engine, and it is kept when the document is written again
    const std::unique_ptr<capiocl::engine::Engine> unloaded(
        capiocl::parser::Parser::parse(capiocl::configuration::CapioClConfiguration(
            {{"capiocl.config_path", path.string()},
             {"capiocl.load_configuration_file", "false"},
             {"capiocl.monitor.mcast.enabled", "false"},
             {"capiocl.monitor.filesystem.enabled", "false"}})));
    EXPECT_TRUE(unloaded->contains("a"));
    const std::filesystem::path dump("./v2_configuration_dump.yaml");
    capiocl::serializer::Serializer::dump(*unloaded, dump);
    EXPECT_NE(v2_test::read(dump).find("configuration: " + toml.string()), std::string::npos);
    std::filesystem::remove(dump);
    std::filesystem::remove(path);

    // the configuration must be a string: an embedded block is not part of the language
    for (const auto *block : {"configuration: {monitor: {}}\n", "configuration: 12\n"}) {
        v2_test::write(path, std::string("version: \"2.0\"\nname: test\n") + block + "graph: []\n");
        EXPECT_THROW(parseConfiguration(path), capiocl::parser::ParserException) << block;
        std::filesystem::remove(path);
    }
}

#endif // CAPIO_CL_TEST_V2_HPP
