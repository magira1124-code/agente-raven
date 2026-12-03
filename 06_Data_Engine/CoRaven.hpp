#pragma once
#include <iostream>
#include <vector>
#include <string>
#include <cstdint>

namespace NirvenLabs {

class CoRaven {
public:
    static constexpr uint64_t BASE_MOD = 3000ULL;
    static constexpr uint64_t PAD_TOKEN = 2999ULL;

    // Comprime texto en una secuencia de macro-tokens uint64_t (3000^3)
    static std::vector<uint64_t> compress(const std::string& text) {
        std::vector<uint64_t> tokens;
        size_t len = text.length();

        for (size_t i = 0; i < len; i += 3) {
            uint64_t s1 = static_cast<uint8_t>(text[i]);
            uint64_t s2 = (i + 1 < len) ? static_cast<uint8_t>(text[i + 1]) : PAD_TOKEN;
            uint64_t s3 = (i + 2 < len) ? static_cast<uint8_t>(text[i + 2]) : PAD_TOKEN;

            uint64_t macroToken = (s1 * BASE_MOD * BASE_MOD) + (s2 * BASE_MOD) + s3;
            tokens.push_back(macroToken);
        }

        return tokens;
    }

    // Descomprime macro-tokens uint64_t de vuelta al texto original sin pérdida
    static std::string decompress(const std::vector<uint64_t>& tokens) {
        std::string result = "";

        for (uint64_t t : tokens) {
            uint64_t s3 = t % BASE_MOD;
            t /= BASE_MOD;
            uint64_t s2 = t % BASE_MOD;
            uint64_t s1 = t / BASE_MOD;

            result += static_cast<char>(s1);
            if (s2 != PAD_TOKEN) result += static_cast<char>(s2);
            if (s3 != PAD_TOKEN) result += static_cast<char>(s3);
        }

        return result;
    }
};

} // namespace NirvenLabs
