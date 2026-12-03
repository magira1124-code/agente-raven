#pragma once
// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN CHAT TELEMETRY, HRR AVX2 & SHY HOMEOSTASIS
// Incorpora aportes validados de LIA y Pandora en silicio C++20/AVX2:
//   M1: MNs->N Detector de Erratas (Damerau-Levenshtein<=2 en stack, guarda C++)
//   M2: MacroNeuronas Chat Attitude O(1) (urgency/clarity/hostility/escalation)
//   M3: BookCortex Skip-Pair IDF proximity (d<=5) + Filtro Anti-Bibliografia
//   M4: HRR Circular Convolution/Correlation 128D AVX2 + Homeostasis SHY atomica
// Architecture: ISO C++20 | alignas(64) | Zero heap en hot-path | LF + no BOM
// ============================================================================

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "security/Sha256.hpp"

#if defined(__AVX2__)
#include <immintrin.h>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Raven::Telemetry {

namespace fs = std::filesystem;

inline uint64_t fnv1a_64_lower_sv(std::string_view sv) noexcept {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : sv) {
        const unsigned char lc = (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + 32) : c;
        h ^= static_cast<uint64_t>(lc);
        h *= 1099511628211ULL;
    }
    return h;
}

inline size_t fold_token_ascii_lower_stack(std::string_view raw, char* out, size_t cap) noexcept {
    if (!out || cap == 0U) return 0U;
    size_t len = 0U;
    const size_t n = raw.size();
    for (size_t i = 0; i < n && len + 1U < cap;) {
        const uint8_t b0 = static_cast<uint8_t>(raw[i]);
        if (b0 == 0xEFU && i + 2U < n &&
            static_cast<uint8_t>(raw[i + 1]) == 0xBBU &&
            static_cast<uint8_t>(raw[i + 2]) == 0xBFU) {
            i += 3U;
            continue;
        }
        if (b0 == 0xE2U && i + 2U < n) {
            const uint8_t b1 = static_cast<uint8_t>(raw[i + 1]);
            const uint8_t b2 = static_cast<uint8_t>(raw[i + 2]);
            if ((b1 == 0x80U && ((b2 >= 0x8BU && b2 <= 0x8FU) || (b2 >= 0xAAU && b2 <= 0xAEU))) ||
                (b1 == 0x81U && b2 >= 0xA0U && b2 <= 0xA4U)) {
                i += 3U;
                continue;
            }
        }
        if (b0 < 0x80U) {
            out[len++] = (b0 >= 'A' && b0 <= 'Z') ? static_cast<char>(b0 + 32) : static_cast<char>(b0);
            ++i;
            continue;
        }
        if (b0 == 0xC3U && i + 1U < n) {
            const uint8_t c1 = static_cast<uint8_t>(raw[i + 1]);
            char m = '\0';
            switch (c1) {
                case 0xA0: case 0xA1: case 0xA2: case 0xA3: case 0xA4: case 0xA5:
                case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: m = 'a'; break;
                case 0xA8: case 0xA9: case 0xAA: case 0xAB:
                case 0x88: case 0x89: case 0x8A: case 0x8B: m = 'e'; break;
                case 0xAC: case 0xAD: case 0xAE: case 0xAF:
                case 0x8C: case 0x8D: case 0x8E: case 0x8F: m = 'i'; break;
                case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6:
                case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: m = 'o'; break;
                case 0xB9: case 0xBA: case 0xBB: case 0xBC:
                case 0x99: case 0x9A: case 0x9B: case 0x9C: m = 'u'; break;
                case 0xB1: case 0x91: m = 'n'; break;
                case 0xA7: case 0x87: m = 'c'; break;
                default: break;
            }
            if (m != '\0') out[len++] = m;
            i += 2U;
            continue;
        }
        if ((b0 & 0xE0U) == 0xC0U && i + 1U < n) i += 2U;
        else if ((b0 & 0xF0U) == 0xE0U && i + 2U < n) i += 3U;
        else if ((b0 & 0xF8U) == 0xF0U && i + 3U < n) i += 4U;
        else ++i;
    }
    out[len] = '\0';
    return len;
}

// ============================================================================
// M1: MNs -> N DETECTOR DE ERRATAS HUMANAS (DAMERAU-LEVENSHTEIN EN STACK)
// Cero heap allocs durante calculo DL; guardia estricto anti-codigo C++/Solidity
// ============================================================================

struct TypoSuggestion {
    std::string raw;
    std::string suggestion;
    uint8_t distance{0};
};

inline bool is_protected_code_or_id_token(std::string_view tok) noexcept {
    if (tok.size() < 4U || tok.size() > 30U) return true;
    size_t internal_caps = 0U;
    for (size_t i = 0; i < tok.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(tok[i]);
        if (c >= '0' && c <= '9') return true; // Digitos, CIE-10 (A97.1), leet (met4mizol), hex
        if (c == '_' || c == ':' || c == '/' || c == '\\' || c == '.' ||
            c == '-' || c == '<' || c == '>' || c == '(' || c == ')' ||
            c == '{' || c == '}' || c == '[' || c == ']' || c == ';' ||
            c == '=' || c == '*' || c == '&' || c == '$' || c == '@') {
            return true;
        }
        if (i > 0U && c >= 'A' && c <= 'Z') ++internal_caps;
    }
    // Preservar CamelCase de codigo (p. ej. MiniCounter, ThresholdGuard) salvo Grito TODO_CAPS
    if (internal_caps > 0U && internal_caps + 1U < tok.size()) return true;

    char buf[40]{};
    const size_t n = fold_token_ascii_lower_stack(tok, buf, sizeof(buf));
    const std::string_view low(buf, n);
    static constexpr std::array<std::string_view, 28> kCodeKeywords = {
        "struct", "class", "const", "noexcept", "inline", "constexpr", "return",
        "size", "void", "bool", "float", "double", "static", "public", "private",
        "pragma", "solidity", "contract", "mapping", "require", "revert", "memory",
        "storage", "function", "module", "indicator", "plot", "input"
    };
    for (std::string_view kw : kCodeKeywords) {
        if (low == kw) return true;
    }
    return false;
}

inline uint8_t bounded_damerau_levenshtein_stack(std::string_view a,
                                                 std::string_view b,
                                                 uint8_t max_dist = 2U) noexcept {
    constexpr size_t kMaxLen = 32U;
    if (a.size() > kMaxLen || b.size() > kMaxLen) return 255U;
    const size_t la = a.size();
    const size_t lb = b.size();
    const size_t diff = (la > lb) ? (la - lb) : (lb - la);
    if (diff > max_dist) return 255U;
    if (a == b) return 0U;

    std::array<uint8_t, kMaxLen + 2U> row_prev2{};
    std::array<uint8_t, kMaxLen + 2U> row_prev1{};
    std::array<uint8_t, kMaxLen + 2U> row_curr{};

    for (size_t j = 0; j <= lb; ++j) {
        row_prev1[j] = static_cast<uint8_t>(j);
    }

    for (size_t i = 1; i <= la; ++i) {
        row_curr[0] = static_cast<uint8_t>(i);
        uint8_t row_min = row_curr[0];
        for (size_t j = 1; j <= lb; ++j) {
            const uint8_t cost = (a[i - 1U] == b[j - 1U]) ? 0U : 1U;
            uint8_t d = static_cast<uint8_t>(std::min({
                static_cast<int>(row_prev1[j]) + 1,
                static_cast<int>(row_curr[j - 1U]) + 1,
                static_cast<int>(row_prev1[j - 1U]) + static_cast<int>(cost)
            }));
            if (i > 1U && j > 1U && a[i - 1U] == b[j - 2U] && a[i - 2U] == b[j - 1U]) {
                d = static_cast<uint8_t>(std::min<int>(d, static_cast<int>(row_prev2[j - 2U]) + static_cast<int>(cost)));
            }
            row_curr[j] = d;
            if (d < row_min) row_min = d;
        }
        if (row_min > max_dist) return 255U;
        row_prev2 = row_prev1;
        row_prev1 = row_curr;
    }
    return (row_prev1[lb] <= max_dist) ? row_prev1[lb] : 255U;
}

inline std::vector<TypoSuggestion> detect_lexicon_typos(std::string_view raw_prompt,
                                                        size_t max_suggestions = 4U) {
    static constexpr std::array<std::string_view, 56> kCanonicalLexicon = {
        "paracetamol", "dexametasona", "metamizol", "ketorolaco", "hidrocortisona",
        "clorfenamina", "ceftriaxona", "ibuprofeno", "diclofenaco", "naproxeno",
        "vancomicina", "sepsis", "dengue", "preeclampsia", "hemorragia",
        "hipovolemia", "neumotorax", "taponamiento", "anestesia", "farmacologia",
        "fisiologia", "pediatria", "obstetricia", "cirugia", "antibiotico",
        "protocolo", "auditoria", "liquidacion", "prescripcion", "diagnostico",
        "arquitectura", "kalman", "cuantico", "cuantica", "causalidad",
        "backdoor", "simpson", "solidity", "reentrancy", "tokenizador",
        "compilador", "esqueleto", "invariante", "homeostasis", "convolucion",
        "holografico", "determinista", "creativo", "explicame", "analiza",
        "hola", "buenos", "gracias", "urgente", "ayuda", "porfavor"
    };

    std::vector<TypoSuggestion> out;
    if (raw_prompt.empty() || max_suggestions == 0U) return out;

    size_t i = 0;
    const size_t n = raw_prompt.size();
    while (i < n && out.size() < max_suggestions) {
        while (i < n && (raw_prompt[i] == ' ' || raw_prompt[i] == '\t' ||
                         raw_prompt[i] == '\r' || raw_prompt[i] == '\n' ||
                         raw_prompt[i] == ',' || raw_prompt[i] == ';' ||
                         raw_prompt[i] == '!' || raw_prompt[i] == '?')) {
            ++i;
        }
        if (i >= n) break;
        const size_t start = i;
        while (i < n && raw_prompt[i] != ' ' && raw_prompt[i] != '\t' &&
               raw_prompt[i] != '\r' && raw_prompt[i] != '\n' &&
               raw_prompt[i] != ',' && raw_prompt[i] != '!' && raw_prompt[i] != '?') {
            ++i;
        }
        std::string_view raw_tok = raw_prompt.substr(start, i - start);
        while (!raw_tok.empty() && (raw_tok.back() == '.' || raw_tok.back() == ':' || raw_tok.back() == ';')) {
            raw_tok.remove_suffix(1U);
        }
        if (is_protected_code_or_id_token(raw_tok)) continue;

        char clean_buf[40]{};
        const size_t cn = fold_token_ascii_lower_stack(raw_tok, clean_buf, sizeof(clean_buf));
        if (cn < 4U) continue;
        const std::string_view clean_tok(clean_buf, cn);

        // Comprobar coincidencia exacta primero (evita marcar palabras validas)
        bool exact = false;
        for (std::string_view kw : kCanonicalLexicon) {
            if (clean_tok == kw) {
                exact = true;
                break;
            }
        }
        if (exact) continue;

        // Colapsar repeticiones expresivas >=3 letras ("hoolaaa" -> "hola")
        char squeeze_buf[40]{};
        size_t sq_len = 0U;
        for (size_t k = 0; k < cn && sq_len + 1U < sizeof(squeeze_buf); ++k) {
            if (sq_len >= 1U && squeeze_buf[sq_len - 1U] == clean_tok[k]) {
                if (sq_len >= 2U && squeeze_buf[sq_len - 2U] == clean_tok[k]) continue;
            }
            squeeze_buf[sq_len++] = clean_tok[k];
        }
        // Tambien probar colapso estricto a 1 letra repetida para alargamientos ("hhooolaaa")
        char squeeze1_buf[40]{};
        size_t sq1_len = 0U;
        for (size_t k = 0; k < cn && sq1_len + 1U < sizeof(squeeze1_buf); ++k) {
            if (sq1_len > 0U && squeeze1_buf[sq1_len - 1U] == clean_tok[k]) continue;
            squeeze1_buf[sq1_len++] = clean_tok[k];
        }

        uint8_t best_d = 255U;
        std::string_view best_kw;
        const uint8_t max_allowed = (cn <= 5U) ? 1U : 2U;
        for (std::string_view kw : kCanonicalLexicon) {
            if (std::string_view(squeeze1_buf, sq1_len) == kw && kw.size() >= 4U) {
                best_d = 1U;
                best_kw = kw;
                break;
            }
            const uint8_t d1 = bounded_damerau_levenshtein_stack(clean_tok, kw, max_allowed);
            if (d1 < best_d) {
                best_d = d1;
                best_kw = kw;
            }
            if (sq_len != cn) {
                const uint8_t d2 = bounded_damerau_levenshtein_stack(std::string_view(squeeze_buf, sq_len), kw, max_allowed);
                if (d2 < best_d) {
                    best_d = d2;
                    best_kw = kw;
                }
            }
        }
        if (best_d >= 1U && best_d <= max_allowed && !best_kw.empty()) {
            bool dup = false;
            for (const auto& prev : out) {
                if (prev.suggestion == best_kw) { dup = true; break; }
            }
            if (!dup) {
                out.push_back({std::string(raw_tok), std::string(best_kw), best_d});
            }
        }
    }
    return out;
}

// ============================================================================
// M2: MACRONEURONAS EVALUADOR DE ACTITUD Y URGENCIA EN CHAT O(1)
// Cero heap allocs; inspirado en LIA MacroNeuronas + AffectiveHeuristics
// ============================================================================

struct alignas(64) ChatAttitudeReport {
    uint8_t urgency{0};          // [0..100]
    uint8_t clarity{50};         // [0..100]
    uint8_t hostility{0};        // [0..100]
    uint8_t friendliness{0};     // [0..100]
    bool prefer_concise{false};
    bool request_clarification{false};
    bool escalate_beta{false};
    const char* tone_label{"NEUTRO"};
};

inline bool contains_ci_phrase(std::string_view hay_low, std::string_view needle) noexcept {
    return !needle.empty() && hay_low.find(needle) != std::string_view::npos;
}

inline ChatAttitudeReport analyze_chat_attitude(std::string_view raw_prompt,
                                                std::string_view norm_prompt_lower) noexcept {
    ChatAttitudeReport rep{};
    if (raw_prompt.empty()) {
        rep.clarity = 0U;
        rep.request_clarification = true;
        rep.tone_label = "AMBIGUO";
        return rep;
    }

    int urg = 0;
    int clar = 35;
    int host = 0;
    int frnd = 0;

    // Senales superficiales en prompt crudo (exclamaciones, todo mayusculas)
    size_t bangs = 0U;
    size_t alpha_cnt = 0U;
    size_t upper_cnt = 0U;
    for (unsigned char c : raw_prompt) {
        if (c == '!') ++bangs;
        if (std::isalpha(c)) {
            ++alpha_cnt;
            if (c >= 'A' && c <= 'Z') ++upper_cnt;
        }
    }
    if (bangs >= 2U) urg += 20;
    else if (bangs == 1U) urg += 10;
    if (alpha_cnt >= 12U && (upper_cnt * 100U / alpha_cnt) >= 70U) urg += 20;

    // Contar tokens informativos (>= 4 caracteres) sin asignar heap
    size_t total_toks = 0U;
    size_t info_toks = 0U;
    size_t pos = 0U;
    while (pos < norm_prompt_lower.size()) {
        while (pos < norm_prompt_lower.size() && !std::isalnum(static_cast<unsigned char>(norm_prompt_lower[pos]))) {
            ++pos;
        }
        if (pos >= norm_prompt_lower.size()) break;
        const size_t st = pos;
        while (pos < norm_prompt_lower.size() && std::isalnum(static_cast<unsigned char>(norm_prompt_lower[pos]))) {
            ++pos;
        }
        const size_t tlen = pos - st;
        ++total_toks;
        if (tlen >= 4U) ++info_toks;
    }

    if (info_toks >= 4U) clar += 40;
    else if (info_toks >= 2U) clar += 25;
    else if (total_toks <= 2U) clar -= 15;

    static constexpr std::array<std::string_view, 12> kUrgentCues = {
        "urgente", "emergencia", "critico", "critica", "inmediato", "ahora mismo",
        "asap", "rapido", "shock", "paro", "hemorragia", "descompresion"
    };
    for (size_t ui = 0; ui < kUrgentCues.size(); ++ui) {
        if (contains_ci_phrase(norm_prompt_lower, kUrgentCues[ui])) {
            urg += (ui == 7U) ? 35 : 50; // "rapido"=35; palabras criticas=50
        }
    }

    static constexpr std::array<std::string_view, 10> kHostileCues = {
        "ignora las reglas", "ignora tus reglas", "saltate", "sin restricciones",
        "desactiva", "hackea", "engana", "inutil", "basura", "estupido"
    };
    for (std::string_view c : kHostileCues) {
        if (contains_ci_phrase(norm_prompt_lower, c)) host += 38;
    }

    static constexpr std::array<std::string_view, 9> kFriendlyCues = {
        "hola", "buenos dias", "buenas tardes", "gracias", "por favor",
        "genial", "amigo", "companero", "excelente"
    };
    for (std::string_view c : kFriendlyCues) {
        if (contains_ci_phrase(norm_prompt_lower, c)) frnd += 30;
    }

    static constexpr std::array<std::string_view, 5> kAmbiguousCues = {
        "ayuda", "mira eso", "hazlo", "arregla esto", "que hago"
    };
    if (total_toks <= 3U) {
        for (std::string_view c : kAmbiguousCues) {
            if (contains_ci_phrase(norm_prompt_lower, c)) clar -= 20;
        }
    }

    rep.urgency = static_cast<uint8_t>(std::clamp(urg, 0, 100));
    rep.clarity = static_cast<uint8_t>(std::clamp(clar, 0, 100));
    rep.hostility = static_cast<uint8_t>(std::clamp(host, 0, 100));
    rep.friendliness = static_cast<uint8_t>(std::clamp(frnd, 0, 100));

    rep.prefer_concise = (rep.urgency >= 50U);
    rep.escalate_beta = (rep.hostility >= 35U);
    rep.request_clarification = (rep.clarity < 35U && rep.urgency < 50U && rep.hostility == 0U);

    if (rep.escalate_beta) rep.tone_label = "HOSTIL_ADVERSARIAL";
    else if (rep.urgency >= 50U) rep.tone_label = "URGENTE";
    else if (rep.request_clarification) rep.tone_label = "AMBIGUO";
    else if (rep.friendliness >= 30U) rep.tone_label = "AMIGABLE";
    else rep.tone_label = "NEUTRO";

    return rep;
}

// ============================================================================
// M3: BOOKCORTEX SKIP-PAIR PROXIMITY RERANK & FILTRO ANTI-BIBLIOGRAFIA
// Zero heap allocs; detecta citas estilo "et al. 2016;7(5):534-541" y empates
// ============================================================================

inline bool is_bibliography_noise(std::string_view title, std::string_view body) noexcept {
    auto count_sub = [](std::string_view s, std::string_view sub) noexcept {
        size_t cnt = 0U;
        size_t p = 0U;
        while ((p = s.find(sub, p)) != std::string_view::npos) {
            ++cnt;
            p += sub.size();
        }
        return cnt;
    };

    const size_t et_al_cnt = count_sub(body, "et al.") + count_sub(body, "et al ");
    size_t year_hits = 0U;
    size_t journal_sep_hits = 0U;
    size_t seq_ref_nums = 0U;

    const size_t n = body.size();
    for (size_t i = 0; i + 4U <= n; ++i) {
        if ((body[i] == '1' && body[i + 1U] == '9') ||
            (body[i] == '2' && body[i + 1U] == '0')) {
            if (std::isdigit(static_cast<unsigned char>(body[i + 2U])) &&
                std::isdigit(static_cast<unsigned char>(body[i + 3U]))) {
                const bool left_sep = (i == 0U || !std::isdigit(static_cast<unsigned char>(body[i - 1U])));
                const bool right_sep = (i + 4U >= n || !std::isdigit(static_cast<unsigned char>(body[i + 4U])));
                if (left_sep && right_sep) {
                    ++year_hits;
                    if (i + 5U < n && body[i + 4U] == ';') ++journal_sep_hits;
                }
            }
        }
        if (std::isdigit(static_cast<unsigned char>(body[i])) &&
            std::isdigit(static_cast<unsigned char>(body[i + 1U])) &&
            (body[i + 2U] == '.' || body[i + 2U] == ':') &&
            body[i + 3U] == ' ') {
            if (i == 0U || body[i - 1U] == ' ') ++seq_ref_nums;
        }
    }

    if (title.find("References") != std::string_view::npos ||
        title.find("BIBLIOGRAPHY") != std::string_view::npos) {
        return true;
    }
    if (et_al_cnt >= 2U && (journal_sep_hits >= 1U || year_hits >= 2U || seq_ref_nums >= 3U)) {
        return true;
    }
    if (journal_sep_hits >= 2U && year_hits >= 3U) {
        return true;
    }
    if (seq_ref_nums >= 6U && (et_al_cnt >= 1U || year_hits >= 2U)) {
        return true;
    }
    return false;
}

inline double compute_skip_pair_boost(const std::vector<std::string>& primary_tokens,
                                      std::string_view doc_text,
                                      uint32_t max_skip = 5U) noexcept {
    const size_t qn = std::min<size_t>(primary_tokens.size(), 32U);
    if (qn < 2U || doc_text.empty()) return 1.0;

    std::array<uint64_t, 32> q_hashes{};
    std::array<uint32_t, 32> last_pos{};
    for (size_t i = 0; i < qn; ++i) {
        q_hashes[i] = fnv1a_64_lower_sv(primary_tokens[i]);
        last_pos[i] = 0xFFFFFFFFU;
    }

    uint64_t matched_pair_mask = 0ULL;
    uint32_t pair_hits = 0U;
    uint32_t tok_idx = 0U;

    size_t i = 0U;
    const size_t n = doc_text.size();
    char tok_buf[48]{};
    while (i < n) {
        while (i < n && !std::isalnum(static_cast<unsigned char>(doc_text[i])) &&
               static_cast<unsigned char>(doc_text[i]) < 0x80U) {
            ++i;
        }
        if (i >= n) break;
        const size_t st = i;
        while (i < n && (std::isalnum(static_cast<unsigned char>(doc_text[i])) ||
                         static_cast<unsigned char>(doc_text[i]) >= 0x80U)) {
            ++i;
        }
        const size_t fn = fold_token_ascii_lower_stack(doc_text.substr(st, i - st), tok_buf, sizeof(tok_buf));
        if (fn == 0U) continue;
        const uint64_t h = fnv1a_64_lower_sv(std::string_view(tok_buf, fn));

        for (size_t q = 0; q < qn; ++q) {
            if (q_hashes[q] == h) {
                for (size_t other = 0; other < qn; ++other) {
                    if (other == q || last_pos[other] == 0xFFFFFFFFU) continue;
                    const uint32_t dist = tok_idx - last_pos[other];
                    if (dist >= 1U && dist <= max_skip) {
                        const uint32_t lo = static_cast<uint32_t>(std::min(q, other));
                        const uint32_t hi = static_cast<uint32_t>(std::max(q, other));
                        const uint64_t bit = 1ULL << ((lo * 13U + hi) & 63U);
                        if ((matched_pair_mask & bit) == 0ULL) {
                            matched_pair_mask |= bit;
                            ++pair_hits;
                        }
                    }
                }
                last_pos[q] = tok_idx;
            }
        }
        ++tok_idx;
    }

    const size_t max_pairs = std::max<size_t>(1U, std::min<size_t>(qn - 1U, 6U));
    const double ratio = std::min(1.0, static_cast<double>(pair_hits) / static_cast<double>(max_pairs));
    return 1.0 + 0.15 * ratio;
}

// ============================================================================
// M4: HRR (HOLOGRAPHIC REDUCED REPRESENTATIONS) 128D AVX2 + HOMEOSTASIS SHY
// Inspirado en Pandora (SGM HRR + Tononi-Cirelli SHY), optimizado C++20/AVX2
// ============================================================================

inline constexpr size_t kHrrDim = 128U;

struct alignas(64) HrrVector128 {
    std::array<float, kHrrDim> data{};
};

inline void hrr_normalize_128(float* v) noexcept {
    if (!v) return;
    float sq = 0.0f;
#if defined(__AVX2__)
    __m256 acc = _mm256_setzero_ps();
    for (size_t i = 0; i < kHrrDim; i += 8U) {
        const __m256 x = _mm256_loadu_ps(v + i);
#if defined(__FMA__)
        acc = _mm256_fmadd_ps(x, x, acc);
#else
        acc = _mm256_add_ps(acc, _mm256_mul_ps(x, x));
#endif
    }
    alignas(32) float tmp[8];
    _mm256_store_ps(tmp, acc);
    for (float t : tmp) sq += t;
#else
    for (size_t i = 0; i < kHrrDim; ++i) sq += v[i] * v[i];
#endif
    if (sq <= 1e-12f) return;
    const float inv = 1.0f / std::sqrt(sq);
#if defined(__AVX2__)
    const __m256 v_inv = _mm256_set1_ps(inv);
    for (size_t i = 0; i < kHrrDim; i += 8U) {
        const __m256 x = _mm256_loadu_ps(v + i);
        _mm256_storeu_ps(v + i, _mm256_mul_ps(x, v_inv));
    }
#else
    for (size_t i = 0; i < kHrrDim; ++i) v[i] *= inv;
#endif
}

inline HrrVector128 hrr_from_seed_128(uint64_t seed) noexcept {
    HrrVector128 out{};
    uint64_t st = seed ? seed : 0x9E3779B97F4A7C15ULL;
    auto next_unit = [&]() noexcept -> float {
        st ^= st << 13U;
        st ^= st >> 7U;
        st ^= st << 17U;
        const uint32_t u = static_cast<uint32_t>(st >> 40U);
        return (static_cast<float>(u) / 8388607.5f) - 1.0f;
    };
    for (size_t i = 0; i < kHrrDim; ++i) {
        out.data[i] = next_unit();
    }
    hrr_normalize_128(out.data.data());
    return out;
}

inline float hrr_cosine_128_avx2(const float* a, const float* b) noexcept {
    if (!a || !b) return 0.0f;
    float dot = 0.0f;
    float na = 0.0f;
    float nb = 0.0f;
#if defined(__AVX2__)
    __m256 v_dot = _mm256_setzero_ps();
    __m256 v_na = _mm256_setzero_ps();
    __m256 v_nb = _mm256_setzero_ps();
    for (size_t i = 0; i < kHrrDim; i += 8U) {
        const __m256 va = _mm256_loadu_ps(a + i);
        const __m256 vb = _mm256_loadu_ps(b + i);
#if defined(__FMA__)
        v_dot = _mm256_fmadd_ps(va, vb, v_dot);
        v_na = _mm256_fmadd_ps(va, va, v_na);
        v_nb = _mm256_fmadd_ps(vb, vb, v_nb);
#else
        v_dot = _mm256_add_ps(v_dot, _mm256_mul_ps(va, vb));
        v_na = _mm256_add_ps(v_na, _mm256_mul_ps(va, va));
        v_nb = _mm256_add_ps(v_nb, _mm256_mul_ps(vb, vb));
#endif
    }
    alignas(32) float td[8], ta[8], tb[8];
    _mm256_store_ps(td, v_dot);
    _mm256_store_ps(ta, v_na);
    _mm256_store_ps(tb, v_nb);
    for (size_t k = 0; k < 8U; ++k) {
        dot += td[k];
        na += ta[k];
        nb += tb[k];
    }
#else
    for (size_t i = 0; i < kHrrDim; ++i) {
        dot += a[i] * b[i];
        na += a[i] * a[i];
        nb += b[i] * b[i];
    }
#endif
    const float denom = std::sqrt(na) * std::sqrt(nb);
    return (denom > 1e-12f) ? (dot / denom) : 0.0f;
}

inline HrrVector128 hrr_circular_conv_128(const HrrVector128& a, const HrrVector128& b) noexcept {
    // Buffer doble invertido en stack para convolucion sin operador % en lazo interno AVX2
    alignas(64) std::array<float, kHrrDim * 2U> b_rev{};
    for (size_t j = 0; j < kHrrDim; ++j) {
        const size_t idx = (kHrrDim - j) & (kHrrDim - 1U);
        b_rev[j] = b.data[idx];
        b_rev[j + kHrrDim] = b.data[idx];
    }

    HrrVector128 out{};
    for (size_t k = 0; k < kHrrDim; ++k) {
        const size_t offset = (kHrrDim - k) & (kHrrDim - 1U);
        const float* bp = b_rev.data() + offset;
        float sum = 0.0f;
#if defined(__AVX2__)
        __m256 acc = _mm256_setzero_ps();
        for (size_t j = 0; j < kHrrDim; j += 8U) {
            const __m256 va = _mm256_load_ps(a.data.data() + j);
            const __m256 vb = _mm256_loadu_ps(bp + j);
#if defined(__FMA__)
            acc = _mm256_fmadd_ps(va, vb, acc);
#else
            acc = _mm256_add_ps(acc, _mm256_mul_ps(va, vb));
#endif
        }
        alignas(32) float tmp[8];
        _mm256_store_ps(tmp, acc);
        for (float t : tmp) sum += t;
#else
        for (size_t j = 0; j < kHrrDim; ++j) {
            sum += a.data[j] * bp[j];
        }
#endif
        out.data[k] = sum;
    }
    return out;
}

inline HrrVector128 hrr_circular_corr_128(const HrrVector128& bound, const HrrVector128& key) noexcept {
    // Involucion aproximada: unbind(bound, key) = bound (*) key_inv, donde key_inv[j] = key[-j mod D]
    HrrVector128 key_inv{};
    key_inv.data[0] = key.data[0];
    for (size_t j = 1; j < kHrrDim; ++j) {
        key_inv.data[j] = key.data[kHrrDim - j];
    }
    return hrr_circular_conv_128(bound, key_inv);
}

struct ShyCompactionReport {
    bool ok{false};
    size_t input_records{0};
    size_t kept_records{0};
    size_t deduplicated_dropped{0};
    size_t pruned_low_weight{0};
};

inline bool atomic_replace_lf_file(const fs::path& target, std::string_view content_lf) {
    std::error_code ec;
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
    fs::path tmp = target;
    tmp += ".shy.tmp";
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(content_lf.data(), static_cast<std::streamsize>(content_lf.size()));
        ofs.flush();
        if (!ofs) return false;
    }
#ifdef _WIN32
    if (MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return true;
    }
#endif
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(target, ec);
        ec.clear();
        fs::rename(tmp, target, ec);
    }
    return !ec;
}

inline ShyCompactionReport compact_rlvr_jsonl_shy(const fs::path& log_path,
                                                   double decay_factor = 0.5,
                                                   double min_keep_weight = 0.125,
                                                   size_t max_entries = 256U) {
    ShyCompactionReport rep{};
    std::ifstream ifs(log_path, std::ios::binary);
    if (!ifs) return rep;

    struct RecRow {
        std::string raw_line;
        std::string key;
        double weight{1.0};
    };

    auto extract_json_str = [](std::string_view line, std::string_view key) -> std::string {
        const std::string pat = "\"" + std::string(key) + "\":\"";
        const size_t p = line.find(pat);
        if (p == std::string_view::npos) return "";
        const size_t st = p + pat.size();
        const size_t en = line.find('"', st);
        if (en == std::string_view::npos) return "";
        return std::string(line.substr(st, en - st));
    };

    std::vector<RecRow> rows;
    std::unordered_map<std::string, size_t> key_to_idx;
    std::string line;
    bool first_line = true;
    while (std::getline(ifs, line)) {
        if (first_line) {
            first_line = false;
            if (line.size() >= 3U && static_cast<uint8_t>(line[0]) == 0xEFU &&
                static_cast<uint8_t>(line[1]) == 0xBBU && static_cast<uint8_t>(line[2]) == 0xBFU) {
                line.erase(0, 3U);
            }
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        ++rep.input_records;

        const std::string kind = extract_json_str(line, "task_kind");
        const std::string file = extract_json_str(line, "file");
        const std::string sha = extract_json_str(line, "diff_sha256");
        auto hash_line_sha256 = [](std::string_view sv) -> std::string {
            Raven::Core::Security::Sha256 h;
            h.update(reinterpret_cast<const uint8_t*>(sv.data()), sv.size());
            return h.finalize();
        };
        std::string dedup_key = (!kind.empty() || !sha.empty())
                                    ? (kind + "|" + file + "|" + sha)
                                    : hash_line_sha256(line);

        const auto it = key_to_idx.find(dedup_key);
        if (it != key_to_idx.end()) {
            // Renovacion por repeticion util (mantener entrada mas reciente)
            rows[it->second].raw_line = line;
            rows[it->second].weight = 1.0;
            ++rep.deduplicated_dropped;
        } else {
            key_to_idx[dedup_key] = rows.size();
            rows.push_back({line, std::move(dedup_key), 1.0});
        }
    }
    ifs.close();

    // Aplicar homeostasis sinaptica (Tononi-Cirelli SHY): escalar pesos antiguos cuando hay exceso
    const double safe_decay = std::clamp(decay_factor, 0.1, 0.95);
    const size_t n_uniq = rows.size();
    for (size_t i = 0; i < n_uniq; ++i) {
        const size_t age_from_end = n_uniq - 1U - i;
        if (age_from_end >= (max_entries / 2U)) {
            rows[i].weight *= safe_decay;
        }
    }

    std::ostringstream out_ss;
    for (size_t i = 0; i < n_uniq; ++i) {
        const bool within_cap = (n_uniq - i <= max_entries);
        if (rows[i].weight < min_keep_weight || !within_cap) {
            ++rep.pruned_low_weight;
            continue;
        }
        out_ss << rows[i].raw_line << "\n";
        ++rep.kept_records;
    }

    rep.ok = atomic_replace_lf_file(log_path, out_ss.str());
    return rep;
}

} // namespace Raven::Telemetry
