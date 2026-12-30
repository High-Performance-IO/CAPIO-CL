#ifndef CAPIO_CL_ENVIRONMENT_H
#define CAPIO_CL_ENVIRONMENT_H

#include <string>
#include <string_view>

/// @brief Namespace containing environment variable expansion for configuration and document files
namespace capiocl::environment {

/**
 * @brief Check whether a string is a valid POSIX environment variable name.
 * @param name Candidate variable name between `${` and `}`.
 * @return true if @p name matches `[A-Za-z_][A-Za-z0-9_]*`.
 */
bool isValidName(std::string_view name);

/**
 * @brief Expand `${ENV_VAR}` references in a configuration or document string.
 *
 * Performs a single left-to-right pass, replacing each `${NAME}` reference with
 * `std::getenv(NAME)` and `$${` with literal `${`. Values read from the environment are not
 * expanded recursively.
 *
 * @param text Raw text read from a configuration or document file.
 * @param key Configuration key or document path used in error messages.
 * @param origin Description of the source file used in error messages.
 * @return The expanded string.
 * @throws std::runtime_error if a reference is unclosed, has an invalid variable name, or names an
 * unset environment variable.
 */
std::string expand(const std::string &text, const std::string &key, const std::string &origin);

} // namespace capiocl::environment

#endif // CAPIO_CL_ENVIRONMENT_H
