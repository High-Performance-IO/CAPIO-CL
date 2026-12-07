#ifndef CAPIO_CL_PARSER_H
#define CAPIO_CL_PARSER_H
#include <filesystem>
#include <jsoncons/basic_json.hpp>
#include <jsoncons_ext/jsonschema/jsonschema.hpp>

/// @brief Namespace containing the CAPIO-CL parsers components
namespace capiocl::parser {

/**
 * @brief Custom exception thrown when parsing a CAPIO-CL configuration file by Parser
 */
class ParserException final : public std::exception {
    std::string message;

  public:
    /**
     * @brief Construct a new CAPIO-CL Exception
     * @param msg Error Message that raised this exception
     */
    explicit ParserException(const std::string &msg);

    /**
     * Get the description of the error causing the exception
     * @return
     */
    [[nodiscard]] const char *what() const noexcept override { return message.c_str(); }
};

/// @brief Contains the code to parse a JSON or YAML based CAPIO-CL configuration file
class Parser final {

    /// @brief Available parsers for CAPIO-CL
    struct available_parsers {
        /**
         * Parser for the V1 Specification of the CAPIO-CL language
         * @param source Path of CAPIO-CL configuration file
         * @param resolve_prefix Prefix to prepend to path if found to be relative
         * @param store_only_in_memory Flag to set to returned instance of Engine if required to
         * store all files in memory
         * @param config An externally provided configuration to be used within the CAPIO-CL engine
         * instance that will be started up
         * @return Parsed Engine.
         */
        static engine::Engine *parse_v1(const std::filesystem::path &source,
                                        const std::filesystem::path &resolve_prefix,
                                        bool store_only_in_memory,
                                        const configuration::CapioClConfiguration *config);

        /**
         * Parser for the V1.1 Specification of the CAPIO-CL language
         * @param source Path of CAPIO-CL configuration file
         * @param resolve_prefix Prefix to prepend to path if found to be relative
         * @param store_only_in_memory Flag to set to returned instance of Engine if required to
         * store all files in memory
         * @param config An externally provided configuration to be used within the
         * CAPIO-CL engine instance that will be started up
         * @return Parsed Engine.
         */
        static engine::Engine *parse_v1_1(const std::filesystem::path &source,
                                          const std::filesystem::path &resolve_prefix,
                                          bool store_only_in_memory,
                                          const configuration::CapioClConfiguration *config);

        /**
         * Parser for the V2 Specification of the CAPIO-CL language
         * @param source Path of CAPIO-CL configuration file
         * @param resolve_prefix Prefix to prepend to path if found to be relative
         * @param store_only_in_memory Flag to set to returned instance of Engine if required to
         * store all files in memory
         * @param config An externally provided configuration to be used within the
         * CAPIO-CL engine instance that will be started up
         * @return Parsed Engine.
         */
        static engine::Engine *parse_v2(const std::filesystem::path &source,
                                        const std::filesystem::path &resolve_prefix,
                                        bool store_only_in_memory,
                                        const configuration::CapioClConfiguration *config);
    };

    /// @brief A version of the language: the schema of its documents and the function parsing them
    struct Release {
        const char *version;
        const char *schema;
        engine::Engine *(*parse)(const std::filesystem::path &, const std::filesystem::path &, bool,
                                 const configuration::CapioClConfiguration *);
    };

    /**
     * @brief The versions of the language known by the parser, from the oldest to the latest.
     * This is the only place to extend to support a new version.
     */
    static const std::vector<Release> &releases();

    /**
     * Load a json Schema into memory from a byte encoded array castable to a const char[]
     * @param data Array of byte encoded json Schema
     * @return The generated
     */
    static jsoncons::jsonschema::json_schema<jsoncons::json> loadSchema(const char *data);

  protected:
    /**
     * Resolve (if relative) a path to an absolute one using the provided prefix
     * @param path Path to resolve
     * @param prefix Prefix
     * @return Absolute path constructed from path
     */
    static std::filesystem::path resolve(std::filesystem::path path,
                                         const std::filesystem::path &prefix);

    /**
     * @brief Build the engine of a document: load the TOML file it names, then apply the caller's
     * configuration on top. Setting capiocl.load_configuration_file to "false" skips the TOML file,
     * for tools which only read documents.
     * @param doc The document
     * @param config Configuration of the caller, or nullptr
     * @param runtime Receives the merged configuration; the engine is built from it
     * @return A new engine, owned by the caller
     */
    static engine::Engine *makeEngine(const jsoncons::json &doc,
                                      const configuration::CapioClConfiguration *config,
                                      configuration::CapioClConfiguration &runtime);

  public:
    /**
     * @brief Get the versions of the CAPIO-CL language that can be parsed
     * @return The versions, from the oldest to the latest
     */
    static std::vector<std::string> getVersions();

    /**
     * @brief Get the version a document declares. Documents which declare none are of version 1.0
     * @param source CAPIO-CL document, in JSON or YAML
     * @throws ParserException if the file cannot be opened or decoded
     */
    static std::string getDeclaredVersion(const std::filesystem::path &source);

    /**
     * @brief Check a document against the schema of a version of the language
     * @param source CAPIO-CL document, in JSON or YAML
     * @param version Version to check the document against, one of getVersions()
     * @param reason If not null, it is set to why the check failed
     * @return true if the document is valid for @p version
     */
    static bool validate(const std::filesystem::path &source, const std::string &version,
                         std::string *reason = nullptr);

    /** Build an engine using only CAPIO-CL runtime configuration parameters. */
    static engine::Engine *parse(const configuration::CapioClConfiguration &config);

    /**
     * Validate a CAPIO-CL configuration file according to the JSON schema of the language
     * @param doc The loaded CAPIO-CL configuration file
     * @param str_schema Raw JSON schema to use
     */
    static void validate_json(const jsoncons::json &doc, const char *str_schema);
};
} // namespace capiocl::parser

#endif // CAPIO_CL_PARSER_H
