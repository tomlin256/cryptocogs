// =============================================================================
// cryptocogs — A type-safe C++ library for the Kraken and Binance Spot REST and WebSocket APIs
//
// Copyright (c) 2026 Rob Tomlin
//
// Licensed under the MIT License. See LICENSE file in the project root for
// full license information.
// =============================================================================

#include "exchange/revolutx/auth.hpp"

#include "exchange/common/credentials_file.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>    // std::getenv
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>

namespace exchange::revolutx::rest {

namespace {

constexpr std::size_t ED25519_SIGNATURE_BYTES = 64;

struct BioDeleter    { void operator()(BIO* p) const { BIO_free(p); } };
struct PkeyDeleter   { void operator()(EVP_PKEY* p) const { EVP_PKEY_free(p); } };
struct MdCtxDeleter  { void operator()(EVP_MD_CTX* p) const { EVP_MD_CTX_free(p); } };

using BioPtr   = std::unique_ptr<BIO, BioDeleter>;
using PkeyPtr  = std::unique_ptr<EVP_PKEY, PkeyDeleter>;
using MdCtxPtr = std::unique_ptr<EVP_MD_CTX, MdCtxDeleter>;

// The Ed25519 private key in `pem`, or an exception that says what is there instead.
PkeyPtr load_ed25519_key(const std::string_view pem) {
    const BioPtr bio(BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size())));
    if (!bio)
        throw std::runtime_error("Revolut X: OpenSSL could not allocate a buffer for the private key");

    PkeyPtr key(PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr));
    if (!key) {
        // The failed parse leaves its reasons on this thread's error queue, where a
        // later OpenSSL call of the caller's would find them.
        ERR_clear_error();
        throw std::runtime_error(
            "Revolut X: the private key is not a PEM private key "
            "(expected the PKCS#8 text that `openssl genpkey -algorithm ed25519` writes)");
    }
    if (EVP_PKEY_is_a(key.get(), "ED25519") != 1) {
        const auto* found = EVP_PKEY_get0_type_name(key.get());  // a C string of OpenSSL's, or null
        std::string msg = "Revolut X: the private key is of type ";
        msg.append(found != nullptr ? std::string_view(found) : std::string_view("unknown"));
        msg.append(", and the venue takes Ed25519 only");
        throw std::runtime_error(msg);
    }
    return key;
}

std::string_view method_str(const exchange::rest::HttpRequest::Method m) {
    using M = exchange::rest::HttpRequest::Method;
    switch (m) {
        case M::GET:    return "GET";
        case M::POST:   return "POST";
        case M::DELETE: return "DELETE";
    }
    throw std::logic_error("Revolut X: HttpRequest::Method has a value with no name");
}

} // namespace

// ── Crypto utilities ─────────────────────────────────────────────────────────

namespace detail {

std::string base64_encode(const std::string_view bytes) {
    constexpr std::string_view chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const std::size_t len = bytes.size();
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    // Each byte goes through unsigned char to unsigned int before it is shifted: a
    // plain char may be negative, and a shift of a signed value is what
    // bugprone-signed-bitwise objects to.
    const auto at = [bytes](const std::size_t i) {
        return static_cast<unsigned int>(static_cast<unsigned char>(bytes[i]));
    };
    for (std::size_t i = 0; i < len; i += 3) {
        unsigned int val = at(i) << 16;
        if (i + 1 < len) val |= at(i + 1) << 8;
        if (i + 2 < len) val |= at(i + 2);
        out.push_back(chars[(val >> 18) & 63U]);
        out.push_back(chars[(val >> 12) & 63U]);
        out.push_back(i + 1 < len ? chars[(val >> 6) & 63U] : '=');
        out.push_back(i + 2 < len ? chars[val & 63U] : '=');
    }
    return out;
}

std::string revolutx_prehash(const std::string_view timestamp,
                             const std::string_view method,
                             const std::string_view path,
                             const std::string_view query,
                             const std::string_view body) {
    std::string out;
    out.reserve(timestamp.size() + method.size() + path.size() + query.size() + body.size());
    out.append(timestamp).append(method).append(path).append(query).append(body);
    return out;
}

std::string ed25519_sign(const std::string_view private_key_pem, const std::string_view message) {
    const PkeyPtr key = load_ed25519_key(private_key_pem);

    const MdCtxPtr ctx(EVP_MD_CTX_new());
    if (!ctx)
        throw std::runtime_error("Revolut X: OpenSSL could not allocate a signing context");

    // No digest: Ed25519 signs the message itself (RFC 8032, "pure" Ed25519).
    if (EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, key.get()) != 1) {
        ERR_clear_error();
        throw std::runtime_error("Revolut X: OpenSSL refused to start an Ed25519 signature");
    }

    std::array<unsigned char, ED25519_SIGNATURE_BYTES> sig{};
    std::size_t sig_len = sig.size();
    if (EVP_DigestSign(ctx.get(), sig.data(), &sig_len,
                       reinterpret_cast<const unsigned char*>(message.data()), message.size()) != 1
        || sig_len != sig.size()) {
        ERR_clear_error();
        throw std::runtime_error("Revolut X: the Ed25519 signature failed");
    }
    return std::string(sig.begin(), sig.end());
}

std::string ed25519_sign_base64(const std::string_view private_key_pem, const std::string_view message) {
    return base64_encode(ed25519_sign(private_key_pem, message));
}

} // namespace detail

// ── RevolutXCredentials ──────────────────────────────────────────────────────

RevolutXCredentials RevolutXCredentials::from_file(const std::string& name,
                                                   const std::string& location) {
    namespace fs = std::filesystem;
    constexpr std::string_view default_dir = ".revolutx";

    const auto v = exchange::rest::read_toml_credentials(
        name, std::string(default_dir), location, {"api_key", "private_key_file"});

    fs::path pem_path(v[1]);
    if (pem_path.is_relative()) {
        // The directory read_toml_credentials read from; it has already refused an unset HOME.
        fs::path dir;
        if (location.empty()) {
            const char* home = std::getenv("HOME");
            if (home == nullptr) throw std::runtime_error("HOME environment variable not set");
            dir = fs::path(home) / default_dir;
        } else {
            dir = location;
        }
        pem_path = dir / pem_path;
    }

    std::ifstream in(pem_path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Revolut X: cannot open the private key file " + pem_path.string() +
                                 " (private_key_file of the credentials file '" + name + "')");
    std::string pem{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    try {
        std::ignore = load_ed25519_key(pem);
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(std::string(e.what()) + ": " + pem_path.string());
    }
    return RevolutXCredentials{v[0], std::move(pem)};
}

// ── RevolutXAuth ──────────────────────────────────────────────────────────────

RevolutXAuth::RevolutXAuth(RevolutXCredentials creds, ClockFn clock)
    : creds_(std::move(creds))
    , clock_(clock ? std::move(clock) : []() -> std::int64_t {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
      })
{
    if (creds_.api_key.empty())
        throw std::invalid_argument("Revolut X: the API key is empty (set RevolutXCredentials::api_key)");
    std::ignore = load_ed25519_key(creds_.private_key_pem);
}

void RevolutXAuth::sign(exchange::rest::HttpRequest& req) const {
    using M = exchange::rest::HttpRequest::Method;

    const std::string timestamp = std::to_string(clock_());
    const std::string prehash   = detail::revolutx_prehash(
        timestamp, method_str(req.method), req.path, req.query, req.body);

    req.headers["X-Revx-API-Key"]   = creds_.api_key;
    req.headers["X-Revx-Timestamp"] = timestamp;
    req.headers["X-Revx-Signature"] = detail::ed25519_sign_base64(creds_.private_key_pem, prehash);

    if (req.method == M::POST && !req.body.empty() && !req.headers.contains("Content-Type"))
        req.headers["Content-Type"] = "application/json";
}

} // namespace exchange::revolutx::rest
