#ifndef CAPIO_CL_TEST_V2_HPP
#define CAPIO_CL_TEST_V2_HPP

#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>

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

        EXPECT_EQ(engine->getCommitCloseCount(bam), 4);

        const auto deps = engine->getCommitOnFileDependencies(bam + ".bai");
        ASSERT_EQ(deps.size(), 1);
        EXPECT_EQ(deps.front(), bam);
        EXPECT_FALSE(engine->isStoredInMemory(bam + ".bai"));

        EXPECT_EQ(engine->getHomeNodePolicy("data/variants/chr1.vcf"), "node01");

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

TEST(V2_SUITE_NAME, storageInitialSizeIsParsedInheritedAndRoundTripped) {
    const auto engine = v2_test::parseGraph(R"(
  - /data/*.bin:
      type: file
      storage:
        media: memory
        initial_size: 4096
  - /data/default.bin:
      type: file
      storage:
        media: memory
)");
    ASSERT_NE(engine, nullptr);
    EXPECT_EQ(engine->getInitialSize("/data/*.bin"), 4096U);
    EXPECT_EQ(engine->getInitialSize("/data/sample.bin"), 4096U);
    EXPECT_EQ(engine->getInitialSize("/data/default.bin"),
              capiocl::engine::CapioCLEntry::DEFAULT_INITIAL_SIZE);

    engine->setInitialSize("/data/default.bin", 8192);
    EXPECT_EQ(engine->getInitialSize("/data/default.bin"), 8192U);

    const auto out = std::filesystem::temp_directory_path() / "capio_cl_initial_size_out.yaml";
    capiocl::serializer::Serializer::dump(*engine, out, false, capiocl::CAPIO_CL_VERSION::V2);
    const std::unique_ptr<capiocl::engine::Engine> reloaded(parseConfiguration(out));
    ASSERT_NE(reloaded, nullptr);
    EXPECT_EQ(reloaded->getInitialSize("/data/*.bin"), 4096U);
    EXPECT_EQ(reloaded->getInitialSize("/data/default.bin"), 8192U);

    std::filesystem::remove(out);
}

TEST(V2_SUITE_NAME, testDocumentEnvVarExpansionYamlAndJson) {
    struct ScopedEnv {
        std::string name;
        std::optional<std::string> previous;
        ScopedEnv(std::string n, std::optional<std::string> v) : name(std::move(n)) {
            if (const char *cur = std::getenv(name.c_str()); cur != nullptr) {
                previous = cur;
            }
            if (v.has_value()) {
                setenv(name.c_str(), v->c_str(), 1);
            } else {
                unsetenv(name.c_str());
            }
        }
        ~ScopedEnv() {
            if (previous.has_value()) {
                setenv(name.c_str(), previous->c_str(), 1);
            } else {
                unsetenv(name.c_str());
            }
        }
    };

    const ScopedEnv wf("CAPIOCL_DOC_WF", "env_pipeline");
    const ScopedEnv dir("CAPIOCL_DOC_DIR", "/scratch");
    const ScopedEnv node("CAPIOCL_DOC_NODE", "node42");
    const ScopedEnv size("CAPIOCL_DOC_SIZE", "8192");
    const ScopedEnv perm("CAPIOCL_DOC_PERM", "true");
    const ScopedEnv outer("CAPIOCL_DOC_OUTER", "${CAPIOCL_DOC_NODE}");
    const ScopedEnv unset("CAPIOCL_DOC_UNSET", std::nullopt);

    const auto yaml_path = std::filesystem::temp_directory_path() / "capiocl_env_doc.yaml";
    v2_test::write(yaml_path, R"(
version: "2.0"
name: "${CAPIOCL_DOC_WF}"
graph:
  - "${CAPIOCL_DOC_DIR}/data.bin":
      type: file
      producers: [writer]
      consumers: [reader]
      storage:
        media: memory
        permanent: ${CAPIOCL_DOC_PERM}
        home_node: ${CAPIOCL_DOC_NODE}
        initial_size: ${CAPIOCL_DOC_SIZE}
  - "/literal/$${CAPIOCL_DOC_UNSET}":
      type: file
      storage:
        media: fs
        home_node: "${CAPIOCL_DOC_OUTER}"
)");
    const std::unique_ptr<capiocl::engine::Engine> yaml_engine(parseConfiguration(yaml_path));
    std::filesystem::remove(yaml_path);

    EXPECT_EQ(yaml_engine->getWorkflowName(), "env_pipeline");
    EXPECT_TRUE(yaml_engine->isStoredInMemory("/scratch/data.bin"));
    EXPECT_TRUE(yaml_engine->isPermanent("/scratch/data.bin"));
    EXPECT_EQ(yaml_engine->getHomeNodePolicy("/scratch/data.bin"), "node42");
    EXPECT_EQ(yaml_engine->getInitialSize("/scratch/data.bin"), 8192U);
    EXPECT_TRUE(yaml_engine->isFile("/literal/${CAPIOCL_DOC_UNSET}"));
    EXPECT_EQ(yaml_engine->getHomeNodePolicy("/literal/${CAPIOCL_DOC_UNSET}"),
              "${CAPIOCL_DOC_NODE}");

    // Round-trip through YAML preserves literal ${...} strings without re-expanding
    const auto dump_path = std::filesystem::temp_directory_path() / "capiocl_env_dump.yaml";
    capiocl::serializer::Serializer::dump(*yaml_engine, dump_path, false,
                                          capiocl::CAPIO_CL_VERSION::V2);
    const std::unique_ptr<capiocl::engine::Engine> reloaded(parseConfiguration(dump_path));
    std::filesystem::remove(dump_path);
    EXPECT_TRUE(*yaml_engine == *reloaded);

    // JSON document expansion (strings and object keys)
    const auto json_path = std::filesystem::temp_directory_path() / "capiocl_env_doc.json";
    v2_test::write(json_path, R"({
  "version": "2.0",
  "name": "${CAPIOCL_DOC_WF}",
  "graph": [
    {
      "${CAPIOCL_DOC_DIR}/data.bin": {
        "type": "file",
        "producers": ["writer"],
        "storage": {
          "media": "memory",
          "home_node": "${CAPIOCL_DOC_NODE}"
        }
      }
    },
    {
      "/literal/$${CAPIOCL_DOC_UNSET}": {
        "type": "file",
        "storage": {
          "home_node": "${CAPIOCL_DOC_OUTER}"
        }
      }
    }
  ]
})");
    const std::unique_ptr<capiocl::engine::Engine> json_engine(parseConfiguration(json_path));
    std::filesystem::remove(json_path);

    EXPECT_EQ(json_engine->getWorkflowName(), "env_pipeline");
    EXPECT_EQ(json_engine->getHomeNodePolicy("/scratch/data.bin"), "node42");
    EXPECT_EQ(json_engine->getHomeNodePolicy("/literal/${CAPIOCL_DOC_UNSET}"),
              "${CAPIOCL_DOC_NODE}");

    // Unset and malformed references fail in both YAML and JSON
    for (const auto *bad : {"${CAPIOCL_DOC_UNSET}", "${UNCLOSED", "${}", "${1BAD}", "${A-B}"}) {
        v2_test::write(yaml_path,
                       std::string("version: \"2.0\"\nname: \"") + bad + "\"\ngraph: []\n");
        EXPECT_THROW(parseConfiguration(yaml_path), capiocl::parser::ParserException) << bad;
        v2_test::write(json_path,
                       std::string("{\"version\":\"2.0\",\"name\":\"") + bad + "\",\"graph\":[]}");
        EXPECT_THROW(parseConfiguration(json_path), capiocl::parser::ParserException) << bad;
    }

    // Duplicate key produced by expansion is rejected in both YAML and JSON
    v2_test::write(yaml_path, "version: \"2.0\"\nname: ok\n\"${CAPIOCL_DOC_NODE}\": 1\n"
                              "node42: 2\ngraph: []\n");
    EXPECT_THROW(parseConfiguration(yaml_path), capiocl::parser::ParserException);
    v2_test::write(json_path, "{\"version\":\"2.0\",\"name\":\"ok\","
                              "\"${CAPIOCL_DOC_NODE}\":1,\"node42\":2,\"graph\":[]}");
    EXPECT_THROW(parseConfiguration(json_path), capiocl::parser::ParserException);

    std::filesystem::remove(yaml_path);
    std::filesystem::remove(json_path);
}

#endif // CAPIO_CL_TEST_V2_HPP
