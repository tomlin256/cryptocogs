// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#pragma once

// revolutx_test_keys.hpp — private keys for the Revolut X tests, made with OpenSSL when a test asks, so that no key text is
// kept in the repository, and the check of a signature against a key's public half.
//
//   ed25519_pem_from_seed(hex)  the PKCS#8 PEM of the Ed25519 key whose 32-byte seed is `hex` (RFC 8032 calls the seed the
//                               secret key), which is the text `openssl genpkey -algorithm ed25519` writes for that key.
//   rsa_pem()                   the PEM of a fresh RSA key: a key the adapter must refuse.
//   ed25519_verifies(pem, message, signature)
//                               whether the 64 raw bytes `signature` are the Ed25519 signature of `message` under the public
//                               half of the key in `pem`. This is OpenSSL's verification, not the adapter's code.
//
// Each throws std::runtime_error when OpenSSL fails, so a broken helper fails the test that uses it.

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

namespace revolutx_test {

struct PkeyDeleter  { void operator()(EVP_PKEY* p) const { EVP_PKEY_free(p); } };
struct BioDeleter   { void operator()(BIO* p) const { BIO_free(p); } };
struct MdCtxDeleter { void operator()(EVP_MD_CTX* p) const { EVP_MD_CTX_free(p); } };

using PkeyPtr  = std::unique_ptr<EVP_PKEY, PkeyDeleter>;
using BioPtr   = std::unique_ptr<BIO, BioDeleter>;
using MdCtxPtr = std::unique_ptr<EVP_MD_CTX, MdCtxDeleter>;

inline std::vector<unsigned char> bytes_from_hex(const std::string_view hex) {
    const auto nibble = [](const char c) -> unsigned int {
        if (c >= '0' && c <= '9') return static_cast<unsigned int>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<unsigned int>(c - 'a') + 10U;
        throw std::runtime_error("bytes_from_hex: not a lower-case hex digit");
    };
    if (hex.size() % 2 != 0) throw std::runtime_error("bytes_from_hex: an odd number of digits");
    std::vector<unsigned char> out;
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2)
        out.push_back(static_cast<unsigned char>((nibble(hex[i]) << 4U) | nibble(hex[i + 1])));
    return out;
}

inline std::string string_from_hex(const std::string_view hex) {
    const auto bytes = bytes_from_hex(hex);
    return std::string(bytes.begin(), bytes.end());
}

inline std::string pem_of(EVP_PKEY* key) {
    const BioPtr bio(BIO_new(BIO_s_mem()));
    if (!bio || PEM_write_bio_PrivateKey(bio.get(), key, nullptr, nullptr, 0, nullptr, nullptr) != 1)
        throw std::runtime_error("pem_of: OpenSSL could not write the key");
    char* text = nullptr;
    const long len = BIO_get_mem_data(bio.get(), &text);
    if (len <= 0 || text == nullptr) throw std::runtime_error("pem_of: OpenSSL wrote no text");
    return std::string(text, static_cast<std::size_t>(len));
}

inline std::string ed25519_pem_from_seed(const std::string_view seed_hex) {
    const auto seed = bytes_from_hex(seed_hex);
    const PkeyPtr key(EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr, seed.data(), seed.size()));
    if (!key) throw std::runtime_error("ed25519_pem_from_seed: OpenSSL refused the seed");
    return pem_of(key.get());
}

inline std::string rsa_pem() {
    const PkeyPtr key(EVP_RSA_gen(2048));
    if (!key) throw std::runtime_error("rsa_pem: OpenSSL made no RSA key");
    return pem_of(key.get());
}

inline bool ed25519_verifies(const std::string_view pem, const std::string_view message, const std::string_view signature) {
    const BioPtr bio(BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size())));
    if (!bio) throw std::runtime_error("ed25519_verifies: no buffer");
    const PkeyPtr key(PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr));
    if (!key) throw std::runtime_error("ed25519_verifies: the PEM holds no private key");
    const MdCtxPtr ctx(EVP_MD_CTX_new());
    if (!ctx || EVP_DigestVerifyInit(ctx.get(), nullptr, nullptr, nullptr, key.get()) != 1)
        throw std::runtime_error("ed25519_verifies: OpenSSL refused to start a verification");
    return EVP_DigestVerify(ctx.get(),
                            reinterpret_cast<const unsigned char*>(signature.data()), signature.size(),
                            reinterpret_cast<const unsigned char*>(message.data()), message.size()) == 1;
}

// RFC 8032 section 7.1, TEST 1 and TEST 2: the secret key (seed) of each.
constexpr std::string_view RFC8032_TEST1_SEED = "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60";
constexpr std::string_view RFC8032_TEST2_SEED = "4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb";

} // namespace revolutx_test
