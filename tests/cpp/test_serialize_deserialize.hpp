#ifndef CAPIO_CL_TEST_SERIALIZE_DESERIALIZE_HPP
#define CAPIO_CL_TEST_SERIALIZE_DESERIALIZE_HPP

#include <fstream>

#define SERIALIZE_DESERIALIZE_SUITE_NAME TestSerializeAndDeserialize

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testSerializeParseCAPIOCLV1) {
    for (const auto &_cl_version : CAPIO_CL_SERIALIZABLE_VERSIONS) {
        const std::filesystem::path path("./config.json");
        const std::string workflow_name = "demo";
        const std::string file_1_name = "file1.txt", file_2_name = "file2.txt",
                          file_3_name = "my_command_history.txt", file_4_name = "/tmp";
        std::string producer_name = "_first", consumer_name = "_last",
                    intermediate_name = "_middle";

        capiocl::engine::Engine engine;
        engine.setWorkflowName(workflow_name);
        engine.addProducer(file_1_name, producer_name);
        engine.addConsumer(file_1_name, intermediate_name);
        engine.addProducer(file_2_name, intermediate_name);
        engine.addConsumer(file_2_name, consumer_name);
        engine.addConsumer(file_1_name, consumer_name);

        engine.setStoreFileInMemory(file_1_name);
        engine.setCommitRule(file_1_name, capiocl::commitRules::ON_CLOSE);
        engine.setCommitedCloseNumber(file_1_name, 3);
        engine.setFireRule(file_1_name, capiocl::fireRules::UPDATE);
        engine.setPermanent(file_1_name, true);

        engine.setStoreFileInFileSystem(file_2_name);
        engine.setCommitRule(file_2_name, capiocl::commitRules::ON_TERMINATION);
        engine.setFireRule(file_1_name, capiocl::fireRules::NO_UPDATE);

        engine.addProducer(file_3_name, producer_name);
        engine.addProducer(file_3_name, consumer_name);
        engine.addProducer(file_3_name, intermediate_name);
        engine.setExclude(file_3_name, true);

        engine.setCommitRule(file_4_name, capiocl::commitRules::ON_N_FILES);
        engine.setFireRule(file_4_name, capiocl::fireRules::NO_UPDATE);
        engine.setDirectoryFileCount(file_4_name, 10);
        engine.addProducer(file_4_name, intermediate_name);

        engine.print();

        capiocl::serializer::Serializer::dump(engine, path, false, _cl_version);

        std::filesystem::path resolve = "";
        auto new_engine               = parseConfiguration(path, resolve);

        EXPECT_TRUE(new_engine->getWorkflowName() == workflow_name);
        EXPECT_TRUE(engine == *new_engine);

        auto new_engine1 = parseConfiguration(path, resolve, true);
        EXPECT_EQ(new_engine1->getFileToStoreInMemory().size(), engine.size());

        std::filesystem::remove(path);
    }
}

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testSerializeParseCAPIOCLV1NcloseNfiles) {
    for (const auto &_cl_version : CAPIO_CL_SERIALIZABLE_VERSIONS) {

        const std::filesystem::path path("./config.json");
        const std::string workflow_name = "demo";
        const std::string file_1_name   = "file1.txt";
        std::string producer_name = "_first", consumer_name = "_last";

        capiocl::engine::Engine engine;
        engine.setWorkflowName(workflow_name);

        engine.setDirectory(file_1_name);
        engine.setDirectoryFileCount(file_1_name, 10);
        engine.addProducer(file_1_name, producer_name);
        engine.addConsumer(file_1_name, consumer_name);

        capiocl::serializer::Serializer::dump(engine, path, false, _cl_version);

        std::filesystem::path resolve = "";
        auto new_engine               = parseConfiguration(path, resolve);

        EXPECT_TRUE(new_engine->getWorkflowName() == workflow_name);
        EXPECT_TRUE(engine == *new_engine);

        std::filesystem::remove(path);
    }
}

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testSerializeParseCAPIOCLV1FileDeps) {
    for (const auto &_cl_version : CAPIO_CL_SERIALIZABLE_VERSIONS) {
        const std::filesystem::path path("./config.json");
        const std::string workflow_name = "demo";
        const std::string file_1_name = "file1.txt", file_2_name = "file2.txt",
                          file_3_name = "file3.txt";
        std::string producer_name = "_first", consumer_name = "_last";

        capiocl::engine::Engine engine;
        engine.setWorkflowName(workflow_name);

        engine.newFile(file_1_name);
        engine.newFile(file_2_name);
        engine.addProducer(file_1_name, producer_name);
        engine.addProducer(file_2_name, producer_name);

        engine.newFile(file_3_name);
        engine.addConsumer(file_3_name, consumer_name);
        engine.addProducer(file_3_name, producer_name);
        engine.setCommitRule(file_3_name, capiocl::commitRules::ON_FILE);
        engine.setFileDeps(file_3_name, {file_1_name, file_2_name});

        engine.print();
        capiocl::serializer::Serializer::dump(engine, path, false, _cl_version);

        std::filesystem::path resolve = "";
        auto new_engine               = parseConfiguration(path, resolve);

        EXPECT_TRUE(new_engine->getWorkflowName() == workflow_name);
        EXPECT_TRUE(engine == *new_engine);

        std::filesystem::remove(path);
    }
}

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testSerializeCommitOnCloseCountNoCommitRule) {
    for (const auto &_cl_version : CAPIO_CL_SERIALIZABLE_VERSIONS) {
        const std::filesystem::path path("./config.json");
        const std::string workflow_name = "demo";
        const std::string file_1_name   = "file1.txt";
        std::string producer_name = "_first", consumer_name = "_last";

        capiocl::engine::Engine engine;
        engine.setWorkflowName(workflow_name);

        engine.newFile(file_1_name);
        engine.addProducer(file_1_name, producer_name);
        engine.setCommitRule(file_1_name, capiocl::commitRules::ON_TERMINATION);
        engine.setCommitedCloseNumber(file_1_name, 10);

        engine.print();
        capiocl::serializer::Serializer::dump(engine, path, false, _cl_version);

        std::filesystem::path resolve = "";
        auto new_engine               = parseConfiguration(path, resolve);

        EXPECT_TRUE(new_engine->getWorkflowName() == workflow_name);
        EXPECT_FALSE(engine == *new_engine);
        engine.setCommitRule(file_1_name, capiocl::commitRules::ON_CLOSE);
        EXPECT_TRUE(engine == *new_engine);

        std::filesystem::remove(path);
    }
}

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testCompressedSerializationUsesLongestPrefix) {
    for (const auto &_cl_version : CAPIO_CL_SERIALIZABLE_VERSIONS) {
        const std::filesystem::path config_path("./compressed-config.json");
        const std::vector<std::string> regular = {"/data/one", "/data/two"};
        const std::vector<std::string> special = {"/data/special/one", "/data/special/two"};
        std::string producer = "producer", consumer = "consumer";

        capiocl::engine::Engine engine;
        for (const auto &path : regular) {
            engine.addProducer(path, producer);
            engine.addConsumer(path, consumer);
            engine.setCommitRule(path, capiocl::commitRules::ON_CLOSE);
            engine.setCommitedCloseNumber(path, 2);
            engine.setFireRule(path, capiocl::fireRules::NO_UPDATE);
            engine.setStoreFileInMemory(path);
            engine.setPermanent(path, true);
        }
        for (const auto &path : special) {
            engine.addProducer(path, producer);
            engine.addConsumer(path, consumer);
            engine.setCommitRule(path, capiocl::commitRules::ON_TERMINATION);
            engine.setFireRule(path, capiocl::fireRules::UPDATE);
        }

        capiocl::serializer::Serializer::dump(engine, config_path, true, _cl_version);
        auto compressed  = parseConfiguration(config_path);
        const auto paths = compressed->getPaths();

        EXPECT_EQ(paths.size(), 2);
        EXPECT_NE(std::find(paths.begin(), paths.end(), "/data/*"), paths.end());
        EXPECT_NE(std::find(paths.begin(), paths.end(), "/data/special/*"), paths.end());

        EXPECT_EQ(compressed->getCommitRule(regular.front()), capiocl::commitRules::ON_CLOSE);
        EXPECT_EQ(compressed->getCommitCloseCount(regular.front()), 2);
        EXPECT_EQ(compressed->getFireRule(regular.front()), capiocl::fireRules::NO_UPDATE);
        EXPECT_TRUE(compressed->isStoredInMemory(regular.front()));
        EXPECT_TRUE(compressed->isPermanent(regular.front()));
        EXPECT_TRUE(compressed->isProducer(regular.front(), "producer"));
        EXPECT_TRUE(compressed->isConsumer(regular.front(), "consumer"));

        EXPECT_EQ(compressed->getCommitRule(special.front()), capiocl::commitRules::ON_TERMINATION);
        EXPECT_EQ(compressed->getFireRule(special.front()), capiocl::fireRules::UPDATE);
        EXPECT_FALSE(compressed->isStoredInMemory(special.front()));
        EXPECT_FALSE(compressed->isPermanent(special.front()));
        EXPECT_TRUE(compressed->isProducer(special.front(), "producer"));
        EXPECT_TRUE(compressed->isConsumer(special.front(), "consumer"));

        std::filesystem::remove(config_path);
    }
}

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testCompressedSerializationGroupsThousandsOfFiles) {
    for (const auto &_cl_version : CAPIO_CL_SERIALIZABLE_VERSIONS) {
        const std::filesystem::path config_path("./large-compressed-config.json");
        std::string producer = "producer";
        capiocl::engine::Engine engine;

        for (int i = 0; i < 5000; ++i) {
            const auto path = "/data/regular/file-" + std::to_string(i);
            engine.addProducer(path, producer);
            engine.setCommitRule(path, capiocl::commitRules::ON_CLOSE);
        }
        for (int i = 0; i < 1000; ++i) {
            const auto path = "/data/special/file-" + std::to_string(i);
            engine.addProducer(path, producer);
            engine.setCommitRule(path, capiocl::commitRules::ON_TERMINATION);
        }

        capiocl::serializer::Serializer::dump(engine, config_path, true, _cl_version);
        std::vector<std::string> paths;
        if (_cl_version == capiocl::CAPIO_CL_VERSION::V2) {
            // 2.0 is always written as YAML: read it back with the parser
            const std::unique_ptr<capiocl::engine::Engine> parsed(parseConfiguration(config_path));
            for (const auto &path : parsed->getPaths()) {
                paths.push_back(path);
            }
        } else {
            std::ifstream config(config_path);
            const auto doc = jsoncons::json::parse(config);
            paths          = doc["IO_Graph"][0]["output_stream"].as<std::vector<std::string>>();
        }

        EXPECT_EQ(paths.size(), 2);
        EXPECT_NE(std::find(paths.begin(), paths.end(), "/data/regular/*"), paths.end());
        EXPECT_NE(std::find(paths.begin(), paths.end(), "/data/special/*"), paths.end());

        std::filesystem::remove(config_path);
    }
}

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testParserResolveAbsolute) {
    for (const auto &_cl_version : CAPIO_CL_AVAIL_VERSIONS) {
        const std::filesystem::path json_path("/tmp/capio_cl_jsons/V" + _cl_version +
                                              "/test0.json");
        auto engine = parseConfiguration(json_path, "/tmp");
        EXPECT_TRUE(engine->getWorkflowName() == "test");
        EXPECT_TRUE(engine->contains("/tmp/file"));
        EXPECT_TRUE(engine->contains("/tmp/file1"));
        EXPECT_TRUE(engine->contains("/tmp/file2"));
        EXPECT_TRUE(engine->contains("/tmp/file3"));
    }
}

TEST(SERIALIZE_DESERIALIZE_SUITE_NAME, testNoStorageSection) {

    for (const auto &_cl_version : CAPIO_CL_AVAIL_VERSIONS) {
        const std::filesystem::path json_path("/tmp/capio_cl_jsons/V" + _cl_version +
                                              "/test24.json");
        auto engine = parseConfiguration(json_path, "/tmp");
        EXPECT_TRUE(engine->getWorkflowName() == "test");
        EXPECT_TRUE(engine->contains("/tmp/file"));
        EXPECT_TRUE(engine->contains("/tmp/file1"));
    }
}
#endif // CAPIO_CL_TEST_SERIALIZE_DESERIALIZE_HPP
