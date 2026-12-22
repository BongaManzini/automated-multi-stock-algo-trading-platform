#pragma once

#include <string>

namespace algo {

class LocalVault {
public:
    static std::string encrypt(const std::string& plaintext, const std::string& passphrase);
    static bool decrypt(const std::string& hex_blob, const std::string& passphrase, std::string& plaintext_out);
};

} // namespace algo
