#ifndef CAPIO_CL_ENVIRONMENT_H
#define CAPIO_CL_ENVIRONMENT_H
#include <string>

/// @brief Namespace containing the handling of environment variable references in CAPIO-CL
namespace capiocl::environment {

/**
 * @brief Check that every `${` in a string starts a well formed `${NAME}` reference, where NAME
 * matches [A-Za-z_][A-Za-z0-9_]*. The variables are not required to be set.
 * @param input String to check
 * @throws std::invalid_argument if a reference is malformed
 */
void validate(const std::string &input);

/**
 * @brief Replace every `${NAME}` reference in a string with the value of the environment variable
 * NAME, as read at the time of the call. Values are not expanded recursively.
 * @param input String to resolve
 * @return The resolved string
 * @throws std::invalid_argument if a reference is malformed or the variable is not set
 */
std::string resolve(const std::string &input);

/**
 * @brief Check whether a string contains anything besides `${NAME}` references
 * @param input String to check
 * @return true if some of the text of @p input is literal
 * @throws std::invalid_argument if a reference is malformed
 */
bool hasLiteralText(const std::string &input);

} // namespace capiocl::environment

#endif // CAPIO_CL_ENVIRONMENT_H
