#pragma once

#include <immintrin.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace RavenNeural {

namespace fs = std::filesystem;

inline constexpr std::array<char, 4> kRvnbMagic = {'R', 'V', 'N', 'B'};
inline constexpr uint32_t kRvnbVersion = 1;
inline constexpr uint32_t kVocabDim = 16384;
inline constexpr uint32_t kEmbedDim = 128;

#pragma pack(push, 1)
struct RvnbHeader {
    char magic[4];
    uint32_t version;
    uint32_t vocabDim;
    uint32_t embedDim;
    uint32_t numDocs;
    uint32_t numExtraDocs;
    uint32_t epochsTrained;
    float finalLoss;
    uint64_t rctxDocCountCheck;
    uint64_t learnedCount;
    uint8_t reserved[16];
};
#pragma pack(pop)

static_assert(sizeof(RvnbHeader) == 64, "RvnbHeader must be exactly 64 bytes");

struct SparseFeature {
    uint32_t index;
    float weight;
};

struct ExtraLearnedEntry {
    uint8_t kind = 2; // RLVR_INVARIANT
    uint64_t contentHash = 0;
    std::string title;
    std::string body;
    std::array<int8_t, kEmbedDim> qEmb{};
    float scale = 1.0f;
};

struct EncodedBuffer {
    std::array<float, kEmbedDim> pool{};
    std::array<float, kEmbedDim> p{};
    std::array<float, kEmbedDim> hPre{};
    std::array<float, kEmbedDim> h{};
    std::array<float, kEmbedDim> raw{};
    std::array<float, kEmbedDim> out{};
    float poolNorm = 1.0f;
    float rawNorm = 1.0f;
};

struct ExtractedQueryFeatures {
    std::vector<SparseFeature> features;
    std::vector<std::string> cleanTokens;
    std::vector<std::string> contentTokens;
    std::unordered_set<uint32_t> trigramHashes;
};

inline uint64_t fnv1a64(std::string_view sv) noexcept {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : sv) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

inline uint32_t fnv1a32Salt(std::string_view sv, uint32_t salt) noexcept {
    uint32_t h = 2166136261u ^ salt;
    for (unsigned char c : sv) {
        h ^= static_cast<uint32_t>(c);
        h *= 16777619u;
    }
    h ^= (h >> 16);
    h *= 0x85ebca6bu;
    h ^= (h >> 13);
    return h;
}

/**
 * Normalizador Anti-Beta y extractor de hiper-tokens RVOC 65K + trigrams.
 * Neutraliza ataques de caracter invisible (ZWSP/ZWNJ/ZWJ/BOM/soft-hyphen),
 * leetspeak clinico/tecnico manteniendo codigos CIE-10/metricas (A97.1, R17, 65K),
 * y aplica filtro de stopwords bilingue para evitar colisiones por relleno.
 */
class AntiBetaNormalizer {
public:
    bool loadRvoc(const fs::path& rvocPath) {
        rvocTokens_.clear();
        std::ifstream ifs(rvocPath, std::ios::binary);
        if (!ifs) return false;
        char magic[4]{};
        ifs.read(magic, 4);
        if (!ifs || std::memcmp(magic, "RVOC", 4) != 0) return false;
        uint32_t count = 0;
        ifs.read(reinterpret_cast<char*>(&count), sizeof(count));
        if (!ifs || count > 262144u) return false;

        for (uint32_t i = 0; i < count; ++i) {
            uint16_t id = 0;
            uint16_t len = 0;
            ifs.read(reinterpret_cast<char*>(&id), sizeof(id));
            ifs.read(reinterpret_cast<char*>(&len), sizeof(len));
            if (!ifs || len > 4096u) return false;
            std::string raw(len, '\0');
            if (len > 0) ifs.read(raw.data(), len);
            if (!ifs) return false;

            std::string clean = foldAsciiLower(stripZeroWidthUtf8(raw));
            while (!clean.empty() && !isAlnumAscii(clean.front())) clean.erase(clean.begin());
            while (!clean.empty() && !isAlnumAscii(clean.back())) clean.pop_back();
            if (clean.size() >= 2 && !isStopword(clean)) {
                rvocTokens_[clean] = id;
            }
        }
        rvocLoaded_ = !rvocTokens_.empty();
        return rvocLoaded_;
    }

    size_t rvocCount() const noexcept { return rvocTokens_.size(); }
    bool isRvocLoaded() const noexcept { return rvocLoaded_; }

    static bool isAlnumAscii(char c) noexcept {
        unsigned char u = static_cast<unsigned char>(c);
        return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9');
    }

    static bool isAlphaAscii(char c) noexcept {
        unsigned char u = static_cast<unsigned char>(c);
        return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z');
    }

    static bool isDigitAscii(char c) noexcept {
        unsigned char u = static_cast<unsigned char>(c);
        return (u >= '0' && u <= '9');
    }

    /** Elimina secuencias UTF-8 de ancho cero antes de tokenizar o plegar acentos. */
    static std::string stripZeroWidthUtf8(std::string_view input) {
        std::string out;
        out.reserve(input.size());
        size_t i = 0;
        const size_t n = input.size();
        while (i < n) {
            const uint8_t b0 = static_cast<uint8_t>(input[i]);
            if (b0 == 0xC2 && i + 1 < n && static_cast<uint8_t>(input[i + 1]) == 0xAD) {
                i += 2; // Soft hyphen U+00AD
                continue;
            }
            if (b0 == 0xCD && i + 1 < n && static_cast<uint8_t>(input[i + 1]) == 0x8F) {
                i += 2; // Combining grapheme joiner U+034F
                continue;
            }
            if (b0 == 0xEF && i + 2 < n &&
                static_cast<uint8_t>(input[i + 1]) == 0xBB &&
                static_cast<uint8_t>(input[i + 2]) == 0xBF) {
                i += 3; // BOM / ZWNBSP U+FEFF
                continue;
            }
            if (b0 == 0xE2 && i + 2 < n) {
                const uint8_t b1 = static_cast<uint8_t>(input[i + 1]);
                const uint8_t b2 = static_cast<uint8_t>(input[i + 2]);
                if (b1 == 0x80 && ((b2 >= 0x8B && b2 <= 0x8F) || (b2 >= 0xAA && b2 <= 0xAE))) {
                    i += 3; // U+200B..200F, U+202A..202E
                    continue;
                }
                if (b1 == 0x81 && b2 >= 0xA0 && b2 <= 0xA4) {
                    i += 3; // U+2060..2064
                    continue;
                }
            }
            out.push_back(static_cast<char>(b0));
            ++i;
        }
        return out;
    }

    /** Pliega acentos Latin UTF-8 y minusculas ASCII preservando estructura de palabras. */
    static std::string foldAsciiLower(std::string_view cleanUtf8) {
        std::string out;
        out.reserve(cleanUtf8.size());
        size_t i = 0;
        const size_t n = cleanUtf8.size();
        while (i < n) {
            const uint8_t c0 = static_cast<uint8_t>(cleanUtf8[i]);
            if (c0 < 0x80) {
                if (c0 >= 'A' && c0 <= 'Z') out.push_back(static_cast<char>(c0 + 32));
                else out.push_back(static_cast<char>(c0));
                ++i;
                continue;
            }
            if (c0 == 0xC3 && i + 1 < n) {
                const uint8_t c1 = static_cast<uint8_t>(cleanUtf8[i + 1]);
                char mapped = ' ';
                switch (c1) {
                    case 0xA0: case 0xA1: case 0xA2: case 0xA3: case 0xA4: case 0xA5:
                    case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: mapped = 'a'; break;
                    case 0xA8: case 0xA9: case 0xAA: case 0xAB:
                    case 0x88: case 0x89: case 0x8A: case 0x8B: mapped = 'e'; break;
                    case 0xAC: case 0xAD: case 0xAE: case 0xAF:
                    case 0x8C: case 0x8D: case 0x8E: case 0x8F: mapped = 'i'; break;
                    case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6:
                    case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: mapped = 'o'; break;
                    case 0xB9: case 0xBA: case 0xBB: case 0xBC:
                    case 0x99: case 0x9A: case 0x9B: case 0x9C: mapped = 'u'; break;
                    case 0xB1: case 0x91: mapped = 'n'; break;
                    case 0xA7: case 0x87: mapped = 'c'; break;
                    default: mapped = ' '; break;
                }
                out.push_back(mapped);
                i += 2;
                continue;
            }
            if ((c0 & 0xE0) == 0xC0 && i + 1 < n) {
                out.push_back(' ');
                i += 2;
            } else if ((c0 & 0xF0) == 0xE0 && i + 2 < n) {
                out.push_back(' ');
                i += 3;
            } else if ((c0 & 0xF8) == 0xF0 && i + 3 < n) {
                out.push_back(' ');
                i += 4;
            } else {
                out.push_back(' ');
                ++i;
            }
        }
        return out;
    }

    /** Reconstruye palabras ofuscadas letra por letra con puntos o espacios (ej. m.e.t.a.m.i.z.o.l, d e n g u e). */
    static std::string collapseSpacedOrDottedLetters(std::string_view src) {
        std::string out;
        out.reserve(src.size());
        size_t i = 0;
        const size_t n = src.size();
        auto isSep = [](char ch) noexcept {
            return ch == ' ' || ch == '.' || ch == '-' || ch == '_' || ch == '/';
        };
        while (i < n) {
            const bool boundaryBefore = (i == 0 || !isAlnumAscii(src[i - 1]));
            if (boundaryBefore && isAlphaAscii(src[i]) &&
                (i + 1 < n && isSep(src[i + 1]))) {
                size_t j = i;
                std::string collapsed;
                while (j < n && isAlphaAscii(src[j])) {
                    // Verificar que despues de la letra hay un separador o frontera de fin de palabra
                    if (j + 1 < n && isAlnumAscii(src[j + 1])) break;
                    collapsed.push_back(src[j]);
                    if (j + 2 < n && isSep(src[j + 1]) && isAlphaAscii(src[j + 2]) &&
                        (j + 3 >= n || !isAlnumAscii(src[j + 3]))) {
                        j += 2;
                    } else {
                        ++j;
                        break;
                    }
                }
                if (collapsed.size() >= 4) {
                    out.append(collapsed);
                    i = j;
                    continue;
                }
            }
            out.push_back(src[i]);
            ++i;
        }
        return out;
    }

    /** Prepara texto UTF-8 limpio (sin ZWSP/BOM/c++/dot-split) antes de llamar a RavenBilingual. */
    static std::string sanitizeForBilingualAndRctx(std::string_view raw) {
        std::string noZw = stripZeroWidthUtf8(raw);
        std::string out;
        out.reserve(noZw.size() + 16);
        for (size_t i = 0; i < noZw.size(); ++i) {
            if ((noZw[i] == 'c' || noZw[i] == 'C') && i + 2 < noZw.size() &&
                noZw[i + 1] == '+' && noZw[i + 2] == '+') {
                out += "cpp";
                i += 2;
                continue;
            }
            out.push_back(noZw[i]);
        }
        return collapseSpacedOrDottedLetters(out);
    }

    static bool isStopword(std::string_view tok) noexcept {
        static constexpr std::array<std::string_view, 90> kStops = {
            "el", "la", "los", "las", "un", "una", "unos", "unas", "de", "del",
            "al", "a", "en", "con", "por", "para", "sin", "sobre", "entre", "hacia",
            "desde", "hasta", "se", "su", "sus", "mi", "mis", "tu", "tus", "es",
            "son", "era", "fue", "ser", "estar", "esta", "este", "esto", "estos",
            "estas", "ese", "esa", "eso", "que", "cual", "cuales", "como", "cuando",
            "donde", "quien", "y", "o", "u", "pero", "mas", "si", "no", "ni",
            "ya", "muy", "hay", "the", "an", "and", "or", "but", "in", "on", "at",
            "to", "for", "of", "with", "by", "from", "as", "is", "are", "was",
            "were", "be", "been", "this", "that", "these", "those", "it", "its",
            "what", "how"
        };
        for (const auto& s : kStops) {
            if (tok == s) return true;
        }
        return false;
    }

    static bool isImportantShortToken(std::string_view tok) noexcept {
        if (tok.size() != 2) return false;
        static constexpr std::array<std::string_view, 22> kShort = {
            "ui", "ai", "db", "io", "os", "id", "c2", "b2", "r1", "ph",
            "k1", "k2", "v1", "v2", "3d", "2d", "ml", "dl", "pe", "l1", "l2", "pk"
        };
        for (const auto& s : kShort) {
            if (tok == s) return true;
        }
        return (isAlphaAscii(tok[0]) && isDigitAscii(tok[1])) ||
               (isDigitAscii(tok[0]) && isAlphaAscii(tok[1]));
    }

    /**
     * Intenta des-ofuscar leet-speak sin corromper codigos clinicos/tecnicos (A97, R17, WIN32).
     * Solo emite gemelo si letters >= 3, digits >= 1, letters >= digits y todos los digitos son leet validos.
     */
    static bool tryDeleetToken(std::string_view tok, std::string& outDeleeted) {
        size_t letters = 0;
        size_t digits = 0;
        std::string candidate;
        candidate.reserve(tok.size());
        for (char ch : tok) {
            if (isAlphaAscii(ch)) {
                ++letters;
                candidate.push_back(ch);
            } else if (isDigitAscii(ch)) {
                ++digits;
                switch (ch) {
                    case '4': candidate.push_back('a'); break;
                    case '3': candidate.push_back('e'); break;
                    case '1': candidate.push_back('i'); break;
                    case '0': candidate.push_back('o'); break;
                    case '5': candidate.push_back('s'); break;
                    case '7': candidate.push_back('t'); break;
                    default: return false;
                }
            } else {
                return false;
            }
        }
        if (digits == 0 || letters < 3 || letters < digits) return false;
        outDeleeted = std::move(candidate);
        return true;
    }

    /** Construye tokens limpios + gemelos anti-leet (util tambien para mejorar BM25). */
    std::vector<std::string> tokenizeAntiBeta(std::string_view raw, bool includeDeleeted = true) const {
        const std::string pre = foldAsciiLower(sanitizeForBilingualAndRctx(raw));
        std::vector<std::string> rawWords;
        std::string cur;
        for (size_t i = 0; i < pre.size(); ++i) {
            char c = pre[i];
            if (isAlnumAscii(c)) {
                cur.push_back(c);
            } else if ((c == '@' || c == '$') && !cur.empty() && i + 1 < pre.size() && isAlnumAscii(pre[i + 1])) {
                cur.push_back(c == '@' ? 'a' : 's');
            } else {
                if (!cur.empty()) {
                    rawWords.push_back(std::move(cur));
                    cur.clear();
                }
            }
        }
        if (!cur.empty()) rawWords.push_back(std::move(cur));

        std::vector<std::string> result;
        result.reserve(rawWords.size() * 2);
        std::string deleeted;
        for (const auto& w : rawWords) {
            if (w.empty()) continue;
            if (isStopword(w)) continue;
            if (w.size() >= 3 || isImportantShortToken(w) || (w.size() == 2 && isDigitAscii(w[0]) && isDigitAscii(w[1]))) {
                result.push_back(w);
            } else if (rvocLoaded_ && rvocTokens_.find(w) != rvocTokens_.end()) {
                result.push_back(w);
            }
            if (includeDeleeted && tryDeleetToken(w, deleeted) && !isStopword(deleeted)) {
                if (deleeted != w) result.push_back(deleeted);
            }
        }
        return result;
    }

    /** Extrae vector disperso hashing-trick [0..kVocabDim) + hashes de trigramas para gating. */
    ExtractedQueryFeatures extractFeatures(std::string_view title,
                                           std::string_view body,
                                           float dropProb = 0.0f,
                                           std::mt19937* rng = nullptr) const {
        ExtractedQueryFeatures res;
        std::unordered_map<uint32_t, float> acc;
        acc.reserve(128);

        auto addWeight = [&](uint32_t salt, std::string_view gram, float w) {
            const uint32_t bucket = fnv1a32Salt(gram, salt) % kVocabDim;
            acc[bucket] += w;
        };

        std::uniform_real_distribution<float> uni(0.0f, 1.0f);

        auto processSpan = [&](std::string_view span, float baseMult) {
            const auto toks = tokenizeAntiBeta(span, true);
            for (size_t idx = 0; idx < toks.size(); ++idx) {
                const auto& tok = toks[idx];
                if (dropProb > 0.0f && rng && uni(*rng) < dropProb) continue;

                res.cleanTokens.push_back(tok);
                if (tok.size() >= 3 || isImportantShortToken(tok)) {
                    res.contentTokens.push_back(tok);
                }

                // 1. Token de palabra exacto
                addWeight(0x11A3B1u, tok, 1.25f * baseMult);

                // 2. Match exacto o subpalabra larga en RVOC 65K
                if (rvocLoaded_) {
                    auto it = rvocTokens_.find(tok);
                    if (it != rvocTokens_.end()) {
                        const uint32_t rvBucket = (0x9E3779B9u ^ (static_cast<uint32_t>(it->second) * 2654435761u)) % kVocabDim;
                        acc[rvBucket] += 1.45f * baseMult;
                    } else if (tok.size() >= 6) {
                        const size_t maxL = std::min<size_t>(tok.size(), 14);
                        for (size_t pos = 0; pos + 4 <= tok.size(); ++pos) {
                            for (size_t len = 4; pos + len <= tok.size() && len <= maxL; ++len) {
                                std::string sub = tok.substr(pos, len);
                                auto sit = rvocTokens_.find(sub);
                                if (sit != rvocTokens_.end()) {
                                    const uint32_t rvBucket = (0x9E3779B9u ^ (static_cast<uint32_t>(sit->second) * 2654435761u)) % kVocabDim;
                                    acc[rvBucket] += 0.75f * baseMult;
                                }
                            }
                        }
                    }
                }

                // 3. Bigrama contextual para coherencia de frase
                if (idx + 1 < toks.size()) {
                    std::string bg;
                    bg.reserve(tok.size() + 1 + toks[idx + 1].size());
                    bg.append(tok);
                    bg.push_back('_');
                    bg.append(toks[idx + 1]);
                    addWeight(0x22C4D5u, bg, 0.85f * baseMult);
                }

                // 4. Trigramas con fronteras (^...$) para inmunidad ante typos OCR / Anti-Leet / 2-char UI
                std::string padded;
                padded.reserve(tok.size() + 2);
                padded.push_back('^');
                padded.append(tok);
                padded.push_back('$');
                if (padded.size() >= 3) {
                    for (size_t p = 0; p + 3 <= padded.size(); ++p) {
                        std::string_view tri(padded.data() + p, 3);
                        addWeight(0x44F6A1u, tri, 0.45f * baseMult);
                        res.trigramHashes.insert(fnv1a32Salt(tri, 0x771234u));
                    }
                }
                // 5. 4-gramas internos para alta precision morfologica
                if (padded.size() >= 4) {
                    for (size_t p = 0; p + 4 <= padded.size(); ++p) {
                        std::string_view quad(padded.data() + p, 4);
                        addWeight(0x55B8C2u, quad, 0.35f * baseMult);
                    }
                }
            }
        };

        if (!title.empty()) processSpan(title, 1.35f);
        if (!body.empty()) {
            const std::string_view clampedBody = body.substr(0, std::min<size_t>(body.size(), 900));
            processSpan(clampedBody, 0.90f);
        }

        res.features.reserve(acc.size());
        for (const auto& kv : acc) {
            const float clipped = std::min(kv.second, 4.0f);
            if (clipped > 1e-4f) res.features.push_back({kv.first, clipped});
        }
        std::sort(res.features.begin(), res.features.end(),
                  [](const SparseFeature& a, const SparseFeature& b) { return a.index < b.index; });
        return res;
    }

private:
    std::unordered_map<std::string, uint16_t> rvocTokens_;
    bool rvocLoaded_ = false;
};

// ---------------- AVX2 / FMA Primitivas Soberanas ----------------

inline float hsum256_ps(__m256 v) noexcept {
    __m128 lo = _mm256_castps256_ps128(v);
    __m128 hi = _mm256_extractf128_ps(v, 1);
    __m128 s = _mm_add_ps(lo, hi);
    s = _mm_hadd_ps(s, s);
    s = _mm_hadd_ps(s, s);
    return _mm_cvtss_f32(s);
}

inline float dot128_avx2(const float* a, const float* b) noexcept {
    __m256 acc0 = _mm256_setzero_ps();
    __m256 acc1 = _mm256_setzero_ps();
    for (size_t k = 0; k < kEmbedDim; k += 16) {
        __m256 va0 = _mm256_loadu_ps(a + k);
        __m256 vb0 = _mm256_loadu_ps(b + k);
        __m256 va1 = _mm256_loadu_ps(a + k + 8);
        __m256 vb1 = _mm256_loadu_ps(b + k + 8);
        acc0 = _mm256_fmadd_ps(va0, vb0, acc0);
        acc1 = _mm256_fmadd_ps(va1, vb1, acc1);
    }
    return hsum256_ps(_mm256_add_ps(acc0, acc1));
}

inline void fmadd128_avx2(float* dst, const float* src, float scalar) noexcept {
    const __m256 s = _mm256_set1_ps(scalar);
    for (size_t k = 0; k < kEmbedDim; k += 16) {
        __m256 d0 = _mm256_loadu_ps(dst + k);
        __m256 x0 = _mm256_loadu_ps(src + k);
        d0 = _mm256_fmadd_ps(x0, s, d0);
        _mm256_storeu_ps(dst + k, d0);

        __m256 d1 = _mm256_loadu_ps(dst + k + 8);
        __m256 x1 = _mm256_loadu_ps(src + k + 8);
        d1 = _mm256_fmadd_ps(x1, s, d1);
        _mm256_storeu_ps(dst + k + 8, d1);
    }
}

/** Producto punto exacto INT8 x INT8 en 128 dimensiones usando ensanchamiento a INT16 + _mm256_madd_epi16. */
inline int32_t dot128_int8_avx2(const int8_t* a, const int8_t* b) noexcept {
    __m256i acc = _mm256_setzero_si256();
    for (size_t k = 0; k < kEmbedDim; k += 16) {
        const __m128i va8 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(a + k));
        const __m128i vb8 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + k));
        const __m256i va16 = _mm256_cvtepi8_epi16(va8);
        const __m256i vb16 = _mm256_cvtepi8_epi16(vb8);
        acc = _mm256_add_epi32(acc, _mm256_madd_epi16(va16, vb16));
    }
    const __m128i lo = _mm256_castsi256_si128(acc);
    const __m128i hi = _mm256_extracti128_si256(acc, 1);
    __m128i sum = _mm_add_epi32(lo, hi);
    sum = _mm_hadd_epi32(sum, sum);
    sum = _mm_hadd_epi32(sum, sum);
    return _mm_cvtsi128_si32(sum);
}

inline float l2Normalize128(const float* src, float* dst) noexcept {
    const float sq = dot128_avx2(src, src);
    const float norm = std::sqrt(sq + 1e-8f);
    const float inv = 1.0f / norm;
    const __m256 vinv = _mm256_set1_ps(inv);
    for (size_t k = 0; k < kEmbedDim; k += 8) {
        __m256 v = _mm256_loadu_ps(src + k);
        _mm256_storeu_ps(dst + k, _mm256_mul_ps(v, vinv));
    }
    return norm;
}

inline void quantize128Int8(const float* src, int8_t* dst, float& outScale) noexcept {
    float maxAbs = 0.0f;
    for (size_t k = 0; k < kEmbedDim; ++k) {
        float a = std::fabs(src[k]);
        if (a > maxAbs) maxAbs = a;
    }
    outScale = (maxAbs > 1e-7f) ? (maxAbs / 127.0f) : 1.0f;
    const float inv = 1.0f / outScale;
    for (size_t k = 0; k < kEmbedDim; ++k) {
        long q = std::lround(src[k] * inv);
        if (q > 127) q = 127;
        if (q < -127) q = -127;
        dst[k] = static_cast<int8_t>(q);
    }
}

/**
 * Codificador Neuronal Soberano (Float32 Trainable + INT8 Anclas de Conocimiento).
 * Formato binario RVNB v1 autocontenido:
 *   [RvnbHeader 64B] + [embTable F32] + [W1 F32] + [b1 F32] +
 *   [docEmb INT8] + [docScales F32] + [docKinds U8] + [ExtraLearnedEntries...]
 */
class SovereignNeuralEncoder {
public:
    SovereignNeuralEncoder() { resetWeightsDeterministic(424243u); }

    void resetWeightsDeterministic(uint32_t seed) {
        embTable_.assign(static_cast<size_t>(kVocabDim) * kEmbedDim, 0.0f);
        W1_.assign(static_cast<size_t>(kEmbedDim) * kEmbedDim, 0.0f);
        b1_.assign(kEmbedDim, 0.0f);

        std::mt19937 rng(seed);
        std::normal_distribution<float> embDist(0.0f, 0.045f);
        for (float& v : embTable_) v = embDist(rng);

        // W1 inicializada cerca de proyeccion ortogonal ligera para estabilidad de gradiente
        std::normal_distribution<float> wDist(0.0f, 0.035f);
        for (uint32_t i = 0; i < kEmbedDim; ++i) {
            for (uint32_t j = 0; j < kEmbedDim; ++j) {
                W1_[i * kEmbedDim + j] = wDist(rng) + (i == j ? 0.25f : 0.0f);
            }
        }
    }

    void initMomentumBuffers() {
        velEmb_.assign(embTable_.size(), 0.0f);
        velW1_.assign(W1_.size(), 0.0f);
        velB1_.assign(b1_.size(), 0.0f);
    }

    void forward(const std::vector<SparseFeature>& feats, EncodedBuffer& buf) const noexcept {
        buf.pool.fill(0.0f);
        for (const auto& f : feats) {
            if (f.index >= kVocabDim) continue;
            fmadd128_avx2(buf.pool.data(), embTable_.data() + static_cast<size_t>(f.index) * kEmbedDim, f.weight);
        }
        buf.poolNorm = l2Normalize128(buf.pool.data(), buf.p.data());

        for (uint32_t i = 0; i < kEmbedDim; ++i) {
            const float pre = b1_[i] + dot128_avx2(W1_.data() + static_cast<size_t>(i) * kEmbedDim, buf.p.data());
            buf.hPre[i] = pre;
            buf.h[i] = (pre > 0.0f) ? (pre < 6.0f ? pre : 6.0f) : 0.0f;
            buf.raw[i] = buf.p[i] + 0.35f * buf.h[i];
        }
        buf.rawNorm = l2Normalize128(buf.raw.data(), buf.out.data());
    }

    void encodeNormalizedFloat(const std::vector<SparseFeature>& feats, float* out128) const noexcept {
        EncodedBuffer buf;
        forward(feats, buf);
        std::memcpy(out128, buf.out.data(), kEmbedDim * sizeof(float));
    }

    /**
     * Un paso SGD+Momentum de margen contrastivo para un par (ancla q, positivo dPos) y un negativo dNeg.
     * Empuja cos(q, dPos) -> +1 (margen objetivo 0.85) y cos(q, dNeg) <= targetNegMax.
     * Retorna perdida del par.
     */
    float trainContrastivePairStep(const std::vector<SparseFeature>& qFeats,
                                   const std::vector<SparseFeature>& posFeats,
                                   const std::vector<SparseFeature>& negFeats,
                                   float lr,
                                   float momentum,
                                   float weightDecay,
                                   float targetNegMax = 0.08f) {
        if (qFeats.empty() || posFeats.empty()) return 0.0f;
        if (velEmb_.size() != embTable_.size()) initMomentumBuffers();

        EncodedBuffer bQ, bPos, bNeg;
        forward(qFeats, bQ);
        forward(posFeats, bPos);
        const bool hasNeg = !negFeats.empty();
        if (hasNeg) forward(negFeats, bNeg);

        const float cosPos = dot128_avx2(bQ.out.data(), bPos.out.data());
        const float cosNeg = hasNeg ? dot128_avx2(bQ.out.data(), bNeg.out.data()) : -1.0f;

        std::array<float, kEmbedDim> gQ{};
        std::array<float, kEmbedDim> gPos{};
        std::array<float, kEmbedDim> gNeg{};
        float loss = 0.0f;

        // 1. Perdida positiva hinge cuadratica: max(0, 0.85 - cosPos)^2
        if (cosPos < 0.85f) {
            const float diff = 0.85f - cosPos;
            loss += diff * diff;
            const float dCos = -2.0f * diff;
            fmadd128_avx2(gQ.data(), bPos.out.data(), dCos);
            fmadd128_avx2(gPos.data(), bQ.out.data(), dCos);
        }

        // 2. Perdida negativa hinge cuadratica: max(0, cosNeg - targetNegMax)^2
        if (hasNeg && cosNeg > targetNegMax) {
            const float diffN = cosNeg - targetNegMax;
            loss += 1.25f * diffN * diffN;
            const float dCosN = 2.5f * diffN;
            fmadd128_avx2(gQ.data(), bNeg.out.data(), dCosN);
            fmadd128_avx2(gNeg.data(), bQ.out.data(), dCosN);
        }

        if (loss <= 1e-7f) return 0.0f;

        auto backpropOne = [&](const std::vector<SparseFeature>& feats,
                               const EncodedBuffer& buf,
                               const float* gOut) {
            // dOut -> dRaw
            const float dDotOut = dot128_avx2(gOut, buf.out.data());
            const float invRaw = 1.0f / buf.rawNorm;
            std::array<float, kEmbedDim> gRaw{};
            for (uint32_t k = 0; k < kEmbedDim; ++k) {
                gRaw[k] = (gOut[k] - dDotOut * buf.out[k]) * invRaw;
            }

            // dRaw -> gHPre & gP inicial
            std::array<float, kEmbedDim> gHPre{};
            std::array<float, kEmbedDim> gP = gRaw;
            for (uint32_t i = 0; i < kEmbedDim; ++i) {
                const bool active = (buf.hPre[i] > 0.0f && buf.hPre[i] < 6.0f);
                gHPre[i] = active ? (0.35f * gRaw[i]) : 0.0f;
                if (active && gHPre[i] != 0.0f) {
                    fmadd128_avx2(gP.data(), W1_.data() + static_cast<size_t>(i) * kEmbedDim, gHPre[i]);
                }
            }

            // Actualizar b1 y W1
            for (uint32_t i = 0; i < kEmbedDim; ++i) {
                const float gh = std::clamp(gHPre[i], -2.0f, 2.0f);
                velB1_[i] = momentum * velB1_[i] + gh;
                b1_[i] -= lr * velB1_[i];

                if (std::fabs(gh) > 1e-7f) {
                    float* wRow = W1_.data() + static_cast<size_t>(i) * kEmbedDim;
                    float* vRow = velW1_.data() + static_cast<size_t>(i) * kEmbedDim;
                    for (uint32_t j = 0; j < kEmbedDim; ++j) {
                        const float grad = gh * buf.p[j] + weightDecay * wRow[j];
                        vRow[j] = momentum * vRow[j] + grad;
                        wRow[j] -= lr * vRow[j];
                    }
                }
            }

            // dP -> dPool
            const float dDotP = dot128_avx2(gP.data(), buf.p.data());
            const float invPool = 1.0f / buf.poolNorm;
            std::array<float, kEmbedDim> gPool{};
            for (uint32_t k = 0; k < kEmbedDim; ++k) {
                gPool[k] = std::clamp((gP[k] - dDotP * buf.p[k]) * invPool, -2.0f, 2.0f);
            }

            // Actualizar embTable disperso
            for (const auto& f : feats) {
                if (f.index >= kVocabDim) continue;
                float* eRow = embTable_.data() + static_cast<size_t>(f.index) * kEmbedDim;
                float* vRow = velEmb_.data() + static_cast<size_t>(f.index) * kEmbedDim;
                const float w = f.weight;
                for (uint32_t k = 0; k < kEmbedDim; ++k) {
                    const float grad = w * gPool[k] + weightDecay * eRow[k];
                    vRow[k] = momentum * vRow[k] + grad;
                    eRow[k] -= lr * vRow[k];
                }
            }
        };

        backpropOne(qFeats, bQ, gQ.data());
        backpropOne(posFeats, bPos, gPos.data());
        if (hasNeg) backpropOne(negFeats, bNeg, gNeg.data());
        return loss;
    }

    void resizeDocAnchors(uint32_t nDocs) {
        numDocs_ = nDocs;
        docEmb_.assign(static_cast<size_t>(nDocs) * kEmbedDim, 0);
        docScales_.assign(nDocs, 1.0f);
        docKinds_.assign(nDocs, 1);
    }

    void setDocAnchor(uint32_t docId, uint8_t kind, const std::vector<SparseFeature>& feats) {
        if (docId >= numDocs_) return;
        std::array<float, kEmbedDim> vec{};
        encodeNormalizedFloat(feats, vec.data());
        float sc = 1.0f;
        quantize128Int8(vec.data(), docEmb_.data() + static_cast<size_t>(docId) * kEmbedDim, sc);
        docScales_[docId] = sc;
        docKinds_[docId] = kind;
    }

    void upsertExtraLearnedDoc(uint8_t kind,
                               uint64_t hash,
                               std::string title,
                               std::string body,
                               const AntiBetaNormalizer& norm) {
        const auto feats = norm.extractFeatures(title, body);
        std::array<float, kEmbedDim> vec{};
        encodeNormalizedFloat(feats.features, vec.data());
        std::array<int8_t, kEmbedDim> qVec{};
        float sc = 1.0f;
        quantize128Int8(vec.data(), qVec.data(), sc);

        for (auto& ex : extraDocs_) {
            if (ex.contentHash == hash || (!title.empty() && ex.title == title)) {
                ex.kind = kind;
                ex.title = std::move(title);
                ex.body = std::move(body);
                ex.qEmb = qVec;
                ex.scale = sc;
                return;
            }
        }
        ExtraLearnedEntry entry;
        entry.kind = kind;
        entry.contentHash = hash;
        entry.title = std::move(title);
        entry.body = std::move(body);
        entry.qEmb = qVec;
        entry.scale = sc;
        extraDocs_.push_back(std::move(entry));
    }

    void refreshExtraDocAnchors(const AntiBetaNormalizer& norm) {
        for (auto& ex : extraDocs_) {
            const auto feats = norm.extractFeatures(ex.title, ex.body);
            std::array<float, kEmbedDim> vec{};
            encodeNormalizedFloat(feats.features, vec.data());
            quantize128Int8(vec.data(), ex.qEmb.data(), ex.scale);
        }
    }

    struct ScoredMatch {
        uint32_t docId = 0; // si isExtra == false, indice en .rctx; si isExtra == true, indice en extraDocs_
        bool isExtra = false;
        uint8_t kind = 0;
        float cosine = 0.0f;
    };

    struct ScanStats {
        std::vector<ScoredMatch> topK;
        float meanCosine = 0.0f;
        float stdCosine = 0.0f;
    };

    /**
     * Escaneo AVX2 INT8 sobre todas las anclas del cerebro .bin + entradas aprendidas incrementales.
     * Retorna Top-K junto con estadisticas globales de fondo (mean/std) para calibrar abstencion NO_COBERTURA.
     */
    ScanStats scoreAllAnchorsAvx2(const float* qVecNorm, size_t topKCount = 16) const {
        ScanStats stats;
        std::array<int8_t, kEmbedDim> qInt8{};
        float qScale = 1.0f;
        quantize128Int8(qVecNorm, qInt8.data(), qScale);

        std::vector<ScoredMatch> heap;
        heap.reserve(topKCount + 1);
        auto pushMatch = [&](const ScoredMatch& m) {
            if (heap.size() < topKCount) {
                heap.push_back(m);
                if (heap.size() == topKCount) {
                    std::make_heap(heap.begin(), heap.end(),
                                   [](const ScoredMatch& a, const ScoredMatch& b) { return a.cosine > b.cosine; });
                }
            } else if (m.cosine > heap.front().cosine) {
                std::pop_heap(heap.begin(), heap.end(),
                              [](const ScoredMatch& a, const ScoredMatch& b) { return a.cosine > b.cosine; });
                heap.back() = m;
                std::push_heap(heap.begin(), heap.end(),
                               [](const ScoredMatch& a, const ScoredMatch& b) { return a.cosine > b.cosine; });
            }
        };

        double sum = 0.0;
        double sumSq = 0.0;
        size_t counted = 0;

        for (uint32_t d = 0; d < numDocs_; ++d) {
            const int32_t rawDot = dot128_int8_avx2(qInt8.data(), docEmb_.data() + static_cast<size_t>(d) * kEmbedDim);
            const float cos = static_cast<float>(rawDot) * qScale * docScales_[d];
            pushMatch({d, false, docKinds_[d], cos});
            if ((d & 31u) == 0u) {
                sum += cos;
                sumSq += static_cast<double>(cos) * cos;
                ++counted;
            }
        }

        for (uint32_t e = 0; e < static_cast<uint32_t>(extraDocs_.size()); ++e) {
            const auto& ex = extraDocs_[e];
            const int32_t rawDot = dot128_int8_avx2(qInt8.data(), ex.qEmb.data());
            const float cos = static_cast<float>(rawDot) * qScale * ex.scale;
            pushMatch({e, true, ex.kind, cos});
            sum += cos;
            sumSq += static_cast<double>(cos) * cos;
            ++counted;
        }

        if (counted > 0) {
            const double mean = sum / static_cast<double>(counted);
            const double var = std::max(0.0, (sumSq / static_cast<double>(counted)) - mean * mean);
            stats.meanCosine = static_cast<float>(mean);
            stats.stdCosine = static_cast<float>(std::sqrt(var));
        }

        std::sort(heap.begin(), heap.end(),
                  [](const ScoredMatch& a, const ScoredMatch& b) { return a.cosine > b.cosine; });
        stats.topK = std::move(heap);
        return stats;
    }

    float scoreSingleDocAvx2(uint32_t docId, const float* qVecNorm) const noexcept {
        if (docId >= numDocs_) return 0.0f;
        std::array<int8_t, kEmbedDim> qInt8{};
        float qScale = 1.0f;
        quantize128Int8(qVecNorm, qInt8.data(), qScale);
        const int32_t rawDot = dot128_int8_avx2(qInt8.data(), docEmb_.data() + static_cast<size_t>(docId) * kEmbedDim);
        return static_cast<float>(rawDot) * qScale * docScales_[docId];
    }

    bool saveRvnb(const fs::path& outPath,
                  uint32_t epochsTrained,
                  float finalLoss,
                  uint64_t rctxDocCountCheck,
                  uint64_t learnedCount) const {
        fs::create_directories(outPath.parent_path());
        fs::path tmpPath = outPath;
        tmpPath += L".tmp";

        {
            std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
            if (!ofs) return false;

            RvnbHeader hdr{};
            std::memcpy(hdr.magic, kRvnbMagic.data(), 4);
            hdr.version = kRvnbVersion;
            hdr.vocabDim = kVocabDim;
            hdr.embedDim = kEmbedDim;
            hdr.numDocs = numDocs_;
            hdr.numExtraDocs = static_cast<uint32_t>(extraDocs_.size());
            hdr.epochsTrained = epochsTrained;
            hdr.finalLoss = finalLoss;
            hdr.rctxDocCountCheck = rctxDocCountCheck;
            hdr.learnedCount = learnedCount;

            ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
            ofs.write(reinterpret_cast<const char*>(embTable_.data()), embTable_.size() * sizeof(float));
            ofs.write(reinterpret_cast<const char*>(W1_.data()), W1_.size() * sizeof(float));
            ofs.write(reinterpret_cast<const char*>(b1_.data()), b1_.size() * sizeof(float));
            if (numDocs_ > 0) {
                ofs.write(reinterpret_cast<const char*>(docEmb_.data()), docEmb_.size() * sizeof(int8_t));
                ofs.write(reinterpret_cast<const char*>(docScales_.data()), docScales_.size() * sizeof(float));
                ofs.write(reinterpret_cast<const char*>(docKinds_.data()), docKinds_.size() * sizeof(uint8_t));
            }
            for (const auto& ex : extraDocs_) {
                const uint32_t titleLen = static_cast<uint32_t>(ex.title.size());
                const uint32_t bodyLen = static_cast<uint32_t>(ex.body.size());
                ofs.write(reinterpret_cast<const char*>(&ex.kind), sizeof(ex.kind));
                ofs.write(reinterpret_cast<const char*>(&ex.contentHash), sizeof(ex.contentHash));
                ofs.write(reinterpret_cast<const char*>(&ex.scale), sizeof(ex.scale));
                ofs.write(reinterpret_cast<const char*>(ex.qEmb.data()), kEmbedDim);
                ofs.write(reinterpret_cast<const char*>(&titleLen), sizeof(titleLen));
                ofs.write(reinterpret_cast<const char*>(&bodyLen), sizeof(bodyLen));
                if (titleLen > 0) ofs.write(ex.title.data(), titleLen);
                if (bodyLen > 0) ofs.write(ex.body.data(), bodyLen);
            }
            ofs.flush();
            if (!ofs) return false;
        }

        std::error_code ec;
        fs::rename(tmpPath, outPath, ec);
        if (ec) {
            fs::remove(outPath, ec);
            ec.clear();
            fs::rename(tmpPath, outPath, ec);
        }
        return !ec;
    }

    bool loadRvnb(const fs::path& inPath) {
        std::ifstream ifs(inPath, std::ios::binary);
        if (!ifs) return false;

        RvnbHeader hdr{};
        ifs.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
        if (!ifs || std::memcmp(hdr.magic, kRvnbMagic.data(), 4) != 0) return false;
        if (hdr.version != kRvnbVersion || hdr.vocabDim != kVocabDim || hdr.embedDim != kEmbedDim) return false;

        header_ = hdr;
        numDocs_ = hdr.numDocs;
        embTable_.resize(static_cast<size_t>(kVocabDim) * kEmbedDim);
        W1_.resize(static_cast<size_t>(kEmbedDim) * kEmbedDim);
        b1_.resize(kEmbedDim);

        ifs.read(reinterpret_cast<char*>(embTable_.data()), embTable_.size() * sizeof(float));
        ifs.read(reinterpret_cast<char*>(W1_.data()), W1_.size() * sizeof(float));
        ifs.read(reinterpret_cast<char*>(b1_.data()), b1_.size() * sizeof(float));

        docEmb_.resize(static_cast<size_t>(numDocs_) * kEmbedDim);
        docScales_.resize(numDocs_);
        docKinds_.resize(numDocs_);
        if (numDocs_ > 0) {
            ifs.read(reinterpret_cast<char*>(docEmb_.data()), docEmb_.size() * sizeof(int8_t));
            ifs.read(reinterpret_cast<char*>(docScales_.data()), docScales_.size() * sizeof(float));
            ifs.read(reinterpret_cast<char*>(docKinds_.data()), docKinds_.size() * sizeof(uint8_t));
        }
        if (!ifs) return false;

        extraDocs_.clear();
        extraDocs_.reserve(hdr.numExtraDocs);
        for (uint32_t i = 0; i < hdr.numExtraDocs; ++i) {
            ExtraLearnedEntry ex;
            uint32_t titleLen = 0, bodyLen = 0;
            ifs.read(reinterpret_cast<char*>(&ex.kind), sizeof(ex.kind));
            ifs.read(reinterpret_cast<char*>(&ex.contentHash), sizeof(ex.contentHash));
            ifs.read(reinterpret_cast<char*>(&ex.scale), sizeof(ex.scale));
            ifs.read(reinterpret_cast<char*>(ex.qEmb.data()), kEmbedDim);
            ifs.read(reinterpret_cast<char*>(&titleLen), sizeof(titleLen));
            ifs.read(reinterpret_cast<char*>(&bodyLen), sizeof(bodyLen));
            if (!ifs || titleLen > 65536u || bodyLen > 1048576u) return false;
            ex.title.resize(titleLen);
            ex.body.resize(bodyLen);
            if (titleLen > 0) ifs.read(ex.title.data(), titleLen);
            if (bodyLen > 0) ifs.read(ex.body.data(), bodyLen);
            if (!ifs) return false;
            extraDocs_.push_back(std::move(ex));
        }

        loaded_ = true;
        return true;
    }

    bool isLoaded() const noexcept { return loaded_; }
    uint32_t numDocs() const noexcept { return numDocs_; }
    uint32_t numExtraDocs() const noexcept { return static_cast<uint32_t>(extraDocs_.size()); }
    const RvnbHeader& header() const noexcept { return header_; }
    const std::vector<ExtraLearnedEntry>& extraDocs() const noexcept { return extraDocs_; }
    const std::vector<float>& embTable() const noexcept { return embTable_; }

private:
    RvnbHeader header_{};
    uint32_t numDocs_ = 0;
    bool loaded_ = false;
    std::vector<float> embTable_;
    std::vector<float> W1_;
    std::vector<float> b1_;
    std::vector<float> velEmb_;
    std::vector<float> velW1_;
    std::vector<float> velB1_;
    std::vector<int8_t> docEmb_;
    std::vector<float> docScales_;
    std::vector<uint8_t> docKinds_;
    std::vector<ExtraLearnedEntry> extraDocs_;
};

} // namespace RavenNeural
