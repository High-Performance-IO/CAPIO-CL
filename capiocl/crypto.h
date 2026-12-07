#ifndef CAPIO_CL_CRYPTO_H
#define CAPIO_CL_CRYPTO_H
#include <string>

namespace capiocl::engine {

/**
 * @brief Read only encryption settings of a CAPIO-CL entry.
 *
 * The algorithm and the key may contain ${NAME} references to environment variables. They are
 * stored as written, and resolved against the environment each time getAlgorithm() or getKey() is
 * called.
 */
class CryptoConfig final {
    std::string algorithm;
    long block_size = 0;
    std::string key;

  public:
    /// @brief Block size used when only the algorithm is given
    static constexpr long DEFAULT_BLOCK_SIZE = 4096;

    /// @brief Settings of an entry which is not encrypted
    CryptoConfig() = default;

    /**
     * @brief Settings of an encrypted entry
     * @param algorithm Encryption algorithm
     * @param block_size Size in bytes of the encrypted blocks
     * @param key Secret key, preferably a ${NAME} reference. May be empty
     * @throws std::invalid_argument if the algorithm is empty, the block size is not positive, or
     * an environment reference is malformed
     */
    explicit CryptoConfig(const std::string &algorithm, long block_size = DEFAULT_BLOCK_SIZE,
                          const std::string &key = "");

    /// @brief whether the entry is encrypted
    [[nodiscard]] bool isEnabled() const;

    /**
     * @brief Get the encryption algorithm, with environment references resolved
     * @throws std::invalid_argument if a referenced variable is not set
     */
    [[nodiscard]] std::string getAlgorithm() const;

    /// @brief Get the size in bytes of the encrypted blocks
    [[nodiscard]] long getBlockSize() const;

    /**
     * @brief Get the secret key, with environment references resolved
     * @throws std::invalid_argument if a referenced variable is not set
     */
    [[nodiscard]] std::string getKey() const;

    /// @brief Get the encryption algorithm as configured, without resolving references
    [[nodiscard]] const std::string &getRawAlgorithm() const;

    /// @brief Get the secret key as configured, without resolving references
    [[nodiscard]] const std::string &getRawKey() const;

    /// @brief whether the key contains text which is not an environment reference
    [[nodiscard]] bool hasLiteralKey() const;

    /// @brief check for equality of the configured settings
    bool operator==(const CryptoConfig &other) const;

    /// @brief check for inequality
    bool operator!=(const CryptoConfig &other) const;
};

} // namespace capiocl::engine

#endif // CAPIO_CL_CRYPTO_H
