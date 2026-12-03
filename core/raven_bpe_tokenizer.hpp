// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN INTELLIGENCE CORE
// Module: raven_bpe_tokenizer.hpp
// Specification: Tokenizador Soberano C++17 BPE 65,536 Tokens (2^16 uint16_t)
// Architecture: ISO C++17 | Cero Dependencias | uint16_t Tokens
// Author: Raven Titan Engine / NirvenLabs
// ============================================================================

#ifndef RAVEN_BPE_TOKENIZER_HPP
#define RAVEN_BPE_TOKENIZER_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <fstream>
#include <iostream>
#include <cstring>

namespace Raven::Tokenizer {

    constexpr size_t VOCAB_CAPACITY = 65536; // 2^16
    constexpr uint32_t RVOC_MAGIC = 0x434F5652; // 'RVOC' en Little-Endian

    // Rango de Tokens Especiales Canónicos Reservados (65,500 a 65,535)
    constexpr uint16_t TOK_ENDOFTEXT = 65535;
    constexpr uint16_t TOK_IM_START  = 65534;
    constexpr uint16_t TOK_IM_END    = 65533;
    constexpr uint16_t TOK_THOUGHT   = 65532;
    constexpr uint16_t TOK_SOLIDITY  = 65531;
    constexpr uint16_t TOK_RUST      = 65530;
    constexpr uint16_t TOK_MOVE      = 65529;
    constexpr uint16_t TOK_CPP       = 65528;
    constexpr uint16_t TOK_PYTHON    = 65527;
    constexpr uint16_t TOK_AUDIT     = 65526;
    constexpr uint16_t TOK_CHESS     = 65525;
    constexpr uint16_t TOK_PAD       = 65524;

    struct TransparentStringHash {
        using is_transparent = void;
        size_t operator()(std::string_view sv) const noexcept {
            uint64_t hash = 14695981039346656037ULL;
            for (char c : sv) {
                hash ^= static_cast<uint8_t>(c);
                hash *= 1099511628211ULL;
            }
            return static_cast<size_t>(hash);
        }
    };

    class RavenBpeTokenizer {
    private:
        std::unordered_map<std::string, uint16_t, TransparentStringHash, std::equal_to<>> vocab_;
        std::unordered_map<uint16_t, std::string> inverse_vocab_;
        size_t max_token_len_ = 1;
        bool is_loaded_ = false;

    public:
        RavenBpeTokenizer() = default;

        bool load_binary(const std::string& bin_path) {
            std::ifstream file(bin_path, std::ios::binary | std::ios::ate);
            if (!file.is_open()) return false;

            size_t size = static_cast<size_t>(file.tellg());
            file.seekg(0, std::ios::beg);

            std::vector<uint8_t> buffer(size);
            if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) return false;

            if (size < 8 || std::memcmp(buffer.data(), "RVOC", 4) != 0) {
                std::cerr << "[!] Error: Formato de vocabulario binario invalido (Magic != RVOC)\n";
                return false;
            }

            uint32_t count = 0;
            std::memcpy(&count, buffer.data() + 4, 4);

            vocab_.clear();
            inverse_vocab_.clear();
            vocab_.reserve(count);
            inverse_vocab_.reserve(count);

            size_t offset = 8;
            for (uint32_t i = 0; i < count; ++i) {
                if (offset + 4 > size) break;
                uint16_t id = 0;
                uint16_t len = 0;
                std::memcpy(&id, buffer.data() + offset, 2);
                std::memcpy(&len, buffer.data() + offset + 2, 2);

                if (offset + 4 + len > size) break;
                std::string tok(reinterpret_cast<const char*>(buffer.data() + offset + 4), len);

                vocab_[tok] = id;
                inverse_vocab_[id] = tok;
                if (tok.length() > max_token_len_) max_token_len_ = tok.length();

                offset += 4 + len;
            }

            is_loaded_ = true;
            return true;
        }

        // Tokenización Greedy Maximal Munch retornando uint16_t (2 bytes por token)
        std::vector<uint16_t> encode(std::string_view text, bool allow_special = false) const {
            std::vector<uint16_t> token_ids;
            if (!is_loaded_ || text.empty()) return token_ids;

            token_ids.reserve(text.length() / 2);
            size_t i = 0;
            const size_t n = text.length();

            while (i < n) {
                bool matched = false;
                size_t max_lookahead = std::min(max_token_len_, n - i);

                for (size_t len = max_lookahead; len > 1; --len) {
                    std::string_view sub(text.data() + i, len);
                    auto it = vocab_.find(sub);
                    if (it != vocab_.end()) {
                        if (!allow_special && it->second >= 65500) {
                            continue;
                        }
                        token_ids.push_back(it->second);
                        i += len;
                        matched = true;
                        break;
                    }
                }

                if (!matched) {
                    // Fallback Byte-Level seguro (0 a 255)
                    uint8_t byte_val = static_cast<uint8_t>(text[i]);
                    token_ids.push_back(byte_val);
                    i++;
                }
            }

            return token_ids;
        }

        // Detokenización exacta sin pérdidas
        std::string decode(const std::vector<uint16_t>& token_ids) const {
            if (!is_loaded_) return "";
            std::string result;

            for (uint16_t id : token_ids) {
                auto it = inverse_vocab_.find(id);
                if (it != inverse_vocab_.end()) {
                    result += it->second;
                } else if (id < 256) {
                    result.push_back(static_cast<char>(static_cast<uint8_t>(id)));
                }
            }

            return result;
        }

        size_t vocab_size() const { return vocab_.size(); }
        bool is_loaded() const { return is_loaded_; }
    };

} // namespace Raven::Tokenizer

#endif // RAVEN_BPE_TOKENIZER_HPP
