#include "vault.hpp"

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <iomanip>
#include <sstream>
#include <vector>

namespace algo {

namespace {

std::string to_hex(const std::vector<unsigned char>& data) {
    std::ostringstream oss;
    for (unsigned char b : data) {
        oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(b);
    }
    return oss.str();
}

bool from_hex(const std::string& hex, std::vector<unsigned char>& out) {
    if (hex.size() % 2 != 0) return false;
    out.resize(hex.size() / 2);
    for (size_t i = 0; i < out.size(); ++i) {
        try {
            out[i] = static_cast<unsigned char>(std::stoul(hex.substr(i * 2, 2), nullptr, 16));
        } catch (...) {
            return false;
        }
    }
    return true;
}

bool derive_key_iv(const std::string& passphrase, const unsigned char* salt, unsigned char* key, unsigned char* iv) {
    unsigned char key_iv[48]; // 32 bytes key + 16 bytes IV
    if (PKCS5_PBKDF2_HMAC(
            passphrase.data(), static_cast<int>(passphrase.size()),
            salt, 16, 10000, EVP_sha256(), sizeof(key_iv), key_iv) != 1) {
        return false;
    }
    std::copy(key_iv, key_iv + 32, key);
    std::copy(key_iv + 32, key_iv + 48, iv);
    return true;
}

} // namespace

std::string LocalVault::encrypt(const std::string& plaintext, const std::string& passphrase) {
    unsigned char salt[16];
    if (RAND_bytes(salt, sizeof(salt)) != 1) return "";

    unsigned char key[32], iv[16];
    if (!derive_key_iv(passphrase, salt, key, iv)) return "";

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return "";

    std::vector<unsigned char> cipher(plaintext.size() + 32);
    int len = 0, total_len = 0;

    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr, key, iv) != 1 ||
        EVP_EncryptUpdate(ctx, cipher.data(), &len,
                          reinterpret_cast<const unsigned char*>(plaintext.data()),
                          static_cast<int>(plaintext.size())) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return "";
    }
    total_len = len;
    if (EVP_EncryptFinal_ex(ctx, cipher.data() + len, &len) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return "";
    }
    total_len += len;
    EVP_CIPHER_CTX_free(ctx);

    std::vector<unsigned char> blob;
    blob.insert(blob.end(), salt, salt + 16);
    blob.insert(blob.end(), cipher.begin(), cipher.begin() + total_len);
    return "VAULT1:" + to_hex(blob);
}

bool LocalVault::decrypt(const std::string& blob_str, const std::string& passphrase, std::string& plaintext_out) {
    if (blob_str.rfind("VAULT1:", 0) != 0) return false;
    std::vector<unsigned char> blob;
    if (!from_hex(blob_str.substr(7), blob) || blob.size() < 17) return false;

    const unsigned char* salt = blob.data();
    const unsigned char* cipher = blob.data() + 16;
    int cipher_len = static_cast<int>(blob.size() - 16);

    unsigned char key[32], iv[16];
    if (!derive_key_iv(passphrase, salt, key, iv)) return false;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;

    std::vector<unsigned char> plain(static_cast<size_t>(cipher_len) + 32);
    int len = 0, total_len = 0;

    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr, key, iv) != 1 ||
        EVP_DecryptUpdate(ctx, plain.data(), &len, cipher, cipher_len) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return false;
    }
    total_len = len;
    if (EVP_DecryptFinal_ex(ctx, plain.data() + len, &len) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return false;
    }
    total_len += len;
    EVP_CIPHER_CTX_free(ctx);

    plaintext_out.assign(reinterpret_cast<const char*>(plain.data()), static_cast<size_t>(total_len));
    return true;
}

} // namespace algo
