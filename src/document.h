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
 * @brief Write a document as YAML, keeping the order of the keys
 * @param doc Document to write
 * @param out Output stream
 */
void writeYaml(const jsoncons::ojson &doc, std::ostream &out);

} // namespace capiocl::document

#endif // CAPIO_CL_DOCUMENT_H
