#include <stdexcept>

#include "capiocl/crypto.h"
#include "capiocl/environment.h"

capiocl::engine::CryptoConfig::CryptoConfig(const std::string &algorithm, const long block_size,
                                            const std::string &key)
    : algorithm(algorithm), block_size(block_size), key(key) {
    if (algorithm.empty() || block_size <= 0) {
        throw std::invalid_argument("Encryption requires an algorithm and a positive block size");
    }
    environment::validate(algorithm);
    environment::validate(key);
}

bool capiocl::engine::CryptoConfig::isEnabled() const { return !algorithm.empty(); }

std::string capiocl::engine::CryptoConfig::getAlgorithm() const {
    return environment::resolve(algorithm);
}

long capiocl::engine::CryptoConfig::getBlockSize() const { return block_size; }

std::string capiocl::engine::CryptoConfig::getKey() const { return environment::resolve(key); }

const std::string &capiocl::engine::CryptoConfig::getRawAlgorithm() const { return algorithm; }

const std::string &capiocl::engine::CryptoConfig::getRawKey() const { return key; }

bool capiocl::engine::CryptoConfig::hasLiteralKey() const {
    return environment::hasLiteralText(key);
}

bool capiocl::engine::CryptoConfig::operator==(const CryptoConfig &other) const {
    return algorithm == other.algorithm && block_size == other.block_size && key == other.key;
}

bool capiocl::engine::CryptoConfig::operator!=(const CryptoConfig &other) const {
    return !(*this == other);
}
