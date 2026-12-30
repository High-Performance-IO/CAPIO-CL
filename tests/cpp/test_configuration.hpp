#ifndef CAPIO_CL_TEST_CONFIGURATION_HPP
#define CAPIO_CL_TEST_CONFIGURATION_HPP

#include <cstdlib>
#include <fstream>
#include <optional>

#define CONFIGURATION_SUITE_NAME TestTOMLConfiguration
#include "capiocl/configuration.h"

namespace configuration_test {

class ScopedEnvVar {
    std::string name;
    std::optional<std::string> previous;

  public:
    ScopedEnvVar(std::string var_name, std::optional<std::string> value)
        : name(std::move(var_name)) {
        if (const char *current = std::getenv(name.c_str()); current != nullptr) {
            previous = current;
        }
        if (value.has_value()) {
            setenv(name.c_str(), value->c_str(), 1);
        } else {
            unsetenv(name.c_str());
        }
    }

    ~ScopedEnvVar() {
        if (previous.has_value()) {
            setenv(name.c_str(), previous->c_str(), 1);
        } else {
            unsetenv(name.c_str());
        }
    }
};

} // namespace configuration_test

TEST(CONFIGURATION_SUITE_NAME, TestLoadConfiguration) {
    capiocl::engine::Engine engine;
    engine.loadConfiguration("/tmp/capio_cl_tomls/sample1.toml");
    EXPECT_TRUE(true);
}

TEST(CONFIGURATION_SUITE_NAME, TestLoadEmptyPath) {
    capiocl::engine::Engine engine;
    EXPECT_THROW(engine.loadConfiguration(""),
                 capiocl::configuration::CapioClConfigurationException);
}

TEST(CONFIGURATION_SUITE_NAME, TestGetParameter) {
    capiocl::configuration::CapioClConfiguration config;
    config.load("/tmp/capio_cl_tomls/sample1.toml");

    int int_value;
    config.getParameter("capiocl.monitor.mcast.delay_ms", &int_value, -1);
    EXPECT_EQ(int_value, 300);
    config.getParameter("not.a.valid.key", &int_value, 42);
    EXPECT_EQ(int_value, 42);

    std::string string_value;
    config.getParameter("capiocl.monitor.mcast.commit.ip", &string_value, "fallback");
    EXPECT_EQ(string_value, "224.224.224.3");
    config.getParameter("not.a.valid.key", &string_value, "fallback");
    EXPECT_EQ(string_value, "fallback");
    config.getParameter("capiocl.monitor.filesystem.metadata_dir", &string_value, "fallback");
    EXPECT_EQ(string_value, "/tmp/capiocl-metadata");

    EXPECT_THROW(config.getParameter("capiocl.workflow_name", &int_value, 0),
                 std::invalid_argument);
}

TEST(CONFIGURATION_SUITE_NAME, TestConstructFromMap) {
    capiocl::configuration::CapioClConfiguration config(
        std::unordered_map<std::string, std::string>{{"capiocl.workflow_name", "test-workflow"}});
    std::string workflow_name;
    config.getParameter("capiocl.workflow_name", &workflow_name, "fallback");
    EXPECT_EQ(workflow_name, "test-workflow");
    EXPECT_EQ(capiocl::engine::Engine(config).getWorkflowName(), "test-workflow");
}

TEST(CONFIGURATION_SUITE_NAME, TestParseFromConfiguration) {
    capiocl::configuration::CapioClConfiguration config(
        std::unordered_map<std::string, std::string>{
            {"capiocl.workflow_name", "configured-workflow"},
            {"capiocl.config_path", "/tmp/capio_cl_jsons/V1.1/test24.json"},
            {"capiocl.monitor.mcast.enabled", "false"},
            {"capiocl.monitor.filesystem.enabled", "false"}});
    std::unique_ptr<capiocl::engine::Engine> engine(capiocl::parser::Parser::parse(config));
    EXPECT_EQ(engine->getWorkflowName(), "configured-workflow");
}

TEST(CONFIGURATION_SUITE_NAME, TestV1_1DocumentNamesTomlFile) {
    // test24.json names sample1.toml, which is loaded: the name of the document wins over the
    // one of the file
    const std::unordered_map<std::string, std::string> base{
        {"capiocl.config_path", "/tmp/capio_cl_jsons/V1.1/test24.json"},
        {"capiocl.monitor.mcast.enabled", "false"},
        {"capiocl.monitor.filesystem.enabled", "false"}};
    std::unique_ptr<capiocl::engine::Engine> engine(
        capiocl::parser::Parser::parse(capiocl::configuration::CapioClConfiguration(base)));
    EXPECT_EQ(engine->getWorkflowName(), "test");

    // parameters provided by the caller win
    auto overriding                     = base;
    overriding["capiocl.workflow_name"] = "from-caller";
    std::unique_ptr<capiocl::engine::Engine> overridden(
        capiocl::parser::Parser::parse(capiocl::configuration::CapioClConfiguration(overriding)));
    EXPECT_EQ(overridden->getWorkflowName(), "from-caller");
}

TEST(CONFIGURATION_SUITE_NAME, TestV1_1DocumentTomlFileNotLoaded) {
    const std::filesystem::path toml("./v1_1_missing.toml"), path("./v1_1_configuration.json");
    {
        // a valid document of the test suite, naming a TOML file
        std::ifstream in("/tmp/capio_cl_jsons/V1.1/test0.json");
        auto document             = jsoncons::json::parse(in);
        document["configuration"] = toml.string();
        std::ofstream out(path);
        out << document.to_string();
    }
    std::filesystem::remove(toml);
    const std::unordered_map<std::string, std::string> base{
        {"capiocl.config_path", path.string()},
        {"capiocl.monitor.mcast.enabled", "false"},
        {"capiocl.monitor.filesystem.enabled", "false"}};

    // the file does not exist: it is an error to load it
    EXPECT_ANY_THROW(
        capiocl::parser::Parser::parse(capiocl::configuration::CapioClConfiguration(base)));

    // but a tool which only reads documents can ask not to, and the file is kept when written
    auto unloaded                               = base;
    unloaded["capiocl.load_configuration_file"] = "false";
    std::unique_ptr<capiocl::engine::Engine> engine(
        capiocl::parser::Parser::parse(capiocl::configuration::CapioClConfiguration(unloaded)));
    EXPECT_GT(engine->size(), 0);
    const std::filesystem::path dump("./v1_1_configuration_dump.json");
    capiocl::serializer::Serializer::dump(*engine, dump, false, capiocl::CAPIO_CL_VERSION::V1_1);
    std::ifstream in(dump);
    const auto written = jsoncons::json::parse(in);
    EXPECT_EQ(written["configuration"].as<std::string>(), toml.string());
    std::filesystem::remove(dump);
    std::filesystem::remove(path);
}

TEST(CONFIGURATION_SUITE_NAME, TestParseRuntimeOnlyConfiguration) {
    capiocl::configuration::CapioClConfiguration config(
        std::unordered_map<std::string, std::string>{{"capiocl.workflow_name", "runtime-only"}});
    std::unique_ptr<capiocl::engine::Engine> engine(capiocl::parser::Parser::parse(config));
    EXPECT_EQ(engine->getWorkflowName(), "runtime-only");
}

TEST(CONFIGURATION_SUITE_NAME, TestFailureParsingTOML) {
    capiocl::configuration::CapioClConfiguration config;
    EXPECT_THROW(config.load("/tmp/capio_cl_tomls/sample0.toml"),
                 capiocl::configuration::CapioClConfigurationException);
}

TEST(CONFIGURATION_SUITE_NAME, testNoBackendLoaded) {
    capiocl::engine::Engine engine(false);
    engine.loadConfiguration("/tmp/capio_cl_tomls/sample2.toml");

    EXPECT_FALSE(engine.isCommitted("test"));
}

TEST(CONFIGURATION_SUITE_NAME, testNoBackendLoadedWithExplicitNoLoadOption) {
    capiocl::configuration::CapioClConfiguration config;
    config.load("/tmp/capio_cl_tomls/sample3.toml");

    std::string value;
    config.getParameter("capiocl.monitor.mcast.enabled", &value, "true");
    EXPECT_TRUE("false" == value);
    value = "";

    config.getParameter("capiocl.monitor.filesystem.enabled", &value, "true");
    EXPECT_TRUE("false" == value);
}

TEST(CONFIGURATION_SUITE_NAME, TestTomlEnvVarExpansion) {
    const configuration_test::ScopedEnvVar wf("CAPIOCL_TEST_WF", "env-workflow");
    const configuration_test::ScopedEnvVar dir("CAPIOCL_TEST_DIR", "/var/capio");
    const configuration_test::ScopedEnvVar sub("CAPIOCL_TEST_SUB", "node01");
    const configuration_test::ScopedEnvVar port("CAPIOCL_TEST_PORT", "14567");
    const configuration_test::ScopedEnvVar empty("CAPIOCL_TEST_EMPTY", "");
    const configuration_test::ScopedEnvVar outer("CAPIOCL_TEST_OUTER", "${CAPIOCL_TEST_WF}");
    const configuration_test::ScopedEnvVar unset("CAPIOCL_TEST_UNSET", std::nullopt);

    const auto path = std::filesystem::temp_directory_path() / "capiocl_env_expand.toml";
    {
        std::ofstream out(path);
        out << "[capiocl]\n"
            << "workflow_name = \"${CAPIOCL_TEST_WF}\"\n"
            << "literal_escape = \"$${CAPIOCL_TEST_UNSET}\"\n"
            << "lone_dollar = \"p$ssword$\"\n"
            << "empty_val = \"${CAPIOCL_TEST_EMPTY}\"\n"
            << "non_recursive = \"${CAPIOCL_TEST_OUTER}\"\n"
            << "[capiocl.monitor.filesystem]\n"
            << "metadata_dir = \"${CAPIOCL_TEST_DIR}/${CAPIOCL_TEST_SUB}/meta\"\n"
            << "[capiocl.monitor.mcast.commit]\n"
            << "port = \"${CAPIOCL_TEST_PORT}\"\n";
    }

    capiocl::configuration::CapioClConfiguration config;
    config.load(path);
    std::filesystem::remove(path);

    std::string str_val;
    config.getParameter("capiocl.workflow_name", &str_val, "");
    EXPECT_EQ(str_val, "env-workflow");
    config.getParameter("capiocl.monitor.filesystem.metadata_dir", &str_val, "");
    EXPECT_EQ(str_val, "/var/capio/node01/meta");
    config.getParameter("capiocl.literal_escape", &str_val, "");
    EXPECT_EQ(str_val, "${CAPIOCL_TEST_UNSET}");
    config.getParameter("capiocl.lone_dollar", &str_val, "");
    EXPECT_EQ(str_val, "p$ssword$");
    config.getParameter("capiocl.empty_val", &str_val, "fallback");
    EXPECT_EQ(str_val, "");
    config.getParameter("capiocl.non_recursive", &str_val, "");
    EXPECT_EQ(str_val, "${CAPIOCL_TEST_WF}");

    int int_val = 0;
    config.getParameter("capiocl.monitor.mcast.commit.port", &int_val, -1);
    EXPECT_EQ(int_val, 14567);
}

TEST(CONFIGURATION_SUITE_NAME, TestTomlEnvVarExpansionErrorsAndMapNonExpansion) {
    const configuration_test::ScopedEnvVar unset("CAPIOCL_TEST_UNSET", std::nullopt);
    const configuration_test::ScopedEnvVar set_wf("CAPIOCL_TEST_WF", "wf");
    const auto path = std::filesystem::temp_directory_path() / "capiocl_env_expand_err.toml";

    capiocl::configuration::CapioClConfiguration config(
        std::unordered_map<std::string, std::string>{
            {"capiocl.workflow_name", "${CAPIOCL_TEST_WF}"}});
    std::string preserved;
    config.getParameter("capiocl.workflow_name", &preserved, "");
    EXPECT_EQ(preserved, "${CAPIOCL_TEST_WF}");

    for (const auto *bad_value :
         {"${CAPIOCL_TEST_UNSET}", "${UNCLOSED", "${}", "${1BAD}", "${BAD-NAME}"}) {
        {
            std::ofstream out(path);
            out << "[capiocl]\nworkflow_name = \"ok\"\nkey = \"" << bad_value << "\"\n";
        }
        EXPECT_THROW(config.load(path), capiocl::configuration::CapioClConfigurationException)
            << bad_value;
        // Failed load leaves existing configuration unchanged
        config.getParameter("capiocl.workflow_name", &preserved, "");
        EXPECT_EQ(preserved, "${CAPIOCL_TEST_WF}");
    }
    std::filesystem::remove(path);
}

#endif // CAPIO_CL_TEST_CONFIGURATION_HPP
