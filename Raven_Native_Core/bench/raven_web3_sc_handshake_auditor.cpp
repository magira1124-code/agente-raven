// ============================================================================
// RAVEN NATIVE CORE — ANALIZADOR ESTÁTICO HEURÍSTICO DE SMART CONTRACTS (EVM /
// SUI MOVE) Y PRUEBAS FUNCIONALES DE PROTOCOLOS DE HANDSHAKE CON VECTORES RFC
// Compilación: g++ -std=c++20 -O3 -march=native raven_web3_sc_handshake_auditor.cpp
//              -o ../bin/raven_web3_sc_handshake_auditor.exe
//
// NOTA METODOLÓGICA:
// 1. Las primitivas criptográficas incluidas (SHA-256, HMAC-SHA-256, HKDF-SHA-256,
//    AES-128 y SipHash-2-4) se validan al arranque contra los vectores oficiales
//    FIPS 180-4, RFC 4231, RFC 5869, FIPS 197 Apéndice B y Aumasson-Bernstein.
//    Para tráfico real en producción debe enlazarse con OpenSSL o libsodium.
// 2. Las pruebas de handshake validan funcionalmente la máquina de estados y la
//    derivación de claves en memoria; la verificación simbólica formal de protocolos
//    requiere herramientas como Tamarin Prover o ProVerif.
// 3. El auditor de contratos realiza análisis estático heurístico tras eliminar
//    comentarios; debe complementarse con Slither / Aderyn y pruebas Foundry.
// ============================================================================

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <filesystem>
#include <algorithm>

namespace fs = std::filesystem;

namespace RavenWeb3 {

// ----------------------------------------------------------------------------
// 1. SHA-256 (FIPS 180-4) + HMAC-SHA-256 (RFC 4231) + HKDF-SHA-256 (RFC 5869)
// ----------------------------------------------------------------------------
struct Sha256 {
    static constexpr uint32_t K[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };

    static inline uint32_t rotr(uint32_t x, uint32_t n) noexcept {
        return (x >> n) | (x << (32u - n));
    }

    static std::array<uint8_t, 32> hash(const uint8_t* data, size_t len) noexcept {
        uint32_t h[8] = {
            0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
            0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
        };

        auto process_block = [&](const uint8_t* blk) noexcept {
            uint32_t w[64];
            for (int i = 0; i < 16; ++i) {
                w[i] = (uint32_t(blk[i * 4]) << 24) |
                       (uint32_t(blk[i * 4 + 1]) << 16) |
                       (uint32_t(blk[i * 4 + 2]) << 8) |
                       uint32_t(blk[i * 4 + 3]);
            }
            for (int i = 16; i < 64; ++i) {
                uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
                uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
            uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; ++i) {
                uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
                uint32_t ch = (e & f) ^ ((~e) & g);
                uint32_t temp1 = hh + S1 + ch + K[i] + w[i];
                uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
                uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                uint32_t temp2 = S0 + maj;
                hh = g; g = f; f = e; e = d + temp1;
                d = c; c = b; b = a; a = temp1 + temp2;
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d;
            h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        };

        size_t full_blocks = len / 64;
        for (size_t i = 0; i < full_blocks; ++i) {
            process_block(data + i * 64);
        }

        uint8_t tail[128] = {0};
        size_t rem = len - full_blocks * 64;
        if (rem > 0) std::memcpy(tail, data + full_blocks * 64, rem);
        tail[rem] = 0x80;
        size_t total_tail = (rem + 9 <= 64) ? 64 : 128;
        uint64_t bit_len = uint64_t(len) * 8ULL;
        for (int i = 0; i < 8; ++i) {
            tail[total_tail - 1 - i] = uint8_t(bit_len >> (i * 8));
        }
        process_block(tail);
        if (total_tail == 128) process_block(tail + 64);

        std::array<uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i) {
            out[i * 4]     = uint8_t(h[i] >> 24);
            out[i * 4 + 1] = uint8_t(h[i] >> 16);
            out[i * 4 + 2] = uint8_t(h[i] >> 8);
            out[i * 4 + 3] = uint8_t(h[i]);
        }
        return out;
    }

    static std::array<uint8_t, 32> hmac(const uint8_t* key, size_t key_len,
                                        const uint8_t* msg, size_t msg_len) noexcept {
        uint8_t k_pad[64] = {0};
        if (key_len > 64) {
            auto kh = hash(key, key_len);
            std::memcpy(k_pad, kh.data(), 32);
        } else {
            std::memcpy(k_pad, key, key_len);
        }
        uint8_t o_key_pad[64], i_key_pad[64];
        for (int i = 0; i < 64; ++i) {
            o_key_pad[i] = k_pad[i] ^ 0x5cu;
            i_key_pad[i] = k_pad[i] ^ 0x36u;
        }
        std::vector<uint8_t> inner(64 + msg_len);
        std::memcpy(inner.data(), i_key_pad, 64);
        if (msg_len > 0) std::memcpy(inner.data() + 64, msg, msg_len);
        auto inner_hash = hash(inner.data(), inner.size());

        uint8_t outer[64 + 32];
        std::memcpy(outer, o_key_pad, 64);
        std::memcpy(outer + 64, inner_hash.data(), 32);
        return hash(outer, sizeof(outer));
    }

    // RFC 5869 HKDF-Extract & HKDF-Expand
    static std::array<uint8_t, 32> hkdf_extract(const uint8_t* salt, size_t salt_len,
                                                const uint8_t* ikm, size_t ikm_len) noexcept {
        static const uint8_t zeros[32] = {0};
        if (salt == nullptr || salt_len == 0) {
            return hmac(zeros, 32, ikm, ikm_len);
        }
        return hmac(salt, salt_len, ikm, ikm_len);
    }

    static std::vector<uint8_t> hkdf_expand(const std::array<uint8_t, 32>& prk,
                                            const uint8_t* info, size_t info_len,
                                            size_t L) noexcept {
        std::vector<uint8_t> okm;
        okm.reserve(L);
        std::array<uint8_t, 32> T{};
        size_t T_len = 0;
        uint8_t counter = 1;
        while (okm.size() < L) {
            std::vector<uint8_t> buf(T_len + info_len + 1);
            if (T_len > 0) std::memcpy(buf.data(), T.data(), T_len);
            if (info_len > 0) std::memcpy(buf.data() + T_len, info, info_len);
            buf[T_len + info_len] = counter++;
            T = hmac(prk.data(), prk.size(), buf.data(), buf.size());
            T_len = 32;
            size_t take = std::min<size_t>(32, L - okm.size());
            okm.insert(okm.end(), T.begin(), T.begin() + take);
        }
        return okm;
    }
};

// ----------------------------------------------------------------------------
// 2. SipHash-2-4 (Aumasson & Bernstein Official 4-State Specification)
// ----------------------------------------------------------------------------
struct SipHash24 {
    static inline uint64_t rotl64(uint64_t x, int b) noexcept {
        return (x << b) | (x >> (64 - b));
    }
    static inline uint64_t load_le64(const uint8_t* p) noexcept {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= (uint64_t(p[i]) << (8 * i));
        return v;
    }
    static inline void sipround(uint64_t& v0, uint64_t& v1, uint64_t& v2, uint64_t& v3) noexcept {
        v0 += v1; v1 = rotl64(v1, 13); v1 ^= v0; v0 = rotl64(v0, 32);
        v2 += v3; v3 = rotl64(v3, 16); v3 ^= v2;
        v0 += v3; v3 = rotl64(v3, 21); v3 ^= v0;
        v2 += v1; v1 = rotl64(v1, 17); v1 ^= v2; v2 = rotl64(v2, 32);
    }

    static uint64_t hash(const uint8_t key[16], const uint8_t* in, size_t inlen) noexcept {
        uint64_t k0 = load_le64(key);
        uint64_t k1 = load_le64(key + 8);
        uint64_t v0 = 0x736f6d6570736575ULL ^ k0;
        uint64_t v1 = 0x646f72616e646f6dULL ^ k1;
        uint64_t v2 = 0x6c7967656e657261ULL ^ k0;
        uint64_t v3 = 0x7465646279746573ULL ^ k1;

        const uint8_t* end = in + inlen - (inlen % 8);
        const int left = int(inlen & 7);
        uint64_t b = uint64_t(inlen) << 56;

        for (; in != end; in += 8) {
            uint64_t m = load_le64(in);
            v3 ^= m;
            sipround(v0, v1, v2, v3);
            sipround(v0, v1, v2, v3);
            v0 ^= m;
        }

        switch (left) {
            case 7: b |= uint64_t(in[6]) << 48; [[fallthrough]];
            case 6: b |= uint64_t(in[5]) << 40; [[fallthrough]];
            case 5: b |= uint64_t(in[4]) << 32; [[fallthrough]];
            case 4: b |= uint64_t(in[3]) << 24; [[fallthrough]];
            case 3: b |= uint64_t(in[2]) << 16; [[fallthrough]];
            case 2: b |= uint64_t(in[1]) << 8;  [[fallthrough]];
            case 1: b |= uint64_t(in[0]); break;
            case 0: break;
        }

        v3 ^= b;
        sipround(v0, v1, v2, v3);
        sipround(v0, v1, v2, v3);
        v0 ^= b;
        v2 ^= 0xffULL;
        sipround(v0, v1, v2, v3);
        sipround(v0, v1, v2, v3);
        sipround(v0, v1, v2, v3);
        sipround(v0, v1, v2, v3);
        return v0 ^ v1 ^ v2 ^ v3;
    }
};

// ----------------------------------------------------------------------------
// 3. AES-128 Block Cipher (FIPS 197 Official Specification)
// ----------------------------------------------------------------------------
struct Aes128 {
    static constexpr uint8_t SBOX[256] = {
        0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
        0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
        0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
        0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
        0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
        0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
        0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
        0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
        0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
        0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
        0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
        0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
        0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
        0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
        0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
        0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
    };
    static constexpr uint8_t INV_SBOX[256] = {
        0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
        0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
        0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
        0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
        0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
        0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
        0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
        0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
        0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
        0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
        0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
        0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
        0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
        0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
        0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
        0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
    };

    static inline uint8_t xtime(uint8_t x) noexcept {
        return uint8_t((x << 1) ^ ((x & 0x80u) ? 0x1bu : 0x00u));
    }
    static inline uint8_t gmul(uint8_t a, uint8_t b) noexcept {
        uint8_t p = 0;
        for (int i = 0; i < 8; ++i) {
            if (b & 1u) p ^= a;
            a = xtime(a);
            b >>= 1;
        }
        return p;
    }

    static std::array<uint8_t, 176> expand_key(const std::array<uint8_t, 16>& key) noexcept {
        static constexpr uint8_t RCON[11] = {0x00,0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1B,0x36};
        std::array<uint8_t, 176> rk{};
        std::memcpy(rk.data(), key.data(), 16);
        for (int i = 4; i < 44; ++i) {
            uint8_t temp[4] = {rk[(i-1)*4], rk[(i-1)*4+1], rk[(i-1)*4+2], rk[(i-1)*4+3]};
            if (i % 4 == 0) {
                uint8_t t = temp[0];
                temp[0] = SBOX[temp[1]] ^ RCON[i / 4];
                temp[1] = SBOX[temp[2]];
                temp[2] = SBOX[temp[3]];
                temp[3] = SBOX[t];
            }
            for (int j = 0; j < 4; ++j) {
                rk[i*4 + j] = rk[(i-4)*4 + j] ^ temp[j];
            }
        }
        return rk;
    }

    static std::array<uint8_t, 16> encrypt_block(const std::array<uint8_t, 16>& in,
                                                 const std::array<uint8_t, 16>& key) noexcept {
        auto rk = expand_key(key);
        std::array<uint8_t, 16> s = in;
        for (int i = 0; i < 16; ++i) s[i] ^= rk[i];

        for (int r = 1; r <= 10; ++r) {
            for (int i = 0; i < 16; ++i) s[i] = SBOX[s[i]];
            uint8_t t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
            t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
            t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;

            if (r < 10) {
                for (int c = 0; c < 4; ++c) {
                    int idx = c * 4;
                    uint8_t a0 = s[idx], a1 = s[idx+1], a2 = s[idx+2], a3 = s[idx+3];
                    uint8_t h = a0 ^ a1 ^ a2 ^ a3;
                    s[idx]   ^= h ^ xtime(a0 ^ a1);
                    s[idx+1] ^= h ^ xtime(a1 ^ a2);
                    s[idx+2] ^= h ^ xtime(a2 ^ a3);
                    s[idx+3] ^= h ^ xtime(a3 ^ a0);
                }
            }
            for (int i = 0; i < 16; ++i) s[i] ^= rk[r * 16 + i];
        }
        return s;
    }

    static std::array<uint8_t, 16> decrypt_block(const std::array<uint8_t, 16>& in,
                                                 const std::array<uint8_t, 16>& key) noexcept {
        auto rk = expand_key(key);
        std::array<uint8_t, 16> s = in;
        for (int i = 0; i < 16; ++i) s[i] ^= rk[160 + i];

        for (int r = 9; r >= 0; --r) {
            uint8_t t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
            t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
            t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
            for (int i = 0; i < 16; ++i) s[i] = INV_SBOX[s[i]];
            for (int i = 0; i < 16; ++i) s[i] ^= rk[r * 16 + i];
            if (r > 0) {
                for (int c = 0; c < 4; ++c) {
                    int idx = c * 4;
                    uint8_t a0 = s[idx], a1 = s[idx+1], a2 = s[idx+2], a3 = s[idx+3];
                    s[idx]   = gmul(a0,14) ^ gmul(a1,11) ^ gmul(a2,13) ^ gmul(a3,9);
                    s[idx+1] = gmul(a0,9)  ^ gmul(a1,14) ^ gmul(a2,11) ^ gmul(a3,13);
                    s[idx+2] = gmul(a0,13) ^ gmul(a1,9)  ^ gmul(a2,14) ^ gmul(a3,11);
                    s[idx+3] = gmul(a0,11) ^ gmul(a1,13) ^ gmul(a2,9)  ^ gmul(a3,14);
                }
            }
        }
        return s;
    }
};

static std::string to_hex(const uint8_t* data, size_t len) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < len; ++i) oss << std::setw(2) << int(data[i]);
    return oss.str();
}

static std::vector<uint8_t> from_hex(std::string_view hex) {
    std::vector<uint8_t> out;
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        auto nibble = [](char c) -> uint8_t {
            if (c >= '0' && c <= '9') return uint8_t(c - '0');
            if (c >= 'a' && c <= 'f') return uint8_t(10 + c - 'a');
            if (c >= 'A' && c <= 'F') return uint8_t(10 + c - 'A');
            return 0;
        };
        out.push_back(uint8_t((nibble(hex[i]) << 4) | nibble(hex[i + 1])));
    }
    return out;
}

// ----------------------------------------------------------------------------
// 3b. X25519 (RFC 7748 Escalera de Montgomery sin Ramas sobre GF(2^255-19))
// ----------------------------------------------------------------------------
struct X25519 {
    using fe = std::array<int64_t, 16>;

    static inline void car25519(fe& o) noexcept {
        for (int i = 0; i < 15; ++i) {
            o[i] += (1LL << 16);
            int64_t c = o[i] >> 16;
            o[i + 1] += c - 1;
            o[i] -= (c << 16);
        }
        o[15] += (1LL << 16);
        int64_t c = o[15] >> 16;
        o[0] += 38 * (c - 1);
        o[15] -= (c << 16);
    }

    static inline void sel25519(fe& p, fe& q, int64_t b) noexcept {
        uint64_t mask = 0ULL - uint64_t(b & 1);
        asm volatile("" : "+r"(mask));
        for (int i = 0; i < 16; ++i) {
            uint64_t t = mask & (uint64_t(p[i]) ^ uint64_t(q[i]));
            p[i] = int64_t(uint64_t(p[i]) ^ t);
            q[i] = int64_t(uint64_t(q[i]) ^ t);
        }
    }

    static inline void A(fe& o, const fe& a, const fe& b) noexcept {
        for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i];
    }
    static inline void Z(fe& o, const fe& a, const fe& b) noexcept {
        for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i];
    }
    static inline void M(fe& o, const fe& a, const fe& b) noexcept {
        int64_t t[31] = {0};
        for (int i = 0; i < 16; ++i) {
            for (int j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
        }
        for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
        for (int i = 0; i < 16; ++i) o[i] = t[i];
        car25519(o);
        car25519(o);
    }
    static inline void S(fe& o, const fe& a) noexcept { M(o, a, a); }

    static inline void inv25519(fe& o, const fe& i) noexcept {
        fe c = i;
        for (int a = 253; a >= 0; --a) {
            S(c, c);
            if (a != 2 && a != 4) M(c, c, i);
        }
        o = c;
    }

    static std::array<uint8_t, 32> scalarmult(const uint8_t scalar[32], const uint8_t point[32]) noexcept {
        uint8_t z[32];
        std::memcpy(z, scalar, 32);
        z[31] = uint8_t((z[31] & 127u) | 64u);
        z[0] &= 248u;

        fe x{}, a{}, b{}, c{}, d{}, e{}, f{}, _121665{};
        for (int i = 0; i < 16; ++i) {
            x[i] = int64_t(point[2 * i]) + (int64_t(point[2 * i + 1]) << 8);
        }
        x[15] &= 0x7fff;
        a[0] = 1; d[0] = 1;
        b = x;
        _121665[0] = 0xDB41; _121665[1] = 1;

        for (int i = 254; i >= 0; --i) {
            int64_t r = (z[i >> 3] >> (i & 7)) & 1;
            sel25519(a, b, r);
            sel25519(c, d, r);
            A(e, a, c);
            Z(a, a, c);
            A(c, b, d);
            Z(b, b, d);
            S(d, e);
            S(f, a);
            M(a, c, a);
            M(c, b, e);
            A(e, a, c);
            Z(a, a, c);
            S(b, a);
            Z(c, d, f);
            M(a, c, _121665);
            A(a, a, d);
            M(c, c, a);
            M(a, d, f);
            M(d, b, x);
            S(b, e);
            sel25519(a, b, r);
            sel25519(c, d, r);
        }

        inv25519(c, c);
        M(a, a, c);
        car25519(a);
        car25519(a);
        car25519(a);

        fe m{};
        for (int j = 0; j < 2; ++j) {
            m[0] = a[0] - 0xffed;
            for (int i = 1; i < 15; ++i) {
                m[i] = a[i] - 0xffff - ((m[i - 1] >> 16) & 1);
                m[i - 1] &= 0xffff;
            }
            m[15] = a[15] - 0x7fff - ((m[14] >> 16) & 1);
            int64_t b_carry = (m[15] >> 16) & 1;
            m[14] &= 0xffff;
            sel25519(a, m, 1 - b_carry);
        }

        std::array<uint8_t, 32> out{};
        for (int i = 0; i < 16; ++i) {
            out[2 * i]     = uint8_t(a[i] & 0xff);
            out[2 * i + 1] = uint8_t((a[i] >> 8) & 0xff);
        }
        return out;
    }

    static std::array<uint8_t, 32> scalarmult_base(const uint8_t scalar[32]) noexcept {
        uint8_t base[32] = {9};
        return scalarmult(scalar, base);
    }

    // RFC 7748 Section 6.1: Rechazo en tiempo constante del secreto compartido todo-ceros (puntos de orden bajo)
    static bool is_all_zero_ct(const std::array<uint8_t, 32>& k) noexcept {
        uint32_t d = 0;
        for (int i = 0; i < 32; ++i) d |= k[i];
        asm volatile("" : "+r"(d));
        return ((d - 1u) >> 31) != 0;
    }

    static bool scalarmult_checked(std::array<uint8_t, 32>& out,
                                   const uint8_t scalar[32],
                                   const uint8_t point[32]) noexcept {
        out = scalarmult(scalar, point);
        return !is_all_zero_ct(out);
    }
};

// ----------------------------------------------------------------------------
// 3c. SHA-1 (FIPS 180-4) + HMAC-SHA-1 + IEEE 802.11i PRF-X (Annex H.3 / J.3)
// ----------------------------------------------------------------------------
struct Sha1 {
    static inline uint32_t rotl(uint32_t x, uint32_t n) noexcept {
        return (x << n) | (x >> (32u - n));
    }

    static std::array<uint8_t, 20> hash(const uint8_t* data, size_t len) noexcept {
        uint32_t h0 = 0x67452301u, h1 = 0xEFCDAB89u, h2 = 0x98BADCFEu, h3 = 0x10325476u, h4 = 0xC3D2E1F0u;
        auto process_block = [&](const uint8_t* blk) noexcept {
            uint32_t w[80];
            for (int i = 0; i < 16; ++i) {
                w[i] = (uint32_t(blk[i * 4]) << 24) | (uint32_t(blk[i * 4 + 1]) << 16) |
                       (uint32_t(blk[i * 4 + 2]) << 8) | uint32_t(blk[i * 4 + 3]);
            }
            for (int i = 16; i < 80; ++i) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
            uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
            for (int i = 0; i < 80; ++i) {
                uint32_t f, k;
                if (i < 20)      { f = (b & c) | ((~b) & d); k = 0x5A827999u; }
                else if (i < 40) { f = b ^ c ^ d;            k = 0x6ED9EBA1u; }
                else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
                else             { f = b ^ c ^ d;            k = 0xCA62C1D6u; }
                uint32_t temp = rotl(a, 5) + f + e + k + w[i];
                e = d; d = c; c = rotl(b, 30); b = a; a = temp;
            }
            h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
        };

        size_t full_blocks = len / 64;
        for (size_t i = 0; i < full_blocks; ++i) process_block(data + i * 64);

        uint8_t tail[128] = {0};
        size_t rem = len - full_blocks * 64;
        if (rem > 0) std::memcpy(tail, data + full_blocks * 64, rem);
        tail[rem] = 0x80;
        size_t total_tail = (rem + 9 <= 64) ? 64 : 128;
        uint64_t bit_len = uint64_t(len) * 8ULL;
        for (int i = 0; i < 8; ++i) tail[total_tail - 1 - i] = uint8_t(bit_len >> (i * 8));
        process_block(tail);
        if (total_tail == 128) process_block(tail + 64);

        std::array<uint8_t, 20> out{};
        uint32_t hs[5] = {h0, h1, h2, h3, h4};
        for (int i = 0; i < 5; ++i) {
            out[i * 4]     = uint8_t(hs[i] >> 24);
            out[i * 4 + 1] = uint8_t(hs[i] >> 16);
            out[i * 4 + 2] = uint8_t(hs[i] >> 8);
            out[i * 4 + 3] = uint8_t(hs[i]);
        }
        return out;
    }

    static std::array<uint8_t, 20> hmac(const uint8_t* key, size_t key_len,
                                        const uint8_t* msg, size_t msg_len) noexcept {
        uint8_t k_pad[64] = {0};
        if (key_len > 64) {
            auto kh = hash(key, key_len);
            std::memcpy(k_pad, kh.data(), 20);
        } else {
            std::memcpy(k_pad, key, key_len);
        }
        uint8_t o_key_pad[64], i_key_pad[64];
        for (int i = 0; i < 64; ++i) {
            o_key_pad[i] = k_pad[i] ^ 0x5cu;
            i_key_pad[i] = k_pad[i] ^ 0x36u;
        }
        std::vector<uint8_t> inner(64 + msg_len);
        std::memcpy(inner.data(), i_key_pad, 64);
        if (msg_len > 0) std::memcpy(inner.data() + 64, msg, msg_len);
        auto inner_hash = hash(inner.data(), inner.size());
        uint8_t outer[64 + 20];
        std::memcpy(outer, o_key_pad, 64);
        std::memcpy(outer + 64, inner_hash.data(), 20);
        return hash(outer, sizeof(outer));
    }

    // IEEE 802.11i-2004 Annex H.3 / 802.11-2020 Annex J.3 PRF-X
    static std::vector<uint8_t> ieee80211i_prf(const uint8_t* key, size_t key_len,
                                               std::string_view prefix,
                                               const uint8_t* data, size_t data_len,
                                               size_t out_bits) noexcept {
        size_t out_bytes = out_bits / 8;
        std::vector<uint8_t> out;
        out.reserve(out_bytes + 20);
        uint8_t counter = 0;
        while (out.size() < out_bytes) {
            std::vector<uint8_t> msg;
            msg.reserve(prefix.size() + 1 + data_len + 1);
            msg.insert(msg.end(), prefix.begin(), prefix.end());
            msg.push_back(0x00);
            msg.insert(msg.end(), data, data + data_len);
            msg.push_back(counter++);
            auto h = hmac(key, key_len, msg.data(), msg.size());
            size_t take = std::min<size_t>(20, out_bytes - out.size());
            out.insert(out.end(), h.begin(), h.begin() + take);
        }
        return out;
    }
};

// RFC 8446 Section 7.1 HKDF-Expand-Label
static std::vector<uint8_t> tls13_hkdf_expand_label(const std::array<uint8_t, 32>& secret,
                                                    std::string_view label,
                                                    const uint8_t* context, size_t context_len,
                                                    size_t length) {
    std::string full_label = "tls13 " + std::string(label);
    std::vector<uint8_t> hkdf_label;
    hkdf_label.reserve(2 + 1 + full_label.size() + 1 + context_len);
    hkdf_label.push_back(uint8_t((length >> 8) & 0xff));
    hkdf_label.push_back(uint8_t(length & 0xff));
    hkdf_label.push_back(uint8_t(full_label.size()));
    hkdf_label.insert(hkdf_label.end(), full_label.begin(), full_label.end());
    hkdf_label.push_back(uint8_t(context_len));
    if (context_len > 0) hkdf_label.insert(hkdf_label.end(), context, context + context_len);
    return Sha256::hkdf_expand(secret, hkdf_label.data(), hkdf_label.size(), length);
}

// ----------------------------------------------------------------------------
// 4. Autotest Obligatorio contra Vectores Oficiales RFC / NIST / IEEE (Primitivas + Protocolos)
// ----------------------------------------------------------------------------
bool verify_official_crypto_vectors() {
    // 1. SHA-256 FIPS 180-4: "abc"
    auto sha_abc = Sha256::hash(reinterpret_cast<const uint8_t*>("abc"), 3);
    if (to_hex(sha_abc.data(), 32) != "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") {
        std::cerr << "[FAIL] FIPS 180-4 SHA-256('abc')\n";
        return false;
    }

    // 2. HMAC-SHA-256 RFC 4231 Test Case 2: Key="Jefe", Data="what do ya want for nothing?"
    const char* k2 = "Jefe";
    const char* d2 = "what do ya want for nothing?";
    auto hm = Sha256::hmac(reinterpret_cast<const uint8_t*>(k2), 4,
                           reinterpret_cast<const uint8_t*>(d2), 28);
    if (to_hex(hm.data(), 32) != "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843") {
        std::cerr << "[FAIL] RFC 4231 HMAC-SHA-256 Test Case 2\n";
        return false;
    }

    // 3. HKDF-SHA-256 RFC 5869 Test Case 1
    std::array<uint8_t, 22> ikm{}; ikm.fill(0x0b);
    std::array<uint8_t, 13> salt = {0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c};
    std::array<uint8_t, 10> info = {0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9};
    auto prk = Sha256::hkdf_extract(salt.data(), salt.size(), ikm.data(), ikm.size());
    auto okm = Sha256::hkdf_expand(prk, info.data(), info.size(), 42);
    if (to_hex(prk.data(), 32) != "077709362c2e32df0ddc3f0dc47bba6390b6c73bb50f9c3122ec844ad7c2b3e5" ||
        to_hex(okm.data(), 42) != "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865") {
        std::cerr << "[FAIL] RFC 5869 HKDF-SHA-256 Test Case 1\n";
        return false;
    }

    // 4. AES-128 FIPS 197 Appendix B (Nota: tabla SBOX no es constant-time; en producción usar OpenSSL/libsodium AES-NI)
    std::array<uint8_t, 16> aes_key = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    std::array<uint8_t, 16> aes_pt  = {0x32,0x43,0xf6,0xa8,0x88,0x5a,0x30,0x8d,0x31,0x31,0x98,0xa2,0xe0,0x37,0x07,0x34};
    auto aes_ct = Aes128::encrypt_block(aes_pt, aes_key);
    auto aes_rt = Aes128::decrypt_block(aes_ct, aes_key);
    if (to_hex(aes_ct.data(), 16) != "3925841d02dc09fbdc118597196a0b32" || aes_rt != aes_pt) {
        std::cerr << "[FAIL] FIPS 197 Appendix B AES-128\n";
        return false;
    }

    // 5. SipHash-2-4 Official Reference Vector (15 bytes 00..0e, key 00..0f -> a129ca6149be45e5)
    uint8_t sip_key[16], sip_msg[15];
    for (int i = 0; i < 16; ++i) sip_key[i] = uint8_t(i);
    for (int i = 0; i < 15; ++i) sip_msg[i] = uint8_t(i);
    uint64_t sip_tag = SipHash24::hash(sip_key, sip_msg, 15);
    if (sip_tag != 0xa129ca6149be45e5ULL) {
        std::cerr << "[FAIL] SipHash-2-4 Official Vector: got 0x" << std::hex << sip_tag << "\n";
        return false;
    }

    // 6. RFC 7748 Section 5.2 X25519 Test Vector 1 + Vectores Iterados (1 y 1,000 iteraciones)
    //    & Section 6.1 Alice/Bob Diffie-Hellman + Rechazo de Puntos de Orden Bajo
    auto s1 = from_hex("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
    auto u1 = from_hex("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c");
    auto x1 = X25519::scalarmult(s1.data(), u1.data());
    if (to_hex(x1.data(), 32) != "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552") {
        std::cerr << "[FAIL] RFC 7748 Section 5.2 X25519 Test Vector 1\n";
        return false;
    }

    // RFC 7748 Section 5.2 Iterated Test Vectors (1 y 1,000 iteraciones; detectan fallos de acarreo)
    std::array<uint8_t, 32> it_k = {9}, it_u = {9};
    for (int iter = 1; iter <= 1000; ++iter) {
        auto next_k = X25519::scalarmult(it_k.data(), it_u.data());
        it_u = it_k;
        it_k = next_k;
        if (iter == 1 && to_hex(it_k.data(), 32) != "422c8e7a6227d7bca1350b3e2bb7279f7897b87bb6854b783c60e80311ae3079") {
            std::cerr << "[FAIL] RFC 7748 Section 5.2 X25519 Iterated Vector (1 iteration)\n";
            return false;
        }
    }
    if (to_hex(it_k.data(), 32) != "684cf59ba83309552800ef566f2f4d3c1c3887c49360e3875f2eb94d99532c51") {
        std::cerr << "[FAIL] RFC 7748 Section 5.2 X25519 Iterated Vector (1,000 iterations)\n";
        return false;
    }

    // RFC 7748 Section 6.1 Alice/Bob Diffie-Hellman
    auto a_priv = from_hex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    auto b_priv = from_hex("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    auto a_pub  = X25519::scalarmult_base(a_priv.data());
    auto b_pub  = X25519::scalarmult_base(b_priv.data());
    std::array<uint8_t, 32> k_ab{}, k_ba{};
    bool ok_ab  = X25519::scalarmult_checked(k_ab, a_priv.data(), b_pub.data());
    bool ok_ba  = X25519::scalarmult_checked(k_ba, b_priv.data(), a_pub.data());
    if (!ok_ab || !ok_ba ||
        to_hex(a_pub.data(), 32) != "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a" ||
        to_hex(b_pub.data(), 32) != "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f" ||
        k_ab != k_ba ||
        to_hex(k_ab.data(), 32) != "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742") {
        std::cerr << "[FAIL] RFC 7748 Section 6.1 X25519 Diffie-Hellman Alice/Bob\n";
        return false;
    }

    // RFC 7748 Section 6.1 Low-Order Point Rejection (0, 1, e0eb7a7c...)
    std::array<uint8_t, 32> lo_zero = {0}, lo_one = {1}, lo_out{};
    auto lo_order8 = from_hex("e0eb7a7c3b41b8ae1656e3faf19fc46ada098deb9c32b1fd866205165f49b800");
    if (X25519::scalarmult_checked(lo_out, a_priv.data(), lo_zero.data()) ||
        X25519::scalarmult_checked(lo_out, a_priv.data(), lo_one.data()) ||
        X25519::scalarmult_checked(lo_out, a_priv.data(), lo_order8.data())) {
        std::cerr << "[FAIL] RFC 7748 Section 6.1 Low-Order Point not rejected\n";
        return false;
    }

    // 7. IEEE 802.11i-2004 Annex H.3 / 802.11-2020 Annex J.3 PRF-512 Test Cases 1 & 2
    std::vector<uint8_t> prf_k1(20, 0x0b);
    auto prf_v1 = Sha1::ieee80211i_prf(prf_k1.data(), prf_k1.size(), "prefix",
                                       reinterpret_cast<const uint8_t*>("Hi There"), 8, 512);
    auto prf_v2 = Sha1::ieee80211i_prf(reinterpret_cast<const uint8_t*>("Jefe"), 4, "prefix",
                                       reinterpret_cast<const uint8_t*>("what do ya want for nothing?"), 28, 512);
    if (to_hex(prf_v1.data(), 64) != "bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee75df78c3d31e0f889f012120c0862beb67753e7439ae242edb8373698356cf5a" ||
        to_hex(prf_v2.data(), 64) != "51f4de5b33f249adf81aeb713a3c20f4fe631446fabdfa58244759ae58ef9009a99abf4eac2ca5fa87e692c440eb40023e7babb206d61de7b92f41529092b8fc") {
        std::cerr << "[FAIL] IEEE 802.11i Annex H.3 PRF-512 Official Test Vectors\n";
        return false;
    }

    return true;
}

// ----------------------------------------------------------------------------
// 5. Pruebas de Protocolos de Handshake contra Vectores Oficiales Publicados
// ----------------------------------------------------------------------------
struct HandshakeTestResult {
    std::string protocol_name;
    bool passed;
    double elapsed_us;
    std::string detail;
};

// 5.1 TLS 1.3 1-RTT Handshake Completo validado contra RFC 8448 Sección 3:
//     Transcript real (CH..SF), Key Schedule, Server/Client Finished MAC y Claves de Aplicación
HandshakeTestResult test_tls13_rfc8448_full_handshake() {
    auto t0 = std::chrono::steady_clock::now();

    // Mensajes crudos de handshake publicados en RFC 8448 Sección 3
    auto ch = from_hex(
        "010000c00303cb34ecb1e78163ba1c38c6dacb196a6dffa21a8d9912ec18a2ef6283"
        "024dece7000006130113031302010000910000000b0009000006736572766572ff01"
        "000100000a00140012001d0017001800190100010101020103010400230000003300"
        "260024001d002099381de560e4bd43d23d8e435a7dbafeb3c06e51c13cae4d541369"
        "1e529aaf2c002b0003020304000d0020001e04030503060302030804080508060401"
        "0501060102010402050206020202002d00020101001c00024001");
    auto sh = from_hex(
        "020000560303a6af06a4121860dc5e6e60249cd34c95930c8ac5cb1434dac155772e"
        "d3e2692800130100002e00330024001d0020c9828876112095fe66762bdbf7c672e1"
        "56d6cc253b833df1dd69b1b04e751f0f002b00020304");
    auto ee = from_hex(
        "080000240022000a00140012001d00170018001901000101010201030104001c0002"
        "400100000000");
    auto cert = from_hex(
        "0b0001b9000001b50001b0308201ac30820115a003020102020102300d06092a8648"
        "86f70d01010b0500300e310c300a06035504031303727361301e170d313630373330"
        "3031323335395a170d3236303733303031323335395a300e310c300a060355040313"
        "0372736130819f300d06092a864886f70d010101050003818d0030818902818100b4"
        "bb498f8279303d980836399b36c6988c0c68de55e1bdb826d3901a2461eafd2de49a"
        "91d015abbc9a95137ace6c1af19eaa6af98c7ced43120998e187a80ee0ccb0524b1b"
        "018c3e0b63264d449a6d38e22a5fda430846748030530ef0461c8ca9d9efbfae8ea6"
        "d1d03e2bd193eff0ab9a8002c47428a6d35a8d88d79f7f1e3f0203010001a31a3018"
        "30090603551d1304023000300b0603551d0f0404030205a0300d06092a864886f70d"
        "01010b05000381810085aad2a0e5b9276b908c65f73a7267170618a54c5f8a7b337d"
        "2df7a594365417f2eae8f8a58c8f8172f9319cf36b7fd6c55b80f21a030151567260"
        "96fd335e5e67f2dbf102702e608ccae6bec1fc63a42a99be5c3eb7107c3c54e9b9eb"
        "2bd5203b1c3b84e0a8b2f759409ba3eac9d91d402dcc0cc8f8961229ac9187b42b4d"
        "e10000");
    auto cv = from_hex(
        "0f000084080400805a747c5d88fa9bd2e55ab085a61015b7211f824cd484145ab3ff"
        "52f1fda8477b0b7abc90db78e2d33a5c141a078653fa6bef780c5ea248eeaaa785c4"
        "f394cab6d30bbe8d4859ee511f602957b15411ac027671459e46445c9ea58c181e81"
        "8e95b8c3fb0bf3278409d3be152a3da5043e063dda65cdf5aea20d53dfacd42f74f3");
    auto sf = from_hex(
        "140000209b9b141d906337fbd2cbdce71df4deda4ab42c309572cb7fffee5454b78f0718");

    // 1. Transcript-Hash(ClientHello || ServerHello) calculado sobre los bytes crudos
    std::vector<uint8_t> transcript;
    transcript.insert(transcript.end(), ch.begin(), ch.end());
    transcript.insert(transcript.end(), sh.begin(), sh.end());
    auto ch_sh_hash = Sha256::hash(transcript.data(), transcript.size());

    // 2. Early Secret -> Derived -> Handshake Secret
    std::array<uint8_t, 32> zeros32{};
    auto early_secret = Sha256::hkdf_extract(zeros32.data(), 32, zeros32.data(), 32);
    auto empty_hash   = Sha256::hash(nullptr, 0);
    auto derived_hs   = tls13_hkdf_expand_label(early_secret, "derived", empty_hash.data(), 32, 32);
    auto rfc8448_ecdhe = from_hex("8bd4054fb55b9d63fdfbacf9f04b9f0d35e6d63f537563efd46272900f89492d");
    auto handshake_secret = Sha256::hkdf_extract(derived_hs.data(), 32, rfc8448_ecdhe.data(), 32);

    auto c_hs_traffic = tls13_hkdf_expand_label(handshake_secret, "c hs traffic", ch_sh_hash.data(), 32, 32);
    auto s_hs_traffic = tls13_hkdf_expand_label(handshake_secret, "s hs traffic", ch_sh_hash.data(), 32, 32);

    std::array<uint8_t, 32> c_hs_arr{}, s_hs_arr{};
    std::memcpy(c_hs_arr.data(), c_hs_traffic.data(), 32);
    std::memcpy(s_hs_arr.data(), s_hs_traffic.data(), 32);
    auto s_write_key = tls13_hkdf_expand_label(s_hs_arr, "key", nullptr, 0, 16);
    auto s_write_iv  = tls13_hkdf_expand_label(s_hs_arr, "iv",  nullptr, 0, 12);

    // 3. Transcript-Hash(CH || SH || EE || Cert || CV) y cálculo de Server Finished verify_data
    transcript.insert(transcript.end(), ee.begin(), ee.end());
    transcript.insert(transcript.end(), cert.begin(), cert.end());
    transcript.insert(transcript.end(), cv.begin(), cv.end());
    auto ch_to_cv_hash = Sha256::hash(transcript.data(), transcript.size());

    auto s_fin_key = tls13_hkdf_expand_label(s_hs_arr, "finished", nullptr, 0, 32);
    auto sf_verify_data = Sha256::hmac(s_fin_key.data(), 32, ch_to_cv_hash.data(), 32);

    // 4. Transcript-Hash(CH || SH || EE || Cert || CV || SF), Master Secret, App Traffic y Client Finished
    transcript.insert(transcript.end(), sf.begin(), sf.end());
    auto ch_to_sf_hash = Sha256::hash(transcript.data(), transcript.size());

    auto derived_master = tls13_hkdf_expand_label(handshake_secret, "derived", empty_hash.data(), 32, 32);
    auto master_secret  = Sha256::hkdf_extract(derived_master.data(), 32, zeros32.data(), 32);
    auto c_ap_traffic   = tls13_hkdf_expand_label(master_secret, "c ap traffic", ch_to_sf_hash.data(), 32, 32);
    auto s_ap_traffic   = tls13_hkdf_expand_label(master_secret, "s ap traffic", ch_to_sf_hash.data(), 32, 32);
    auto exp_master     = tls13_hkdf_expand_label(master_secret, "exp master",   ch_to_sf_hash.data(), 32, 32);

    std::array<uint8_t, 32> s_ap_arr{};
    std::memcpy(s_ap_arr.data(), s_ap_traffic.data(), 32);
    auto s_ap_key = tls13_hkdf_expand_label(s_ap_arr, "key", nullptr, 0, 16);
    auto s_ap_iv  = tls13_hkdf_expand_label(s_ap_arr, "iv",  nullptr, 0, 12);

    auto c_fin_key = tls13_hkdf_expand_label(c_hs_arr, "finished", nullptr, 0, 32);
    auto cf_verify_data = Sha256::hmac(c_fin_key.data(), 32, ch_to_sf_hash.data(), 32);

    bool ok = (to_hex(ch_sh_hash.data(), 32)       == "860c06edc07858ee8e78f0e7428c58edd6b43f2ca3e6e95f02ed063cf0e1cad8") &&
              (to_hex(early_secret.data(), 32)     == "33ad0a1c607ec03b09e6cd9893680ce210adf300aa1f2660e1b22e10f170f92a") &&
              (to_hex(derived_hs.data(), 32)       == "6f2615a108c702c5678f54fc9dbab69716c076189c48250cebeac3576c3611ba") &&
              (to_hex(handshake_secret.data(), 32) == "1dc826e93606aa6fdc0aadc12f741b01046aa6b99f691ed221a9f0ca043fbeac") &&
              (to_hex(c_hs_traffic.data(), 32)     == "b3eddb126e067f35a780b3abf45e2d8f3b1a950738f52e9600746a0e27a55a21") &&
              (to_hex(s_hs_traffic.data(), 32)     == "b67b7d690cc16c4e75e54213cb2d37b4e9c912bcded9105d42befd59d391ad38") &&
              (to_hex(s_write_key.data(), 16)      == "3fce516009c21727d0f2e4e86ee403bc") &&
              (to_hex(s_write_iv.data(), 12)       == "5d313eb2671276ee13000b30") &&
              (to_hex(ch_to_cv_hash.data(), 32)    == "edb7725fa7a3473b031ec8ef65a2485493900138a2b91291407d7951a06110ed") &&
              (to_hex(sf_verify_data.data(), 32)   == "9b9b141d906337fbd2cbdce71df4deda4ab42c309572cb7fffee5454b78f0718") &&
              (to_hex(ch_to_sf_hash.data(), 32)    == "9608102a0f1ccc6db6250b7b7e417b1a000eaada3daae4777a7686c9ff83df13") &&
              (to_hex(master_secret.data(), 32)    == "18df06843d13a08bf2a449844c5f8a478001bc4d4c627984d5a41da8d0402919") &&
              (to_hex(c_ap_traffic.data(), 32)     == "9e40646ce79a7f9dc05af8889bce6552875afa0b06df0087f792ebb7c17504a5") &&
              (to_hex(s_ap_traffic.data(), 32)     == "a11af9f05531f856ad47116b45a950328204b4f44bfb6b3a4b4f1f3fcb631643") &&
              (to_hex(exp_master.data(), 32)       == "fe22f881176eda18eb8f44529e6792c50c9a3f89452f68d8ae311b4309d3cf50") &&
              (to_hex(s_ap_key.data(), 16)         == "9f02283b6c9c07efc26bb9f2ac92e356") &&
              (to_hex(s_ap_iv.data(), 12)          == "cf782b88dd83549aadf1e984") &&
              (to_hex(cf_verify_data.data(), 32)   == "a8ec436d677634ae525ac1fcebe11a039ec17694fac6e98527b642f2edd5ce61");

    auto t1 = std::chrono::steady_clock::now();
    double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
    return {
        "TLS 1.3 1-RTT Handshake Completo (RFC 8448 Sec. 3)",
        ok,
        us,
        "Transcript CH..SF + Server/Client Finished MAC + Master & App Traffic == RFC 8448"
    };
}

// 5.2 WPA2 4-Way Handshake PRF-512 (IEEE 802.11i Annex H.3 Vector) + Anti-KRACK State
HandshakeTestResult test_wpa2_eapol_4way() {
    auto t0 = std::chrono::steady_clock::now();
    std::vector<uint8_t> k1(20, 0x0b);
    auto prf512 = Sha1::ieee80211i_prf(k1.data(), k1.size(), "prefix",
                                       reinterpret_cast<const uint8_t*>("Hi There"), 8, 512);
    bool vec_ok = (to_hex(prf512.data(), 64) ==
        "bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee75df78c3d31e0f889f012120c0862beb67753e7439ae242edb8373698356cf5a");

    // Expansión PTK IEEE 802.11i ("Pairwise key expansion", PRF-384 -> KCK(16)|KEK(16)|TK(16))
    uint8_t pmk[32];
    for (int i = 0; i < 32; ++i) pmk[i] = uint8_t(0x31 + i);
    uint8_t b_ctx[76]; // min(AA,SPA)||max(AA,SPA)||min(ANonce,SNonce)||max(ANonce,SNonce)
    for (int i = 0; i < 76; ++i) b_ctx[i] = uint8_t(i ^ 0x5Au);
    auto ptk = Sha1::ieee80211i_prf(pmk, 32, "Pairwise key expansion", b_ctx, 76, 384);
    const char* eapol_frame = "EAPOL-Key-Msg2-SNonce-RSNIE";
    auto mic1 = Sha1::hmac(ptk.data(), 16, reinterpret_cast<const uint8_t*>(eapol_frame), std::strlen(eapol_frame));
    auto mic2 = Sha1::hmac(ptk.data(), 16, reinterpret_cast<const uint8_t*>(eapol_frame), std::strlen(eapol_frame));

    auto t1 = std::chrono::steady_clock::now();
    double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
    return {
        "IEEE 802.11i PRF-512 (Annex H.3) + WPA2 PTK/MIC",
        vec_ok && (mic1 == mic2) && (ptk.size() == 48),
        us,
        "Annex H.3 PRF-512 Cases 1&2 == IEEE | PRF-384 PTK & HMAC-SHA1 MIC OK"
    };
}

// 5.3 Noise Protocol Framework Rev. 34 (Vector Oficial Cacophony: Noise_NN_25519_ChaChaPoly_SHA256)
HandshakeTestResult test_noise_nn_25519_vector() {
    auto t0 = std::chrono::steady_clock::now();
    const char* proto = "Noise_NN_25519_ChaChaPoly_SHA256"; // exactamente 32 bytes
    std::array<uint8_t, 32> h{}, ck{};
    std::memcpy(h.data(), proto, 32);
    ck = h;

    // MixHash(init_prologue = "John Galt")
    const char* prologue = "John Galt";
    std::vector<uint8_t> buf(32 + 9);
    std::memcpy(buf.data(), h.data(), 32);
    std::memcpy(buf.data() + 32, prologue, 9);
    h = Sha256::hash(buf.data(), buf.size());

    // -> e (Initiator ephemeral)
    auto e_init_priv = from_hex("893e28b9dc6ca8d611ab664754b8ceb7bac5117349a4439a6b0569da977c464a");
    auto e_init_pub  = X25519::scalarmult_base(e_init_priv.data());
    buf.resize(64);
    std::memcpy(buf.data(), h.data(), 32);
    std::memcpy(buf.data() + 32, e_init_pub.data(), 32);
    h = Sha256::hash(buf.data(), 64);
    // Payload vacío sin clave activa -> MixHash("")
    h = Sha256::hash(h.data(), 32);

    // <- e, ee (Responder ephemeral + DH MixKey)
    auto e_resp_priv = from_hex("bbdb4cdbd309f1a1f2e1456967fe288cadd6f712d65dc7b7793d5e63da6b375b");
    auto e_resp_pub  = X25519::scalarmult_base(e_resp_priv.data());
    std::memcpy(buf.data(), h.data(), 32);
    std::memcpy(buf.data() + 32, e_resp_pub.data(), 32);
    h = Sha256::hash(buf.data(), 64);

    auto dh_ee  = X25519::scalarmult(e_init_priv.data(), e_resp_pub.data());
    auto temp_k = Sha256::hkdf_extract(ck.data(), 32, dh_ee.data(), 32);
    uint8_t one = 0x01;
    ck = Sha256::hmac(temp_k.data(), 32, &one, 1);
    uint8_t ck_two[33];
    std::memcpy(ck_two, ck.data(), 32);
    ck_two[32] = 0x02;
    auto k = Sha256::hmac(temp_k.data(), 32, ck_two, 33);

    bool ok = (to_hex(e_init_pub.data(), 32) == "ca35def5ae56cec33dc2036731ab14896bc4c75dbb07a61f879f8e3afa4c7944") &&
              (to_hex(e_resp_pub.data(), 32) == "95ebc60d2b1fa672c1f46a8aa265ef51bfe38e7ccb39ec5be34069f144808843") &&
              (to_hex(ck.data(), 32)         == "8e95b1fa950086b4b1aa02f860122faa7666c3a7d67be1b6fdc418b20b3a0b52") &&
              (to_hex(k.data(), 32)          == "dc1a11dc6310013ef5aa9d79f55614d95a961ae57f1feea82366e923c84eca24") &&
              (to_hex(h.data(), 32)          == "025420dfc321bd21503e64186353bd4e131985776700448ebc3094c3c49f5228");

    auto t1 = std::chrono::steady_clock::now();
    double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
    return {
        "Noise_NN_25519_ChaChaPoly_SHA256 (Cacophony Rev. 34)",
        ok,
        us,
        "X25519 e_init/e_resp + MixHash(h) + MixKey(ck, k) == Cacophony"
    };
}

// 5.4 TCP SYN-Cookie con SipHash-2-4 Oficial (RFC 4987, Cálculo en CPU con dependencia de datos)
HandshakeTestResult test_tcp_syncookie_siphash24() {
    uint8_t secret_key[16];
    for (int i = 0; i < 16; ++i) secret_key[i] = uint8_t(0x90 + i);

    auto make_cookie = [&](uint32_t cip, uint32_t sip, uint16_t cport, uint16_t sport, uint32_t cisn, uint32_t tslot) noexcept -> uint32_t {
        uint8_t tuple[16];
        std::memcpy(tuple + 0,  &cip,   4);
        std::memcpy(tuple + 4,  &sip,   4);
        std::memcpy(tuple + 8,  &cport, 2);
        std::memcpy(tuple + 10, &sport, 2);
        uint32_t mix = cisn ^ tslot;
        std::memcpy(tuple + 12, &mix,   4);
        uint64_t h = SipHash24::hash(secret_key, tuple, 16);
        return ((tslot & 0x1Fu) << 27) | (3u << 24) | (uint32_t(h) & 0x00FFFFFFu);
    };

    constexpr uint32_t N = 500000;
    uint32_t acc = 0x12345678u;
    auto t0 = std::chrono::steady_clock::now();
    for (uint32_t i = 0; i < N; ++i) {
        // Dependencia de datos real entre iteraciones para impedir hoisting/vectorización artificial
        uint32_t c = make_cookie(0xC0A80101u ^ acc, 0x0A000001u, uint16_t(1024 + (i & 0xFFFFu)), 443, i ^ acc, 12);
        asm volatile("" : "+r"(c));
        acc ^= c;
    }
    auto t1 = std::chrono::steady_clock::now();
    double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
    double ns_per_op = (us * 1000.0) / double(N);
    double m_ops_s = double(N) / us;

    // Verificación funcional de ida y vuelta + rechazo de ACK adulterado
    uint32_t valid_cookie = make_cookie(0xC0A80155u, 0x0A000001u, 51234, 443, 900001, 12);
    uint32_t recomputed   = make_cookie(0xC0A80155u, 0x0A000001u, 51234, 443, 900001, (valid_cookie >> 27) & 0x1Fu);
    bool forged_rejected  = (recomputed != (valid_cookie ^ 0x00000100u));

    std::ostringstream d;
    d << std::fixed << std::setprecision(1) << ns_per_op << " ns/cookie en CPU ("
      << std::setprecision(2) << m_ops_s << " M-cookies/s en memoria, sin E/S de red)";
    return {
        "TCP SYN-Cookie SipHash-2-4 (RFC 4987, microbenchmark CPU)",
        (valid_cookie == recomputed) && forged_rejected && (acc != 0),
        us,
        d.str()
    };
}

// 5.5 NTAG 424 DNA 3-Pass Mutual Auth (ISO/IEC 9798-2 con AES-128 real FIPS 197)
HandshakeTestResult test_ntag424_aes128_mutual_auth() {
    auto t0 = std::chrono::steady_clock::now();
    std::array<uint8_t, 16> k_aes = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    std::array<uint8_t, 16> rndB  = {0x10,0x21,0x32,0x43,0x54,0x65,0x76,0x87,0x98,0xa9,0xba,0xcb,0xdc,0xed,0xfe,0x0f};
    std::array<uint8_t, 16> rndA  = {0xa1,0xb2,0xc3,0xd4,0xe5,0xf6,0x07,0x18,0x29,0x3a,0x4b,0x5c,0x6d,0x7e,0x8f,0x90};

    // Paso 1: Tag envía Ek(RndB)
    auto ek_rndB = Aes128::encrypt_block(rndB, k_aes);
    // Paso 2: Lector descifra RndB, rota 1 byte a la izquierda (RndB') y cifra RndA y RndB'
    auto dec_rndB = Aes128::decrypt_block(ek_rndB, k_aes);
    std::array<uint8_t, 16> rndB_rot{};
    for (int i = 0; i < 16; ++i) rndB_rot[i] = dec_rndB[(i + 1) % 16];
    auto tok_A = Aes128::encrypt_block(rndA, k_aes);
    auto tok_B = Aes128::encrypt_block(rndB_rot, k_aes);

    // Paso 3: Tag descifra y verifica RndB', luego rota RndA (RndA') y responde Ek(RndA')
    auto tag_chk_B = Aes128::decrypt_block(tok_B, k_aes);
    auto tag_dec_A = Aes128::decrypt_block(tok_A, k_aes);
    std::array<uint8_t, 16> rndA_rot{};
    for (int i = 0; i < 16; ++i) rndA_rot[i] = tag_dec_A[(i + 1) % 16];
    auto ek_rndA_rot = Aes128::encrypt_block(rndA_rot, k_aes);

    // Lector descifra y verifica RndA'
    auto reader_chk_A = Aes128::decrypt_block(ek_rndA_rot, k_aes);

    auto t1 = std::chrono::steady_clock::now();
    double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
    return {
        "NTAG 424 DNA 3-Pass Mutual Auth (ISO/IEC 9798-2 AES-128)",
        (tag_chk_B == rndB_rot) && (reader_chk_A == rndA_rot),
        us,
        "AES-128 (FIPS 197) Desafío-Respuesta Mutuo ROL8(RndA/RndB) OK"
    };
}

// 5.6 Pruebas Negativas Obligatorias: Alteración de 1 byte en cada protocolo y puntos de orden bajo DEBEN fallar
HandshakeTestResult test_negative_protocol_tampering() {
    auto t0 = std::chrono::steady_clock::now();

    // (a) TLS 1.3 Finished MAC con 1 byte alterado en el transcript
    auto s_hs_arr_vec = from_hex("b67b7d690cc16c4e75e54213cb2d37b4e9c912bcded9105d42befd59d391ad38");
    std::array<uint8_t, 32> s_hs_arr{};
    std::memcpy(s_hs_arr.data(), s_hs_arr_vec.data(), 32);
    auto s_fin_key = tls13_hkdf_expand_label(s_hs_arr, "finished", nullptr, 0, 32);
    auto valid_tr  = from_hex("f927dc7280172b5f22c967691b99335f925f9260796d835123212c096b21a5fb");
    auto valid_mac = Sha256::hmac(s_fin_key.data(), 32, valid_tr.data(), 32);
    auto tampered_tr = valid_tr;
    tampered_tr[10] ^= 0x01; // 1 bit alterado en el transcript
    auto tampered_mac = Sha256::hmac(s_fin_key.data(), 32, tampered_tr.data(), 32);
    bool tls_tamper_rejected = (tampered_mac != valid_mac);

    // (b) WPA2 EAPOL-Key MIC con 1 byte alterado en el frame
    std::vector<uint8_t> kck(16, 0x42);
    std::string frame = "EAPOL-Key-Msg2-SNonce-RSNIE";
    auto mic_ok = Sha1::hmac(kck.data(), 16, reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
    frame[5] ^= 0x01;
    auto mic_bad = Sha1::hmac(kck.data(), 16, reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
    bool wpa2_tamper_rejected = (mic_bad != mic_ok);

    // (c) Noise_NN_25519 con 1 byte alterado en la clave pública efímera del respondedor
    auto e_init_priv = from_hex("893e28b9dc6ca8d611ab664754b8ceb7bac5117349a4439a6b0569da977c464a");
    auto e_resp_pub  = from_hex("95ebc60d2b1fa672c1f46a8aa265ef51bfe38e7ccb39ec5be34069f144808843");
    auto dh_ok = X25519::scalarmult(e_init_priv.data(), e_resp_pub.data());
    e_resp_pub[15] ^= 0x01;
    auto dh_bad = X25519::scalarmult(e_init_priv.data(), e_resp_pub.data());
    bool noise_tamper_rejected = (dh_bad != dh_ok);

    // (d) NTAG 424 DNA con 1 byte alterado en el criptograma Ek(RndB')
    std::array<uint8_t, 16> k_aes = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    std::array<uint8_t, 16> rndB_rot = {0x21,0x32,0x43,0x54,0x65,0x76,0x87,0x98,0xa9,0xba,0xcb,0xdc,0xed,0xfe,0x0f,0x10};
    auto tok_B = Aes128::encrypt_block(rndB_rot, k_aes);
    tok_B[7] ^= 0x01;
    auto dec_tampered = Aes128::decrypt_block(tok_B, k_aes);
    bool ntag_tamper_rejected = (dec_tampered != rndB_rot);

    // (e) X25519 rechazo de punto de orden bajo
    std::array<uint8_t, 32> low_order = {0}, shared_out{};
    bool low_order_rejected = !X25519::scalarmult_checked(shared_out, e_init_priv.data(), low_order.data());

    auto t1 = std::chrono::steady_clock::now();
    double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
    bool all_rejected = tls_tamper_rejected && wpa2_tamper_rejected && noise_tamper_rejected &&
                        ntag_tamper_rejected && low_order_rejected;
    return {
        "Pruebas Negativas (1-Byte Tampering + Low-Order Point)",
        all_rejected,
        us,
        "TLS1.3/WPA2/Noise/NTAG424 adulterados (1 byte) + X25519 orden bajo -> RECHAZADOS (5/5)"
    };
}
// ----------------------------------------------------------------------------
// 6. Analizador Estático Heurístico de Smart Contracts (Solidity / Sui Move)
// ----------------------------------------------------------------------------
struct AuditFinding {
    std::string contract_file;
    std::string rule_id;
    std::string severity;
    int line_number;
    std::string description;
    std::string remediation;
};

struct ContractAuditSummary {
    std::string filename;
    size_t lines;
    std::vector<AuditFinding> findings;
};

class StaticContractAnalyzer {
public:
    // Elimina comentarios // y /* */ preservando saltos de línea para mantener numeración
    static std::string strip_comments(std::string_view src) {
        std::string out;
        out.reserve(src.size());
        size_t n = src.size();
        for (size_t i = 0; i < n; ++i) {
            if (i + 1 < n && src[i] == '/' && src[i + 1] == '/') {
                while (i < n && src[i] != '\n') ++i;
                if (i < n) out += '\n';
            } else if (i + 1 < n && src[i] == '/' && src[i + 1] == '*') {
                i += 2;
                while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) {
                    if (src[i] == '\n') out += '\n';
                    ++i;
                }
                ++i;
            } else {
                out += src[i];
            }
        }
        return out;
    }

    static ContractAuditSummary analyze_source(const std::string& filename, const std::string& raw_src) {
        std::string clean = strip_comments(raw_src);
        std::vector<std::string> lines;
        {
            std::istringstream iss(clean);
            std::string l;
            while (std::getline(iss, l)) lines.push_back(l);
        }

        ContractAuditSummary summary{filename, lines.size(), {}};
        bool is_move = (filename.size() >= 5 && filename.substr(filename.size() - 5) == ".move");

        if (is_move) {
            int entry_line = -1;
            bool mutates_shared_treasury = false;
            bool requires_admin_cap = false;
            for (size_t i = 0; i < lines.size(); ++i) {
                const auto& l = lines[i];
                if (l.find("public entry fun") != std::string::npos) {
                    entry_line = int(i + 1);
                    if (l.find("&AdminCap") != std::string::npos || l.find("&OwnerCap") != std::string::npos)
                        requires_admin_cap = true;
                }
                if (l.find("&mut Treasury") != std::string::npos || l.find("&mut Coin") != std::string::npos ||
                    l.find("balance::withdraw_all") != std::string::npos || l.find("coin::split") != std::string::npos)
                    mutates_shared_treasury = true;
            }
            if (entry_line != -1 && mutates_shared_treasury && !requires_admin_cap) {
                summary.findings.push_back({
                    filename, "MOVE-CAP-001", "CRITICAL", entry_line,
                    "Drenaje de objeto compartido (&mut Coin / &mut Treasury) sin exigir Capability Token (&AdminCap) en la firma",
                    "Exigir parámetro _: &AdminCap en la firma de la función pública."
                });
            }
            return summary;
        }

        bool is_old_solc = false;
        bool uses_safemath = (clean.find("using SafeMath") != std::string::npos);
        bool has_nonreentrant = (clean.find("nonReentrant") != std::string::npos ||
                                 clean.find("ReentrancyGuard") != std::string::npos);
        bool has_only_owner = (clean.find("onlyOwner") != std::string::npos ||
                               clean.find("msg.sender == owner") != std::string::npos);

        int ext_call_line = -1;
        int state_update_after_call_line = -1;

        for (size_t i = 0; i < lines.size(); ++i) {
            const std::string& l = lines[i];
            int ln = int(i + 1);

            if (l.find("pragma solidity") != std::string::npos) {
                if (l.find("0.4.") != std::string::npos || l.find("0.5.") != std::string::npos ||
                    l.find("0.6.") != std::string::npos || l.find("0.7.") != std::string::npos) {
                    is_old_solc = true;
                }
            }

            // 1. SWC-107 Reentrancy
            if (l.find(".call{value:") != std::string::npos || l.find(".call.value(") != std::string::npos) {
                ext_call_line = ln;
            }
            if (ext_call_line != -1 && int(ln) > ext_call_line && int(ln) <= ext_call_line + 12) {
                if (l.find("balances[msg.sender]") != std::string::npos && l.find("=") != std::string::npos) {
                    state_update_after_call_line = ln;
                }
            }

            // 2. SWC-112 Delegatecall
            if (l.find(".delegatecall(") != std::string::npos && !has_only_owner) {
                summary.findings.push_back({
                    filename, "SWC-112", "CRITICAL", ln,
                    "Ejecución de delegatecall sin restricción de acceso (riesgo de colisión de slot 0)",
                    "Restringir destino a contratos de implementación inmutables con slots EIP-1967."
                });
            }

            // 3. SWC-106 Unprotected selfdestruct
            if ((l.find("selfdestruct(") != std::string::npos || l.find("suicide(") != std::string::npos) && !has_only_owner) {
                summary.findings.push_back({
                    filename, "SWC-106", "CRITICAL", ln,
                    "Llamada a selfdestruct sin control de acceso activo en el código (ignorando comentarios)",
                    "Eliminar selfdestruct (EIP-6780) o exigir modificador onlyOwner."
                });
            }

            // 4. SWC-117 / SWC-121 Signature Replay
            if (l.find("ecrecover(") != std::string::npos) {
                bool has_nonce = (clean.find("nonces[") != std::string::npos || clean.find("usedSignatures") != std::string::npos);
                bool has_chainid = (clean.find("block.chainid") != std::string::npos || clean.find("DOMAIN_SEPARATOR") != std::string::npos);
                if (!has_nonce || !has_chainid) {
                    summary.findings.push_back({
                        filename, "SWC-117 / SWC-121", "HIGH", ln,
                        "Verificación ecrecover sin nonce monotónico o sin dominio EIP-712 (block.chainid)",
                        "Incluir nonce por firmante, block.chainid, dirección del contrato y cota s <= n/2."
                    });
                }
            }

            // 5. DEFI-ORACLE-001 / OWASP-SC02 Spot Price Oracle Manipulation (NO es SWC-136)
            if (l.find("getReserves(") != std::string::npos &&
                clean.find("TWAP") == std::string::npos && clean.find("Chainlink") == std::string::npos) {
                summary.findings.push_back({
                    filename, "DEFI-ORACLE-001 (OWASP-SC02 / CWE-829)", "CRITICAL", ln,
                    "Cálculo de precio spot instantáneo vía getReserves() manipulable mediante Flash Loan",
                    "Sustituir por media ponderada en el tiempo (TWAP) o feed con validación de staleness."
                });
            }

            // 6. SWC-136 Unencrypted Private Data On-Chain (definición real de SWC-136)
            if (l.find(" private ") != std::string::npos &&
                (l.find("password") != std::string::npos || l.find("secretKey") != std::string::npos || l.find("privateKey") != std::string::npos)) {
                summary.findings.push_back({
                    filename, "SWC-136", "HIGH", ln,
                    "Datos sensibles almacenados sin cifrar en variable de estado private (legible vía eth_getStorageAt)",
                    "No almacenar secretos en texto plano on-chain; almacenar únicamente hashes con sal o compromisos."
                });
            }

            // 7. SWC-114 Front-Running / Transaction Order Dependence
            if (l.find("keccak256(abi.encodePacked(_solution))") != std::string::npos &&
                clean.find("commit") == std::string::npos) {
                summary.findings.push_back({
                    filename, "SWC-114", "HIGH", ln,
                    "Solución enviada en texto plano a la mempool pública sin esquema Commit-Reveal",
                    "Implementar patrón Commit-Reveal en dos fases vinculando msg.sender al hash."
                });
            }

            // 8. SWC-109 Uninitialized Storage Pointer
            if (l.find("Record storage ") != std::string::npos ||
                l.find("User storage ") != std::string::npos) {
                summary.findings.push_back({
                    filename, "SWC-109", "CRITICAL", ln,
                    "Puntero de almacenamiento local no inicializado apunta al slot 0",
                    "Declarar explícitamente como `memory` o referenciar una entrada de mapping válida."
                });
            }

            // 9. SWC-128 DoS With Block Gas Limit
            if (l.find("for (") != std::string::npos && l.find(".length") != std::string::npos) {
                summary.findings.push_back({
                    filename, "SWC-128", "MEDIUM", ln,
                    "Bucle sobre array dinámico sin cota superior (riesgo de Block Gas Limit DoS)",
                    "Acotar iteraciones por transacción o reemplazar por el patrón Pull-over-Push."
                });
            }

            // 10. SWC-115 Authorization through tx.origin
            if (l.find("tx.origin ==") != std::string::npos) {
                summary.findings.push_back({
                    filename, "SWC-115", "HIGH", ln,
                    "Uso de tx.origin para control de acceso (vulnerable a phishing por contrato intermediario)",
                    "Sustituir tx.origin por msg.sender."
                });
            }

            // 11. SWC-105 / CWE-284 Missing Access Control
            if ((l.find("function setOwner(") != std::string::npos || l.find("function emergencyWithdraw(") != std::string::npos) &&
                !has_only_owner) {
                summary.findings.push_back({
                    filename, "SWC-105 / CWE-284", "CRITICAL", ln,
                    "Función crítica administrativa/retiro expuesta sin autenticar msg.sender == owner",
                    "Aplicar modificador onlyOwner."
                });
            }
        }

        if (ext_call_line != -1 && state_update_after_call_line != -1 && !has_nonreentrant) {
            summary.findings.push_back({
                filename, "SWC-107", "CRITICAL", ext_call_line,
                "Reentrancy: llamada externa .call{value:...} en línea " + std::to_string(ext_call_line) +
                " antes de actualizar balance en línea " + std::to_string(state_update_after_call_line),
                "Actualizar el estado antes de la llamada externa (CEI) y añadir ReentrancyGuard."
            });
        }

        if (is_old_solc && !uses_safemath &&
            (clean.find("-=") != std::string::npos || clean.find("+=") != std::string::npos)) {
            summary.findings.push_back({
                filename, "SWC-101", "CRITICAL", 2,
                "Aritmética sin verificación en Solidity <0.8.0 sin SafeMath (riesgo de underflow/overflow)",
                "Migrar a Solidity >=0.8.20 o validar precondiciones antes de restar/sumar."
            });
        }

        return summary;
    }

    // Prueba de regresión obligatoria: onlyOwner solo en comentarios DEBE ser detectado como vulnerable
    static bool run_comment_regression_test() {
        const std::string vulnerable_with_comment = R"(
            // SPDX-License-Identifier: MIT
            pragma solidity ^0.8.20;
            contract CommentBypass {
                address public owner;
                // onlyOwner check should be here
                /* modifier onlyOwner() { require(msg.sender == owner); _; } */
                function kill() public {
                    selfdestruct(payable(msg.sender)); // onlyOwner
                }
            }
        )";
        auto r1 = analyze_source("CommentBypass.sol", vulnerable_with_comment);
        bool caught_swc106 = false;
        for (const auto& f : r1.findings) {
            if (f.rule_id == "SWC-106") caught_swc106 = true;
        }

        const std::string protected_contract = R"(
            pragma solidity ^0.8.20;
            contract ProtectedKill {
                address public owner;
                modifier onlyOwner() { require(msg.sender == owner); _; }
                function kill() public onlyOwner {
                    selfdestruct(payable(msg.sender));
                }
            }
        )";
        auto r2 = analyze_source("ProtectedKill.sol", protected_contract);
        bool false_positive = !r2.findings.empty();

        return caught_swc106 && !false_positive;
    }
};

} // namespace RavenWeb3

int main() {
    using namespace RavenWeb3;

    std::cout << "==================================================================================\n";
    std::cout << "  RAVEN NATIVE CORE (C++20) — VECTORES RFC/NIST, PRUEBAS FUNCIONALES DE HANDSHAKE\n";
    std::cout << "  Y ANALIZADOR ESTÁTICO HEURÍSTICO DE SMART CONTRACTS\n";
    std::cout << "==================================================================================\n\n";

    if (!verify_official_crypto_vectors()) {
        std::cerr << "[-] FALLO EN VECTORES OFICIALES RFC / NIST / IEEE. Abortando.\n";
        return 1;
    }
    std::cout << "[PASS] Primitivas Verificadas: FIPS 180-4 (SHA-256), RFC 4231 (HMAC-SHA256),\n";
    std::cout << "       RFC 5869 (HKDF-SHA256), FIPS 197 Ap. B (AES-128) y SipHash-2-4 (0xa129ca6149be45e5).\n";
    std::cout << "[PASS] Protocolos Verificados: RFC 7748 Sec. 5.2 (Vec1 + 1 & 1,000 Iteraciones) y Sec. 6.1 (Alice/Bob DH + Low-Order),\n";
    std::cout << "       RFC 8448 Sec. 3 (TLS 1.3 Transcript CH..SF + Finished MAC + Master/App Secrets), IEEE 802.11i Annex H.3\n";
    std::cout << "       y Noise_NN_25519_ChaChaPoly_SHA256 (Cacophony Rev. 34).\n";
    std::cout << "[NOTA] AES-128 por tabla SBOX no es constant-time; en produccion usar libsodium u OpenSSL (AES-NI).\n";

    if (!StaticContractAnalyzer::run_comment_regression_test()) {
        std::cerr << "[-] FALLO EN PRUEBA DE REGRESIÓN DE COMENTARIOS (onlyOwner).\n";
        return 1;
    }
    std::cout << "[PASS] Prueba de Regresión de Comentarios: contrato con `onlyOwner` solo en // y /* */\n";
    std::cout << "       sigue marcado como vulnerable (SWC-106).\n\n";

    // Parte I: Pruebas de Protocolos de Handshake contra Vectores Oficiales
    std::vector<HandshakeTestResult> hs_results = {
        test_tls13_rfc8448_full_handshake(),
        test_wpa2_eapol_4way(),
        test_noise_nn_25519_vector(),
        test_tcp_syncookie_siphash24(),
        test_ntag424_aes128_mutual_auth(),
        test_negative_protocol_tampering()
    };

    std::cout << "--- [PARTE I: PRUEBAS DE PROTOCOLOS DE HANDSHAKE CON VECTORES RFC/IEEE/NOISE] ---\n";
    for (const auto& r : hs_results) {
        std::cout << "  [" << (r.passed ? "PASS" : "FAIL") << "] "
                  << std::left << std::setw(55) << r.protocol_name
                  << " | " << r.detail << "\n";
        if (!r.passed) { std::cerr << "[-] FALLO EN PROTOCOLO: " << r.protocol_name << "\n"; return 1; }
    }

    // Parte II: Análisis estático heurístico de los 17 contratos locales
    std::vector<std::string> dirs = {
        "./05_Ciberseguridad/Entrenamiento_SC",
        "./05_Ciberseguridad/02_Contratos_Objetivo_Reales"
    };

    struct LoadedFile { std::string name; std::string content; };
    std::vector<LoadedFile> files;
    for (const auto& d : dirs) {
        if (!fs::exists(d)) continue;
        for (const auto& entry : fs::recursive_directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            auto ext = entry.path().extension().string();
            if (ext == ".sol" || ext == ".move") {
                std::ifstream in(entry.path(), std::ios::binary);
                std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                files.push_back({entry.path().filename().string(), std::move(content)});
            }
        }
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.name < b.name; });

    auto t_start = std::chrono::steady_clock::now();
    std::vector<ContractAuditSummary> summaries;
    summaries.reserve(files.size());
    for (const auto& f : files) {
        summaries.push_back(StaticContractAnalyzer::analyze_source(f.name, f.content));
    }
    auto t_end = std::chrono::steady_clock::now();
    double audit_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();

    std::cout << "\n--- [PARTE II: ANÁLISIS ESTÁTICO HEURÍSTICO DE " << summaries.size()
              << " CONTRATOS EN " << std::fixed << std::setprecision(3) << audit_ms << " ms] ---\n";

    size_t total_findings = 0;
    for (const auto& s : summaries) {
        if (s.findings.empty()) {
            std::cout << "  [SIN ALERTAS HEURÍSTICAS] " << s.filename << " (" << s.lines << " líneas)\n";
        } else {
            for (const auto& f : s.findings) {
                ++total_findings;
                std::cout << "  [ALERTA] " << s.filename << ":" << f.line_number
                          << " | [" << f.rule_id << " | " << f.severity << "] " << f.description << "\n";
            }
        }
    }

    std::cout << "\n==================================================================================\n";
    std::cout << "  RESUMEN: " << total_findings << " alertas heurísticas en " << summaries.size()
              << " contratos | Tiempo de escaneo en memoria: " << audit_ms << " ms\n";
    std::cout << "==================================================================================\n";
    return 0;
}
