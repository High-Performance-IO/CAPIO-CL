#ifndef CAPIO_CL_TEST_VERSIONS_HPP
#define CAPIO_CL_TEST_VERSIONS_HPP

#include <map>
#include <set>

#define VERSIONS_SUITE_NAME TestVersions

namespace versions_test {
/// A document of each version of the language
const std::map<std::string, std::filesystem::path> DOCUMENTS = {
    {capiocl::CAPIO_CL_VERSION::V1, "/tmp/capio_cl_jsons/V1.0/test0.json"},
    {capiocl::CAPIO_CL_VERSION::V1_1, "/tmp/capio_cl_jsons/V1.1/test0.json"},
    {capiocl::CAPIO_CL_VERSION::V2, "/tmp/capio_cl_jsons/V2.0/example.yaml"},
};
} // namespace versions_test

TEST(VERSIONS_SUITE_NAME, testGetVersions) {
    const auto versions = capiocl::parser::Parser::getVersions();
    ASSERT_FALSE(versions.empty());
    EXPECT_EQ(versions.front(), capiocl::CAPIO_CL_VERSION::V1);
    EXPECT_EQ(versions.back(), capiocl::CAPIO_CL_VERSION::V2);
    EXPECT_EQ(std::set<std::string>(versions.begin(), versions.end()).size(), versions.size());
}

TEST(VERSIONS_SUITE_NAME, testEveryVersionHasADocument) {
    for (const auto &version : capiocl::parser::Parser::getVersions()) {
        EXPECT_TRUE(versions_test::DOCUMENTS.count(version)) << "no test document for " << version;
    }
}

TEST(VERSIONS_SUITE_NAME, testDocumentVersion) {
    for (const auto &[version, path] : versions_test::DOCUMENTS) {
        EXPECT_EQ(capiocl::parser::Parser::getDeclaredVersion(path), version);
    }
    EXPECT_ANY_THROW(capiocl::parser::Parser::getDeclaredVersion("/tmp/capio_cl_no_such_file"));
}

TEST(VERSIONS_SUITE_NAME, testValidate) {
    for (const auto &version : capiocl::parser::Parser::getVersions()) {
        for (const auto &[document_version, path] : versions_test::DOCUMENTS) {
            std::string reason;
            const bool valid = capiocl::parser::Parser::validate(path, version, &reason);
            // a document is valid for the version it declares only
            EXPECT_EQ(valid, version == document_version)
                << path << " checked as " << version << ": " << reason;
            EXPECT_EQ(valid, reason.empty());
        }
    }
}

TEST(VERSIONS_SUITE_NAME, testValidateFailures) {
    std::string reason;
    EXPECT_FALSE(capiocl::parser::Parser::validate(
        versions_test::DOCUMENTS.at(capiocl::CAPIO_CL_VERSION::V2), "9.9", &reason));
    EXPECT_NE(reason.find("9.9"), std::string::npos);

    reason.clear();
    EXPECT_FALSE(capiocl::parser::Parser::validate("/tmp/capio_cl_no_such_file",
                                                   capiocl::CAPIO_CL_VERSION::V2, &reason));
    EXPECT_FALSE(reason.empty());

    // the reason is optional
    EXPECT_FALSE(capiocl::parser::Parser::validate("/tmp/capio_cl_no_such_file", "9.9"));
}

#endif // CAPIO_CL_TEST_VERSIONS_HPP
