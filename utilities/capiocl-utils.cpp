#include <args.hxx>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>

#include "capiocl.hpp"
#include "capiocl/configuration.h"
#include "capiocl/engine.h"
#include "capiocl/parser.h"
#include "capiocl/serializer.h"

#ifdef _INTERACTIVE_BUILDER
#include "capio_cl_builder.h"
#endif

namespace {

constexpr char GREEN[] = "\033[0;32m", RED[] = "\033[0;31m", RESET[] = "\033[0m";

/// Validate a document against every version of the language known by the parser
int validate(const std::filesystem::path &path) {
    std::string declared;
    try {
        declared = capiocl::parser::Parser::getDocumentVersion(path);
    } catch (const std::exception &e) {
        std::cerr << RED << "Cannot read " << path.string() << ": " << e.what() << RESET
                  << std::endl;
        return 2;
    }

    bool valid = false;
    for (const auto &version : capiocl::parser::Parser::getVersions()) {
        std::string reason;
        const bool ok = capiocl::parser::Parser::validate(path, version, &reason);
        valid         = valid || ok;
        if (ok) {
            std::cout << GREEN << "\u2714" << RESET << " CAPIO-CL " << version << std::endl;
        } else {
            std::cout << RED << "\u2718" << RESET << " CAPIO-CL " << version << " (" << reason
                      << ")" << std::endl;
        }
    }
    std::cout << "Declared version: " << declared << std::endl;
    return valid ? 0 : 1;
}

/// Rewrite a document with the latest version of the language
int upgrade(const std::filesystem::path &path, std::filesystem::path output) {
    const std::string latest = capiocl::parser::Parser::getVersions().back();

    std::string version;
    try {
        version = capiocl::parser::Parser::getDocumentVersion(path);
    } catch (const std::exception &e) {
        std::cerr << RED << "Cannot read " << path.string() << ": " << e.what() << RESET
                  << std::endl;
        return 2;
    }
    if (version == latest) {
        std::cout << path.string() << " is already at the latest version (" << latest << ")"
                  << std::endl;
        return 0;
    }

    if (output.empty()) {
        output = path;
        // 2.0 documents are written as YAML
        output.replace_filename(path.stem().string() + "_" + latest + ".yaml");
    }

    try {
        // the monitors are of no use to a conversion, and neither is the TOML file named by the
        // document: it is not loaded, but it is kept in the upgraded document
        const capiocl::configuration::CapioClConfiguration config(
            std::unordered_map<std::string, std::string>{
                {"capiocl.config_path", path.string()},
                {"capiocl.load_configuration_file", "false"},
                {"capiocl.monitor.mcast.enabled", "false"},
                {"capiocl.monitor.filesystem.enabled", "false"}});
        const std::unique_ptr<capiocl::engine::Engine> engine(
            capiocl::parser::Parser::parse(config));
        capiocl::serializer::Serializer::dump(*engine, output, false, latest);
    } catch (const std::exception &e) {
        std::cerr << RED << "Cannot upgrade " << path.string() << ": " << e.what() << RESET
                  << std::endl;
        return 1;
    }

    std::cout << "Upgraded " << version << " -> " << latest << ": " << output.string() << std::endl;
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    args::ArgumentParser parser("CAPIO-CL Utilities");
    args::HelpFlag help(parser, "help", "Display this help menu", {'h', "help"});
    args::Group commands(parser, "commands");
    int status = 0;

    args::Command validate_command(
        commands, "validate", "Check a configuration file against every version of CAPIO-CL",
        [&](args::Subparser &sub) {
            args::Positional<std::string> file(sub, "file", "Configuration file",
                                               args::Options::Required);
            sub.Parse();
            status = validate(args::get(file));
        });

    args::Command upgrade_command(
        commands, "upgrade", "Rewrite a configuration file with the latest version of CAPIO-CL",
        [&](args::Subparser &sub) {
            args::Positional<std::string> file(sub, "file", "Configuration file",
                                               args::Options::Required);
            args::ValueFlag<std::string> output(
                sub, "output", "Output file (default: <file>_<version>)", {'o', "output"});
            sub.Parse();
            status = upgrade(args::get(file), output ? args::get(output) : std::string());
        });

#ifdef _INTERACTIVE_BUILDER
    args::Command build_command(commands, "build",
                                "Interactively build a CAPIO-CL configuration file",
                                [&](args::Subparser &sub) {
                                    sub.Parse();
                                    capio_cl_builder();
                                });
#endif

    try {
        parser.ParseCLI(argc, argv);
    } catch (const args::Help &) {
        std::cout << parser;
        return 0;
    } catch (const args::Error &e) {
        std::cerr << e.what() << std::endl << parser;
        return 2;
    }
    return status;
}
