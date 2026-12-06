#ifndef CAPIO_CL_DOCUMENT_H
#define CAPIO_CL_DOCUMENT_H
#include <filesystem>
#include <ostream>

#include <jsoncons/json.hpp>

#include "capiocl/configuration.h"
#include "capiocl/engine.h"

/// @brief Namespace containing the reading and writing of CAPIO-CL documents, in JSON or YAML
namespace capiocl::document {

/**
 * @brief Check whether a path has a YAML extension (.yaml or .yml)
 * @param path Path to check
 * @return true if the path names a YAML file
 */
bool isYamlPath(const std::filesystem::path &path);

/**
 * @brief Load a CAPIO-CL document. The format is chosen by the extension (.json, .yaml, .yml).
 * For any other extension, a document starting with '{' or '/' is read as JSON, otherwise as YAML.
 * @param source File to load
 * @return The document
 * @throws capiocl::parser::ParserException if the file cannot be opened or is not valid YAML
 * @throws jsoncons::json_exception if the file is not valid JSON
 */
jsoncons::json load(const std::filesystem::path &source);

/**
 * @brief Build the engine of a document: load the TOML file it names, then apply the caller's
 * configuration on top. Setting capiocl.load_configuration_file to "false" skips the TOML file, for
 * tools which only read documents.
 * @param doc The document
 * @param config Configuration of the caller, or nullptr
 * @param runtime Receives the merged configuration; the engine is built from it
 * @return A new engine, owned by the caller
 */
engine::Engine *makeEngine(const jsoncons::json &doc,
                           const configuration::CapioClConfiguration *config,
                           configuration::CapioClConfiguration &runtime);

/**
 * @brief Write a document as YAML, keeping the order of the keys
 * @param doc Document to write
 * @param out Output stream
 */
void writeYaml(const jsoncons::ojson &doc, std::ostream &out);

} // namespace capiocl::document

#endif // CAPIO_CL_DOCUMENT_H
