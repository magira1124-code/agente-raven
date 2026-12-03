// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN GENERATIVE CORE (.RVLM BIN)
// Module: RavenGenerativeModel.hpp
// Specification: Motor Generativo Hibrido Vía A (AST/Intent) + Vía B (VMM .bin + OracleDecoder)
// Architecture: ISO C++20 Puro | Cero Dependencias | mmap + Arena Dinamica <= 50% RAM
// ============================================================================

#pragma once

#include "hardware/HardwareMemoryGovernor.hpp"
#include "raven_semantic_binary.hpp"
#include "cortex/RavenTransformerV3.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace Raven::Generative {

constexpr uint32_t RVLM_MAGIC   = 0x4D4C5652U; // 'R','V','L','M' Little-Endian
constexpr uint32_t RVNN_MAGIC   = 0x4E4E5652U; // 'R','V','N','N' Little-Endian (Via C Neural AVX2 Head)
constexpr uint32_t RVNN_V2_MAGIC = 0x324E5652U; // 'R','V','N','2' Little-Endian (Positional MLP AVX2 Head)
constexpr uint16_t RVLM_VERSION = 0x0100U;
constexpr uint16_t TOK_BYTE_END = 256U;
constexpr uint16_t TOK_EOS      = 256U;
constexpr uint16_t TOK_CUSTOM_START = 257U;
constexpr uint32_t RVNN_DIM     = 64U;
constexpr uint32_t RVNN_V2_E_DIM     = 64U;
constexpr uint32_t RVNN_V2_WIN_EXACT = 8U;
constexpr uint32_t RVNN_V2_IN_DIM    = 640U;
constexpr uint32_t RVNN_V2_H1_DIM    = 192U;
constexpr uint32_t RVNN_V2_H2_DIM    = 128U;

enum DomainId : uint8_t {
    DOM_GENERAL  = 0,
    DOM_CPP      = 1,
    DOM_SECURITY = 2,
    DOM_CLINICAL = 3
};

enum RvlmFlags : uint8_t {
    RVLM_FLAG_NONE          = 0x00,
    RVLM_FLAG_DOMAIN_COND   = 0x01,
    RVLM_FLAG_AST_PATTERNS  = 0x02,
    RVLM_FLAG_NEURAL_HEAD   = 0x04,
    RVLM_FLAG_KNESER_NEY    = 0x08
};

enum ConstraintMaskFlags : uint32_t {
    MASK_NONE            = 0x00,
    MASK_FORBID_RAW_HEAP = 0x01, // Bloquea tokens "new", "malloc", "free", "delete" en @core
    MASK_NO_AINE_DENGUE  = 0x02, // Bloquea tokens AINE en protocolos Dengue (R12)
    MASK_ENFORCE_SYNTAX  = 0x04  // Equilibrio de llaves { } ( ) [ ] antes de emitir <eos>
};

#pragma pack(push, 1)
struct RvlmHeader {
    uint32_t magic;            // 0x4D4C5652 ('RVLM')
    uint16_t version;          // 0x0100
    uint8_t  max_order;        // Orden maximo n-grama (ej. 5)
    uint8_t  flags;            // RvlmFlags
    uint32_t vocab_size;       // Total tokens en tabla (0..255 bytes, 256 EOS, 257+ subwords)
    uint32_t num_ast_patterns; // Bloques AST estructurales (Via A)
    uint32_t num_contexts;     // Contextos ordenados por (h1, h2)
    uint32_t num_edges;        // Aristas acumuladas (next_token, log_prob_q10)
    uint64_t offset_contexts;  // Offset al array de RvlmContextEntry
    uint64_t offset_edges;     // Offset al array de RvlmEdge
    uint64_t offset_ast;       // Offset al pool AST
    uint64_t file_size;        // Tamano total en bytes
    uint64_t checksum_fnv1a;   // FNV-1a de payload desde byte 64..file_size
};
static_assert(sizeof(RvlmHeader) == 64, "RvlmHeader debe medir exactamente 64 bytes");

struct RvnnSectionHeader {
    uint32_t magic;      // 0x4E4E5652 ('RVNN')
    uint32_t embed_dim;  // 64 (V1) o 128 (V2 Positional MLP)
    uint32_t vocab_size; // Igual que hdr.vocab_size
    float    mix_alpha;  // Peso calibrado de mezcla neural Vía C
};
static_assert(sizeof(RvnnSectionHeader) == 16, "RvnnSectionHeader debe medir exactamente 16 bytes");

struct RvnnV2Config {
    uint32_t magic;            // RVNN_V2_MAGIC ('RVN2')
    uint32_t e_dim;            // 64
    uint32_t win_exact;        // 8
    uint32_t in_dim;           // 640
    uint32_t h1_dim;           // 192
    uint32_t h2_dim;           // 128
    float    far_decay;        // 0.78f
    float    out_temp;         // softmax temperature
    float    bucket_lin_w[4];  // linear blend weight per highest_dom_hit bucket (0,1,2,>=3)
    float    bucket_poe_b[4];  // log-linear PoE weight per bucket (0,1,2,>=3)
    uint32_t reserved[12];     // pad a 112B (16B + 112B = 128B L1 cache line)
};
static_assert(sizeof(RvnnV2Config) == 112, "RvnnV2Config debe medir exactamente 112 bytes");

struct RvlmContextEntry {
    uint64_t h1;
    uint64_t h2;
    uint32_t edge_offset;
    uint16_t edge_count;
    uint16_t order_and_domain; // low byte = order (0..max), high byte = DomainId
};
static_assert(sizeof(RvlmContextEntry) == 24, "RvlmContextEntry debe medir 24 bytes");

struct RvlmEdge {
    uint16_t next_token;
    int16_t  log_prob_q10; // round(1024.0 * ln(prob)), <= 0
};
static_assert(sizeof(RvlmEdge) == 4, "RvlmEdge debe medir 4 bytes");
#pragma pack(pop)

inline float dot_simd_n(const float* a, const float* b, size_t n) noexcept {
#if defined(__AVX2__)
    __m256 acc0 = _mm256_setzero_ps();
    __m256 acc1 = _mm256_setzero_ps();
    size_t i = 0;
    for (; i + 16U <= n; i += 16U) {
#if defined(__FMA__)
        acc0 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i), acc0);
        acc1 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i + 8), _mm256_loadu_ps(b + i + 8), acc1);
#else
        acc0 = _mm256_add_ps(acc0, _mm256_mul_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i)));
        acc1 = _mm256_add_ps(acc1, _mm256_mul_ps(_mm256_loadu_ps(a + i + 8), _mm256_loadu_ps(b + i + 8)));
#endif
    }
    for (; i + 8U <= n; i += 8U) {
        acc0 = _mm256_add_ps(acc0, _mm256_mul_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i)));
    }
    const __m256 sum = _mm256_add_ps(acc0, acc1);
    float tmp[8];
    _mm256_storeu_ps(tmp, sum);
    float res = tmp[0] + tmp[1] + tmp[2] + tmp[3] + tmp[4] + tmp[5] + tmp[6] + tmp[7];
    for (; i < n; ++i) res += a[i] * b[i];
    return res;
#else
    float res = 0.0f;
    for (size_t i = 0; i < n; ++i) res += a[i] * b[i];
    return res;
#endif
}

inline float dot64_simd(const float* a, const float* b) noexcept {
    return dot_simd_n(a, b, 64U);
}

struct GppDiagnostic {
    bool parsed{false};
    int line{0};
    int col{0};
    std::string message;
};

inline GppDiagnostic parse_first_gpp_diagnostic(std::string_view stderr_text) {
    GppDiagnostic d{};
    size_t pos = 0;
    while (pos < stderr_text.size()) {
        size_t eol = stderr_text.find('\n', pos);
        if (eol == std::string_view::npos) eol = stderr_text.size();
        std::string_view line = stderr_text.substr(pos, eol - pos);
        const size_t err_pos = line.find(": error: ");
        if (err_pos != std::string_view::npos) {
            const size_t c2 = line.rfind(':', err_pos - 1);
            const size_t c1 = (c2 != std::string_view::npos && c2 > 0) ? line.rfind(':', c2 - 1) : std::string_view::npos;
            if (c1 != std::string_view::npos && c2 != std::string_view::npos && c1 + 1 < c2 && c2 + 1 < err_pos) {
                int ln = 0, cl = 0;
                bool ok_l = true, ok_c = true;
                for (char ch : line.substr(c1 + 1, c2 - c1 - 1)) {
                    if (ch < '0' || ch > '9') { ok_l = false; break; }
                    ln = ln * 10 + (ch - '0');
                }
                for (char ch : line.substr(c2 + 1, err_pos - c2 - 1)) {
                    if (ch < '0' || ch > '9') { ok_c = false; break; }
                    cl = cl * 10 + (ch - '0');
                }
                if (ok_l && ok_c && ln > 0) {
                    d.parsed = true;
                    d.line = ln;
                    d.col = cl;
                    d.message = std::string(line.substr(err_pos + 9));
                    while (!d.message.empty() && (d.message.back() == '\r' || d.message.back() == ' ')) d.message.pop_back();
                    return d;
                }
            }
        }
        pos = (eol < stderr_text.size()) ? (eol + 1) : stderr_text.size();
    }
    return d;
}

struct SyntaxGateResult {
    bool executed{false};
    bool passed{false};
    bool used_stl_preamble{false};
    int exit_code{-1};
    std::string compiler_output;
    GppDiagnostic first_error{};
};

inline SyntaxGateResult run_cpp20_syntax_gate_shared(std::string_view code_view) {
    SyntaxGateResult res;
    if (code_view.empty()) {
        res.compiler_output = "Codigo vacio; no se ejecuto el gate.";
        return res;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path tmp_dir = fs::temp_directory_path(ec);
    if (ec) {
        res.compiler_output = "No se pudo resolver temp_directory_path.";
        return res;
    }
    const std::string code(code_view);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const bool has_pragma_once = (code.find("#pragma once") != std::string::npos);
    const bool has_include = (code.find("#include") != std::string::npos);
    const fs::path src_path = tmp_dir / ("raven_cpp_gate_" + std::to_string(stamp) + (has_pragma_once ? ".hpp" : ".cpp"));
    const fs::path log_path = tmp_dir / ("raven_cpp_gate_" + std::to_string(stamp) + ".log");
    {
        std::ofstream ofs(src_path, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            res.compiler_output = "No se pudo crear archivo temporal de compilacion.";
            return res;
        }
        if (!has_include) {
            res.used_stl_preamble = true;
            ofs << "#include <algorithm>\n#include <array>\n#include <atomic>\n"
                << "#include <cctype>\n#include <cstddef>\n#include <cstdint>\n"
                << "#include <span>\n#include <string>\n#include <string_view>\n#include <vector>\n\n";
        }
        ofs << code << "\n";
    }
    std::ostringstream cmd;
    cmd << "g++ -std=c++20 -Wall -Wextra -Werror=return-type ";
    if (has_pragma_once) cmd << "-x c++-header ";
    cmd << "-fsyntax-only \"" << src_path.string() << "\" > \"" << log_path.string() << "\" 2>&1";
    res.executed = true;
    res.exit_code = std::system(cmd.str().c_str());
    res.passed = (res.exit_code == 0);
    {
        std::ifstream ifs(log_path, std::ios::binary);
        if (ifs) {
            std::ostringstream buf;
            buf << ifs.rdbuf();
            res.compiler_output = buf.str();
        }
    }
    if (!res.passed) {
        res.first_error = parse_first_gpp_diagnostic(res.compiler_output);
    }
    fs::remove(src_path, ec);
    fs::remove(log_path, ec);
    return res;
}

struct TransparentViewHash {
    using is_transparent = void;
    size_t operator()(std::string_view sv) const noexcept {
        uint64_t h = 14695981039346656037ULL;
        for (unsigned char c : sv) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return static_cast<size_t>(h);
    }
};

struct ContextHash128 {
    uint64_t h1{0};
    uint64_t h2{0};
};

inline uint64_t mix64(uint64_t x) noexcept {
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return x;
}

inline uint64_t fnv1a_bytes(const uint8_t* data, size_t len) noexcept {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

/**
 * Computes an independent 128-bit hash of (domain, order, trailing history tokens) for O(log N) mmap search.
 */
inline ContextHash128 hash_context(uint8_t domain, uint8_t order, const uint16_t* tail_tokens) noexcept {
    uint64_t a = 14695981039346656037ULL ^ (static_cast<uint64_t>(domain) << 8) ^ order;
    uint64_t b = 0x9e3779b97f4a7c15ULL ^ (static_cast<uint64_t>(order) << 16) ^ domain;
    for (uint8_t i = 0; i < order; ++i) {
        const uint64_t tok = tail_tokens[i];
        a ^= (tok + 0x517cc1b727220a95ULL * (i + 1ULL));
        a *= 1099511628211ULL;
        b ^= mix64((tok << 17) ^ (static_cast<uint64_t>(i) * 0x2545F4914F6CDD1DULL));
        b = (b << 13) | (b >> 51);
        b *= 0x94d049bb133111ebULL;
    }
    return {mix64(a), mix64(b)};
}

struct AstPatternView {
    uint8_t domain{DOM_CPP};
    uint32_t constraint_flags{MASK_ENFORCE_SYNTAX};
    std::string_view intent_tag;
    std::string_view prefix_code;
};

struct SamplingConfig {
    uint32_t max_new_tokens{160};
    uint32_t top_k{16};
    float temperature{0.25f};      // <= 0.05 -> practicamente greedy/determinista
    float repetition_penalty{1.12f};
    uint64_t rng_seed{20261115ULL};
    uint32_t constraint_flags{MASK_ENFORCE_SYNTAX};
    DomainId domain{DOM_CPP};
    bool stop_on_balanced_block{true};
    bool enforce_symbol_scope{true};
    bool pure_transformer_v3{false};
};

struct GenerationReport {
    bool success{false};
    std::string status;
    std::string ast_intent_matched;
    std::string prefix_used;
    std::string generated_continuation;
    std::string full_output;
    Raven::Hardware::AllocationPlan hardware_plan{};
    uint32_t tokens_generated{0};
    uint32_t masked_tokens_applied{0};
    uint64_t arena_used_bytes{0};
    int final_brace_depth{0};
    bool neural_head_used{false};
    bool gate_verified{false};
    int last_error_line{0};
    int last_error_col{0};
    std::string gate_diagnostics;
};

struct HoldoutMetrics {
    uint64_t holdout_docs{0};
    uint64_t holdout_tokens_scored{0};
    double cross_entropy_bits_per_token{0.0};
    double bits_per_byte{0.0};
    double perplexity_per_token{0.0};
    double top1_accuracy{0.0};
    double top5_accuracy{0.0};
};

/**
 * Holds lightweight semantic classification of identifiers parsed from a C++20 prompt/prefix
 * plus locally declared variables discovered during synthesis.
 */
struct CppPromptSymbols {
    std::unordered_set<std::string> all_scope;
    std::unordered_set<std::string> scalar_vars;
    std::unordered_set<std::string> sv_vars;
    std::unordered_set<std::string> container_vars;
    std::unordered_set<std::string> ptr_vars;
    std::unordered_set<std::string> struct_names;
    std::unordered_set<std::string> fn_names;
    std::unordered_set<std::string> param_or_field_vars;
};

/**
 * Tracks bracket/quote balance, C++ return-type obligations, struct semicolons,
 * and LIA-style syntactic category transitions (PERMITE_DESPUES / PROHIBE_DESPUES).
 */
struct SyntaxAutomatonState {
    enum ReturnKind : uint8_t {
        RET_NONE = 0,
        RET_VOID = 1,
        RET_BOOL = 2,
        RET_INT = 3,
        RET_OTHER = 4
    };

    int brace_depth{0};
    int paren_depth{0};
    int bracket_depth{0};
    int for_paren_level{-1};
    bool in_string{false};
    bool in_char{false};
    bool escape_next{false};
    bool in_line_comment{false};
    char prev_char{'\0'};
    char last_sig_char{'\0'};
    bool saw_open_brace{false};
    bool code_mode{true};
    bool outer_needs_semicolon{false};
    uint32_t chars_emitted{0};
    std::string tail_ident_{};

    // LIA Grammatical Automaton & Return Obligation State
    int fn_brace_depth{0};
    uint8_t fn_ret_kind{RET_NONE};
    bool fn_has_returned{false};
    uint8_t pending_ret_kind{RET_NONE};
    uint8_t paren_ret_kind{RET_NONE};
    uint8_t ready_ret_kind{RET_NONE};
    bool after_return_kw{false};
    bool in_return_stmt{false};
    bool after_dot_or_arrow{false};
    bool after_scope_res{false};
    bool after_std_scope{false};
    bool after_type_kw{false};
    bool after_type_mod{false};
    bool stmt_has_assign{false};
    bool pending_auto_init{false};
    bool last_was_ident_expr{false};
    bool last_was_scalar_ident{false};
    bool last_was_sv_ident{false};
    bool last_was_container_ident{false};
    bool last_was_ptr_ident{false};
    bool after_container_type_kw{false};
    int template_angle_depth{0};
    bool last_was_literal{false};
    bool last_was_member_method{false};
    bool expecting_unary_or_operand{false};
    int ctrl_paren_level{-1};
    bool in_ctrl_header{false};
    bool awaiting_ctrl_body{false};
    bool lone_assign_eq{false};
    bool literal_assign_pending{false};
    bool eq_can_double{false};
    bool bang_can_eq{false};
    bool last_op_was_arith_or_rel{false};
    uint32_t call_paren_mask{0};
    uint32_t zero_arg_call_mask{0};
    uint32_t float_paren_mask{0};
    char need_double_logic{'\0'};
    bool in_sv_find_call{false};
    int ternary_depth{0};
    uint8_t ternary_at_paren_[32]{};
    [[nodiscard]] bool has_ternary_at_paren() const noexcept {
        return (paren_depth >= 0 && paren_depth < 32) ? (ternary_at_paren_[paren_depth] > 0) : (ternary_depth > 0);
    }
    void reset_ternary_state() noexcept {
        ternary_depth = 0;
        for (uint8_t& c : ternary_at_paren_) c = 0;
    }
    bool char_has_body{false};
    bool after_float_type_kw{false};
    bool after_sv_type_kw{false};
    bool last_op_was_bitwise_or_shift{false};
    bool unary_bang_active{false};
    bool sv_bang_pending{false};
    bool sv_cmp_done_rhs{false};
    uint64_t float_var_hashes[8]{};
    uint8_t float_var_count{0};
    uint64_t sv_var_hashes[8]{};
    uint8_t sv_var_count{0};
    uint8_t cmp_lhs_kind{0}; // 0=none, 1=scalar/num, 2=sv_obj, 3=nullptr, 4=float/double
    int loop_switch_depth{0};
    uint32_t loop_brace_mask{0};
    bool pending_loop_switch{false};
    uint32_t bitwise_paren_mask{0};
    int for_semicolons{0};
    bool for_has_colon{false};
    bool compound_assign_blocked{false};
    bool post_inc_dec_ok{false};

    static constexpr uint64_t fnv1a_ident(std::string_view s) noexcept {
        uint64_t h = 14695981039346656037ULL;
        for (unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return h;
    }
    void record_float_var(std::string_view w) noexcept {
        if (w.empty()) return;
        float_var_hashes[float_var_count & 7U] = fnv1a_ident(w);
        if (float_var_count < 255U) ++float_var_count;
    }
    [[nodiscard]] bool is_recorded_float_var(std::string_view w) const noexcept {
        if (float_var_count == 0U || w.empty()) return false;
        const uint64_t h = fnv1a_ident(w);
        const uint8_t lim = (float_var_count < 8U) ? float_var_count : 8U;
        for (uint8_t i = 0; i < lim; ++i) {
            if (float_var_hashes[i] == h) return true;
        }
        return false;
    }
    void record_sv_var(std::string_view w) noexcept {
        if (w.empty()) return;
        sv_var_hashes[sv_var_count & 7U] = fnv1a_ident(w);
        if (sv_var_count < 255U) ++sv_var_count;
    }
    [[nodiscard]] bool is_recorded_sv_var(std::string_view w) const noexcept {
        if (sv_var_count == 0U || w.empty()) return false;
        const uint64_t h = fnv1a_ident(w);
        const uint8_t lim = (sv_var_count < 8U) ? sv_var_count : 8U;
        for (uint8_t i = 0; i < lim; ++i) {
            if (sv_var_hashes[i] == h) return true;
        }
        return false;
    }
    bool after_cmp_or_arith{false};
    std::string last_word_{};

    static bool is_sv_zero_arg_member(std::string_view id) noexcept {
        return id == "empty" || id == "size" || id == "length" || id == "data" ||
               id == "begin" || id == "end" || id == "front" || id == "back";
    }

    static bool is_type_keyword_or_spec(std::string_view w) noexcept {
        return w == "bool" || w == "int" || w == "void" || w == "auto" || w == "size_t" ||
               w == "ptrdiff_t" || w == "uint8_t" || w == "uint16_t" || w == "uint32_t" ||
               w == "uint64_t" || w == "int8_t" || w == "int16_t" || w == "int32_t" ||
               w == "int64_t" || w == "uintptr_t" || w == "long" || w == "short" ||
               w == "char" || w == "double" || w == "float" || w == "signed" ||
               w == "unsigned" || w == "string_view" || w == "string";
    }

    static uint8_t classify_ret_type(std::string_view w) noexcept {
        if (w == "void") return RET_VOID;
        if (w == "bool") return RET_BOOL;
        if (w == "int" || w == "size_t" || w == "ptrdiff_t" || w == "uint8_t" ||
            w == "uint16_t" || w == "uint32_t" || w == "uint64_t" || w == "int8_t" ||
            w == "int16_t" || w == "int32_t" || w == "int64_t" || w == "uintptr_t" ||
            w == "long" || w == "short" || w == "char" || w == "double" || w == "float") {
            return RET_INT;
        }
        if (w == "string_view" || w == "string" || w == "auto" || w == "span" || w == "vector" || w == "array") {
            return RET_OTHER;
        }
        return RET_NONE;
    }

    [[nodiscard]] bool at_stmt_start() const noexcept {
        return last_sig_char == '\0' || last_sig_char == '{' || last_sig_char == '}' ||
               last_sig_char == ';' || awaiting_ctrl_body;
    }

    [[nodiscard]] bool balanced() const noexcept {
        return brace_depth == 0 && paren_depth == 0 && bracket_depth == 0 &&
               !in_string && !in_char && (!code_mode || !outer_needs_semicolon);
    }

    [[nodiscard]] bool needs_unconditional_return() const noexcept {
        return code_mode && fn_brace_depth > 0 && brace_depth >= fn_brace_depth &&
               fn_ret_kind != RET_NONE && fn_ret_kind != RET_VOID && !fn_has_returned;
    }

    [[nodiscard]] bool in_value_expr_ctx() const noexcept {
        return code_mode &&
               (in_return_stmt ||
                (in_ctrl_header && for_paren_level != paren_depth) ||
                expecting_unary_or_operand || after_cmp_or_arith ||
                last_op_was_arith_or_rel || last_op_was_bitwise_or_shift ||
                last_sig_char == '!' || last_sig_char == '=' ||
                last_sig_char == '&' || last_sig_char == '|');
    }

    [[nodiscard]] bool statement_incomplete() const noexcept {
        if (!code_mode) return false;
        return !tail_ident_.empty() || after_type_kw || after_type_mod || pending_auto_init ||
               after_return_kw || expecting_unary_or_operand || after_dot_or_arrow ||
               after_scope_res || last_was_member_method || (ternary_depth > 0) ||
               (!at_stmt_start() && last_sig_char != '{' && last_sig_char != ';' && last_sig_char != '}');
    }

    static bool is_sv_const_member(std::string_view id) noexcept {
        return id == "empty" || id == "size" || id == "length" || id == "data" ||
               id == "begin" || id == "end" || id == "front" || id == "back" ||
               id == "substr" || id == "find" || id == "rfind";
    }

    static bool is_sv_const_member_prefix(std::string_view pref) noexcept {
        static constexpr std::string_view kSvMembers[] = {
            "empty", "size", "length", "data", "begin", "end",
            "front", "back", "substr", "find", "rfind"
        };
        for (std::string_view m : kSvMembers) {
            if (m.size() >= pref.size() && m.substr(0, pref.size()) == pref) return true;
        }
        return false;
    }

    static bool is_cpp_stmt_kw_forbidden_after_expr(std::string_view id) noexcept {
        return id == "return" || id == "if" || id == "for" || id == "while" ||
               id == "switch" || id == "case" || id == "default" ||
               id == "break" || id == "continue" || id == "else" ||
               id == "struct" || id == "class" || id == "enum" || id == "using" ||
               id == "static" || id == "constexpr" || id == "consteval" || id == "template" ||
               is_type_keyword_or_spec(id);
    }

    static bool is_cpp_literal_or_expr_kw(std::string_view id) noexcept {
        return id == "true" || id == "false" || id == "nullptr" || id == "this";
    }

private:
    void on_word_completed(std::string_view w, const CppPromptSymbols* syms, bool check_only, bool& broken) noexcept {
        if (w.empty()) return;
        const bool is_num = std::isdigit(static_cast<unsigned char>(w[0])) != 0;

        if (check_only) {
            if (after_return_kw && (is_cpp_stmt_kw_forbidden_after_expr(w) && !after_std_scope)) {
                broken = true;
                return;
            }
            if (!after_dot_or_arrow && !after_scope_res && (last_was_ident_expr && !is_num)) {
                // Prevent "ident1 ident2" without operator/punct (note: L suffix handled below)
                if (!(w == "noexcept" || w == "override" || w == "final" || w == "const")) {
                    broken = true;
                    return;
                }
            }
            if (after_type_kw && is_type_keyword_or_spec(w) && w != "long" && w != "int") {
                broken = true;
                return;
            }
            if (after_type_kw && (w == "return" || w == "if" || w == "for" || w == "while" ||
                                  w == "false" || w == "true" || w == "nullptr" || is_num)) {
                broken = true;
                return;
            }
            if (brace_depth == 1 && outer_needs_semicolon && fn_brace_depth == 0) {
                if (w == "return" || w == "if" || w == "for" || w == "while" ||
                    w == "switch" || w == "break" || w == "continue" ||
                    ((at_stmt_start() && !after_cmp_or_arith) &&
                     (is_num || is_cpp_literal_or_expr_kw(w)))) {
                    broken = true;
                    return;
                }
            }
            if (last_was_sv_ident && after_dot_or_arrow) {
                if (!is_sv_const_member(w)) {
                    broken = true;
                    return;
                }
            }
            if (last_was_container_ident && after_dot_or_arrow) {
                if (!is_sv_zero_arg_member(w)) {
                    broken = true;
                    return;
                }
            }
            if ((w == "nullptr" && (last_op_was_arith_or_rel || cmp_lhs_kind == 2)) ||
                ((w == "true" || w == "false") && cmp_lhs_kind == 2 && after_cmp_or_arith)) {
                broken = true;
                return;
            }
            if (is_recorded_float_var(w) && (last_op_was_bitwise_or_shift || bitwise_paren_mask != 0U)) {
                broken = true;
                return;
            }
            if (cmp_lhs_kind == 3 && (w == "true" || w == "false")) {
                broken = true;
                return;
            }
            if (paren_depth > 0 &&
                (w == "return" || w == "if" || w == "for" || w == "while" || w == "switch" ||
                 w == "do" || w == "case" || w == "default" || w == "break" || w == "continue" ||
                 w == "else" || w == "struct" || w == "class" || w == "enum" || w == "using" ||
                 w == "static" || w == "constexpr" || w == "consteval" || w == "template")) {
                broken = true;
                return;
            }
            if ((w == "break" || w == "continue" || w == "case" || w == "default") &&
                (loop_switch_depth == 0 || !at_stmt_start() || paren_depth > 0 || in_value_expr_ctx())) {
                broken = true;
                return;
            }
            if (fn_brace_depth > 0 &&
                (w == "struct" || w == "class" || w == "enum" || w == "namespace" ||
                 w == "template" || w == "alignas" || w == "typedef" || w == "using")) {
                broken = true;
                return;
            }
            if (in_value_expr_ctx() && is_type_keyword_or_spec(w) && paren_depth == 0) {
                broken = true;
                return;
            }
            if (w == "volatile" || w == "and" || w == "or" || w == "not" || w == "xor" ||
                w == "bitand" || w == "bitor" || w == "compl") {
                broken = true;
                return;
            }
        }

        if (!is_num) {
            if (after_return_kw) after_return_kw = false;
            if (w == "vector" || w == "span" || w == "array") {
                after_container_type_kw = true;
                after_type_kw = true;
                last_was_ident_expr = false;
                last_was_member_method = false;
            } else if (w == "struct" || w == "class" || w == "enum") {
                if (brace_depth == 0 && paren_depth == 0) {
                    outer_needs_semicolon = true;
                }
                after_type_kw = false;
                pending_ret_kind = RET_NONE;
            } else if (w == "return") {
                in_return_stmt = true;
                after_return_kw = true;
                after_type_kw = false;
                last_was_ident_expr = false;
                last_was_member_method = false;
                expecting_unary_or_operand = true;
            } else if (w == "break" || w == "continue") {
                after_type_kw = false;
                last_was_ident_expr = false;
                last_was_member_method = false;
                expecting_unary_or_operand = false;
            } else if (w == "if" || w == "for" || w == "while" || w == "switch" || w == "do") {
                in_ctrl_header = (w != "do");
                ctrl_paren_level = -1;
                if (w == "for" || w == "while" || w == "switch" || w == "do") {
                    pending_loop_switch = true;
                }
                after_type_kw = false;
                last_was_ident_expr = false;
                last_was_member_method = false;
            } else if (is_type_keyword_or_spec(w) && (after_std_scope || !after_scope_res) && !after_dot_or_arrow) {
                after_type_kw = true;
                pending_auto_init = (w == "auto");
                after_float_type_kw = (w == "double" || w == "float");
                after_sv_type_kw = (w == "string" || w == "string_view");
                last_was_ident_expr = false;
                last_was_member_method = false;
                if (paren_depth == 0 && fn_brace_depth == 0) {
                    const uint8_t rk = classify_ret_type(w);
                    if (rk != RET_NONE) pending_ret_kind = rk;
                }
            } else if (w == "std") {
                after_type_kw = false;
                after_float_type_kw = false;
                after_sv_type_kw = false;
                last_was_ident_expr = false;
                last_was_member_method = false;
            } else if (w == "static" || w == "const" || w == "constexpr" || w == "inline" ||
                       w == "noexcept" || w == "override" || w == "final" || w == "public" ||
                       w == "private" || w == "typename") {
                // Qualifiers preserve pending_ret_kind / ready_ret_kind
                if (w == "noexcept" || w == "override" || w == "final" || w == "const") {
                    last_was_ident_expr = false;
                }
            } else {
                const bool was_member = after_dot_or_arrow;
                if (after_float_type_kw && !was_member) {
                    record_float_var(w);
                }
                if (after_sv_type_kw && !was_member) {
                    record_sv_var(w);
                }
                after_type_kw = false;
                after_type_mod = false;
                after_float_type_kw = false;
                after_sv_type_kw = false;
                last_was_ident_expr = true;
                last_was_literal = is_cpp_literal_or_expr_kw(w);
                after_container_type_kw = false;
                last_was_scalar_ident = (syms != nullptr && syms->scalar_vars.find(std::string(w)) != syms->scalar_vars.end());
                last_was_sv_ident = (syms != nullptr && syms->sv_vars.find(std::string(w)) != syms->sv_vars.end()) || (!was_member && is_recorded_sv_var(w));
                last_was_container_ident = (syms != nullptr && syms->container_vars.find(std::string(w)) != syms->container_vars.end());
                last_was_ptr_ident = (syms != nullptr && syms->ptr_vars.find(std::string(w)) != syms->ptr_vars.end());
                last_was_member_method = was_member && (is_sv_const_member(w) || is_sv_zero_arg_member(w));
                expecting_unary_or_operand = false;
                if (w == "nullptr") {
                    cmp_lhs_kind = 3;
                } else if (!was_member && is_recorded_float_var(w)) {
                    cmp_lhs_kind = 4;
                    if (paren_depth >= 1 && paren_depth <= 31) float_paren_mask |= (1U << paren_depth);
                } else if (after_cmp_or_arith && cmp_lhs_kind == 2 && !was_member && last_was_sv_ident) {
                    sv_cmp_done_rhs = true;
                } else if (!after_cmp_or_arith) {
                    if (last_was_sv_ident) cmp_lhs_kind = 2;
                    else if (last_was_scalar_ident || last_was_literal || last_was_member_method) cmp_lhs_kind = 1;
                }
                if (unary_bang_active && last_was_sv_ident && !was_member) {
                    sv_bang_pending = true;
                } else {
                    sv_bang_pending = false;
                }
                unary_bang_active = false;
                last_op_was_arith_or_rel = false;
            }
            after_std_scope = false;
            after_scope_res = false;
            if (after_dot_or_arrow) after_dot_or_arrow = false;
            lone_assign_eq = false;
            eq_can_double = false;
            literal_assign_pending = false;
            if (!after_type_kw) after_type_mod = false;
            last_word_.assign(w);
        } else {
            after_return_kw = false;
            after_type_kw = false;
            after_type_mod = false;
            last_was_ident_expr = true;
            last_was_literal = true;
            last_was_scalar_ident = false;
            last_was_sv_ident = false;
            last_was_member_method = false;
            expecting_unary_or_operand = false;
            after_dot_or_arrow = false;
            after_std_scope = false;
            after_scope_res = false;
            if (!after_cmp_or_arith) cmp_lhs_kind = 1;
            last_op_was_arith_or_rel = false;
            lone_assign_eq = false;
            eq_can_double = false;
            literal_assign_pending = false;
            last_word_.clear();
        }
    }

    bool step_char(char c, const CppPromptSymbols* syms, bool check_only) noexcept {
        ++chars_emitted;
        if (in_line_comment) {
            if (c == '\n') in_line_comment = false;
            prev_char = c;
            return true;
        }
        if (in_string || in_char) {
            if (escape_next) {
                escape_next = false;
                if (in_char) char_has_body = true;
            } else if (c == '\\') {
                escape_next = true;
                if (in_char) char_has_body = true;
            } else if (in_string && c == '"') {
                in_string = false;
                last_sig_char = '"';
                last_was_ident_expr = true;
                last_was_literal = true;
                if (after_cmp_or_arith && cmp_lhs_kind == 2) sv_cmp_done_rhs = true;
            } else if (in_char && c == '\'') {
                if (check_only && !char_has_body) return false;
                in_char = false;
                last_sig_char = '\'';
                last_was_ident_expr = true;
                last_was_literal = true;
                if (!after_cmp_or_arith) cmp_lhs_kind = 1;
            } else if (in_char) {
                if (check_only && (c == '\n' || c == '\r' || char_has_body)) return false;
                char_has_body = true;
            }
            prev_char = c;
            return true;
        }
        if (code_mode && prev_char == '/' && c == '/') {
            in_line_comment = true;
            prev_char = c;
            return true;
        }
        if (check_only && code_mode) {
            if (need_double_logic != '\0' && c != need_double_logic) return false;
            const unsigned char uc = static_cast<unsigned char>(c);
            if (uc >= 0x80U || (uc < 0x20U && c != '\n' && c != '\t' && c != '\r')) return false;
            if (c == '`' || c == '@' || c == '$' || c == '\\' || c == '~') return false;
            if (paren_depth > 0 && paren_depth <= 31 && (zero_arg_call_mask & (1U << paren_depth)) != 0U) {
                if (c != ')' && !std::isspace(static_cast<unsigned char>(c))) {
                    return false;
                }
            }
            if ((c == '-' || c == '+') && tail_ident_.empty()) {
                if (at_stmt_start() && paren_depth == 0 && !in_return_stmt) return false;
                if (last_sig_char == '-' || last_sig_char == '+') return false;
            }
            if (c == ':' && prev_char != ':' && !has_ternary_at_paren() && for_paren_level != paren_depth) {
                const bool allow_colon_ctx = (tail_ident_ == "std") ||
                                             (paren_depth == 0 && !in_ctrl_header &&
                                              (last_word_ == "public" || last_word_ == "private" ||
                                               last_word_ == "protected" || last_word_ == "default"));
                if (!allow_colon_ctx) return false;
            }
            if (brace_depth > 0 && c == '#') return false;
            if (brace_depth == 0 && outer_needs_semicolon && !std::isspace(static_cast<unsigned char>(c)) && c != ';') {
                return false;
            }
            if (c == ';' && paren_depth > 0 && for_paren_level != paren_depth) return false;
            if ((c == ')' || c == ']' || c == '}' || c == ';') &&
                (last_sig_char == '=' || last_sig_char == '&' || last_sig_char == '|' ||
                 last_sig_char == '?' || last_sig_char == ',')) {
                return false;
            }
            if (c == ';' && (last_sig_char == '(' || last_sig_char == '.')) return false;
            if (c == ';' && tail_ident_.empty() && at_stmt_start() && for_paren_level != paren_depth) {
                // Reject empty stray ';' right at statement start
                if (last_sig_char == '{' || last_sig_char == ';') return false;
            }
            if (c == ';' && (after_return_kw || tail_ident_ == "return") &&
                fn_ret_kind != RET_VOID && fn_ret_kind != RET_NONE) {
                return false;
            }
            if (c == '.' && !sv_bang_pending &&
                (last_was_literal || last_was_scalar_ident || at_stmt_start() || after_return_kw ||
                 after_type_kw || after_dot_or_arrow || expecting_unary_or_operand || after_cmp_or_arith ||
                 last_sig_char == '(' || last_sig_char == '[' || last_sig_char == ',' ||
                 last_sig_char == ':' || last_sig_char == '?' || last_sig_char == '"' ||
                 last_sig_char == '\'' ||
                 (!tail_ident_.empty() && std::isdigit(static_cast<unsigned char>(tail_ident_[0]))))) {
                return false;
            }
            if (after_dot_or_arrow && !std::isalpha(static_cast<unsigned char>(c)) && c != '_' && tail_ident_.empty()) {
                return false;
            }
            if (last_was_member_method && c != '(' && !std::isspace(static_cast<unsigned char>(c))) {
                return false;
            }
            if (tail_ident_ == "return" && (std::isalnum(static_cast<unsigned char>(c)) || c == '_')) {
                // Prevent gluing return+word into returnfalse
                return false;
            }
            if (awaiting_ctrl_body && !std::isspace(static_cast<unsigned char>(c)) && c != '{') {
                // Require braced block after if/for/while (...) for clean C++20 output
                if (tail_ident_.empty()) {
                    return false;
                }
            }
            if (c == ';' && pending_auto_init) return false;
            if (brace_depth == 1 && outer_needs_semicolon && fn_brace_depth == 0 && tail_ident_.empty()) {
                if (c == '+' || c == '-' || c == '!' || c == '(' || c == ')' || c == '[' || c == ']' ||
                    c == '|' || c == '&' || c == '*' || c == '%' || c == '^' || c == '?' ||
                    c == '<' || c == '>' || c == '=' || c == ',' || c == '"' || c == '\'') {
                    return false;
                }
            }
            if (c == '=' && last_sig_char == '=' && !(prev_char == '=' && eq_can_double)) {
                return false;
            }
            if (c == '=' && last_sig_char == '!' && !(prev_char == '!' && bang_can_eq)) {
                return false;
            }
            if ((at_stmt_start() || last_sig_char == '(' || last_sig_char == '[' || last_sig_char == ',' ||
                 expecting_unary_or_operand) && tail_ident_.empty()) {
                const bool allow_second_eq = (c == '=' && ((prev_char == '=' && eq_can_double) || prev_char == '!' || prev_char == '<' || prev_char == '>'));
                const bool allow_and_or = last_op_was_bitwise_or_shift &&
                                          ((c == '&' && prev_char == '&') || (c == '|' && prev_char == '|'));
                const bool allow_shift = ((c == '<' && prev_char == '<') || (c == '>' && prev_char == '>'));
                if (c == ')' || c == ']' || c == ',' || c == '*' || c == '/' || c == '%' ||
                    c == '^' || c == '?' || c == ':') {
                    return false;
                }
                if (c == '<' && !allow_shift) return false;
                if (c == '>' && !allow_shift && prev_char != '-') return false;
                if (c == '=' && !allow_second_eq) return false;
                if ((c == '&' || c == '|') && !allow_and_or) return false;
                if (c == '!' && after_cmp_or_arith && (cmp_lhs_kind == 2 || cmp_lhs_kind == 3)) return false;
            }
            if (c == ',' && in_ctrl_header && for_paren_level != paren_depth) {
                return false;
            }
            if (c == ',' && ((paren_depth > 0 && paren_depth <= 31 && (call_paren_mask & (1U << paren_depth)) == 0U) ||
                             (in_return_stmt && paren_depth == 0) ||
                             (fn_brace_depth > 0 && paren_depth == 0 && !in_ctrl_header && stmt_has_assign))) {
                return false;
            }
            if ((lone_assign_eq && in_ctrl_header && for_paren_level != paren_depth) || literal_assign_pending) {
                if (c != '=') return false;
            }
            if (c == '=' && compound_assign_blocked) {
                return false;
            }
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '_') {
            if (check_only && tail_ident_.empty()) {
                if (last_was_ident_expr && !after_dot_or_arrow && !after_scope_res) {
                    const bool mod_start = (fn_brace_depth == 0 && (c == 'n' || c == 'o' || c == 'f' || c == 'c'));
                    if (in_value_expr_ctx() || fn_brace_depth > 0 || std::isdigit(static_cast<unsigned char>(c)) || !mod_start) {
                        return false;
                    }
                }
                if (std::isdigit(static_cast<unsigned char>(c)) && ((at_stmt_start() && paren_depth == 0 && !in_return_stmt) || after_type_kw || after_type_mod)) {
                    return false;
                }
                if (after_cmp_or_arith && cmp_lhs_kind == 2 && std::isdigit(static_cast<unsigned char>(c))) {
                    return false;
                }
                if (last_op_was_bitwise_or_shift && in_sv_find_call) {
                    return false;
                }
            }
            if (check_only && !tail_ident_.empty() && std::isdigit(static_cast<unsigned char>(tail_ident_[0]))) {
                if (tail_ident_.size() >= 18U && std::isdigit(static_cast<unsigned char>(c))) {
                    return false;
                }
                if (tail_ident_.size() >= 18U &&
                    (tail_ident_[1] == 'x' || tail_ident_[1] == 'X') &&
                    std::isxdigit(static_cast<unsigned char>(c))) {
                    return false;
                }
            }
            if (check_only && last_was_member_method) return false;
            if (after_return_kw) after_return_kw = false;
            if (expecting_unary_or_operand) expecting_unary_or_operand = false;
            if (tail_ident_.size() < 28U) tail_ident_.push_back(c);
            prev_char = c;
            return true;
        }

        std::string ended = std::move(tail_ident_);
        tail_ident_.clear();
        if (!ended.empty()) {
            bool broken = false;
            on_word_completed(ended, syms, check_only, broken);
            if (broken) return false;
            last_sig_char = ended.back();
        }

        if (check_only && sv_bang_pending && c != '.') {
            return false;
        }
        sv_bang_pending = false;
        if (check_only && last_was_member_method && c != '(' && !std::isspace(static_cast<unsigned char>(c))) {
            return false;
        }
        if (check_only && after_cmp_or_arith && cmp_lhs_kind == 1 && last_was_sv_ident && c != '.' && c != '[') {
            return false;
        }
        if (check_only && code_mode && (after_type_kw || after_type_mod) && tail_ident_.empty() &&
            (c == '=' || c == ';' || c == '!' || c == '+' || c == '-' ||
             c == '/' || c == '%' || c == '^' || c == '?')) {
            return false;
        }
        if (check_only && code_mode && after_type_mod && tail_ident_.empty() && (c == '(' || c == '{')) {
            return false;
        }

        if (c == '"') {
            if (check_only && (last_was_ident_expr || !tail_ident_.empty() || after_type_kw || after_type_mod || pending_auto_init)) return false;
            if (check_only && ((at_stmt_start() && !in_return_stmt && paren_depth == 0) || in_ctrl_header)) return false;
            if (check_only && after_cmp_or_arith && (cmp_lhs_kind == 1 || cmp_lhs_kind == 3)) return false;
            if (check_only && (fn_ret_kind == RET_INT || fn_ret_kind == RET_BOOL) && call_paren_mask == 0U &&
                (after_return_kw || (in_return_stmt && !(cmp_lhs_kind == 2 && after_cmp_or_arith)))) {
                return false;
            }
            if (check_only && fn_brace_depth > 0 && fn_ret_kind != RET_OTHER && (syms == nullptr || syms->sv_vars.empty())) {
                return false;
            }
            in_string = true;
            after_return_kw = false;
            after_type_kw = false;
            last_was_member_method = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (code_mode && c == '\'') {
            if (check_only && (last_was_ident_expr || !tail_ident_.empty() || after_type_kw || after_type_mod || pending_auto_init)) return false;
            if (check_only && (at_stmt_start() && !in_return_stmt && paren_depth == 0)) return false;
            if (check_only && after_cmp_or_arith && cmp_lhs_kind == 2) return false;
            in_char = true;
            char_has_body = false;
            after_return_kw = false;
            after_type_kw = false;
            last_was_member_method = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == '{') {
            if (check_only && code_mode && (paren_depth > 0 || bracket_depth > 0)) return false;
            if (check_only && expecting_unary_or_operand && !after_return_kw) return false;
            if (check_only && in_return_stmt &&
                (!after_return_kw || fn_ret_kind == RET_INT || fn_ret_kind == RET_BOOL)) {
                return false;
            }
            ++brace_depth;
            saw_open_brace = true;
            awaiting_ctrl_body = false;
            if (pending_loop_switch && brace_depth >= 1 && brace_depth <= 31) {
                loop_brace_mask |= (1U << brace_depth);
                ++loop_switch_depth;
                pending_loop_switch = false;
            }
            after_return_kw = false;
            if (ready_ret_kind != RET_NONE && fn_brace_depth == 0) {
                fn_brace_depth = brace_depth;
                fn_ret_kind = ready_ret_kind;
                fn_has_returned = (fn_ret_kind == RET_VOID);
            }
            ready_ret_kind = RET_NONE;
            pending_ret_kind = RET_NONE;
            after_type_kw = false;
            after_type_mod = false;
            stmt_has_assign = false;
            last_was_ident_expr = false;
            last_was_member_method = false;
            expecting_unary_or_operand = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == '}') {
            unary_bang_active = false;
            sv_cmp_done_rhs = false;
            if (check_only) {
                if (brace_depth <= 0 || paren_depth > 0 || bracket_depth > 0) return false;
                if (fn_brace_depth > 0 && brace_depth == fn_brace_depth &&
                    fn_ret_kind != RET_VOID && fn_ret_kind != RET_NONE && !fn_has_returned) {
                    return false;
                }
                const bool allow_expr_brace_close =
                    (fn_brace_depth == 0 && !outer_needs_semicolon) ||
                    (in_return_stmt && brace_depth > fn_brace_depth);
                if (!allow_expr_brace_close && statement_incomplete()) {
                    return false;
                }
            }
            if (brace_depth > 0) {
                if (brace_depth >= 1 && brace_depth <= 31 && (loop_brace_mask & (1U << brace_depth)) != 0U) {
                    loop_brace_mask &= ~(1U << brace_depth);
                    if (loop_switch_depth > 0) --loop_switch_depth;
                }
                if (brace_depth == fn_brace_depth) {
                    fn_brace_depth = 0;
                    fn_ret_kind = RET_NONE;
                    fn_has_returned = false;
                }
                --brace_depth;
            }
            after_type_kw = false;
            after_type_mod = false;
            stmt_has_assign = false;
            last_was_ident_expr = false;
            last_was_member_method = false;
            expecting_unary_or_operand = false;
            reset_ternary_state();
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == '(') {
            if (check_only && code_mode) {
                if (after_cmp_or_arith && cmp_lhs_kind == 2) {
                    return false;
                }
                if (last_was_ident_expr && !last_was_member_method) {
                    const bool is_callable_fn = (syms != nullptr && !last_word_.empty() &&
                                                 (syms->fn_names.find(last_word_) != syms->fn_names.end() ||
                                                  syms->struct_names.find(last_word_) != syms->struct_names.end()));
                    const bool is_callable_kw = (last_word_ == "sizeof" || last_word_ == "alignas" ||
                                                 last_word_ == "alignof" || last_word_ == "decltype" ||
                                                 last_word_ == "static_cast");
                    if (!is_callable_fn && !is_callable_kw) {
                        return false;
                    }
                }
            }
            const bool is_call_p = (last_was_ident_expr || last_was_member_method);
            const bool is_zero_arg = (last_was_member_method && is_sv_zero_arg_member(last_word_));
            const bool is_find_arg = (last_was_member_method && (last_word_ == "find" || last_word_ == "rfind"));
            ++paren_depth;
            if (paren_depth >= 1 && paren_depth <= 31) {
                if (is_call_p) call_paren_mask |= (1U << paren_depth);
                else call_paren_mask &= ~(1U << paren_depth);
                if (is_zero_arg) zero_arg_call_mask |= (1U << paren_depth);
                else zero_arg_call_mask &= ~(1U << paren_depth);
                float_paren_mask &= ~(1U << paren_depth);
                if (last_op_was_bitwise_or_shift || bitwise_paren_mask != 0U) bitwise_paren_mask |= (1U << paren_depth);
                else bitwise_paren_mask &= ~(1U << paren_depth);
            }
            if (is_find_arg) in_sv_find_call = true;
            if ((ended == "for" || last_word_ == "for") && for_paren_level < 0) {
                for_paren_level = paren_depth;
                for_semicolons = 0;
                for_has_colon = false;
            }
            if (in_ctrl_header && ctrl_paren_level < 0) ctrl_paren_level = paren_depth;
            if (paren_depth == 1 && !in_ctrl_header && fn_brace_depth == 0 && pending_ret_kind != RET_NONE) {
                paren_ret_kind = pending_ret_kind;
            }
            last_was_member_method = false;
            last_was_ident_expr = false;
            last_was_literal = false;
            after_return_kw = false;
            after_float_type_kw = false;
            after_sv_type_kw = false;
            awaiting_ctrl_body = false;
            cmp_lhs_kind = 0;
            after_cmp_or_arith = false;
            last_op_was_arith_or_rel = false;
            unary_bang_active = false;
            sv_cmp_done_rhs = false;
            lone_assign_eq = false;
            eq_can_double = false;
            literal_assign_pending = false;
            last_word_.clear();
        } else if (c == ')') {
            if (check_only && paren_depth <= 0) return false;
            if (check_only && has_ternary_at_paren()) return false;
            if (check_only && (after_return_kw || expecting_unary_or_operand || last_sig_char == '!' || after_dot_or_arrow)) return false;
            if (check_only && in_ctrl_header && last_sig_char == '(') return false;
            if (check_only && in_sv_find_call && (last_sig_char == '(' || last_sig_char == ',')) return false;
            if (check_only && for_paren_level == paren_depth && !for_has_colon && for_semicolons != 2) return false;
            if (for_paren_level == paren_depth) {
                for_paren_level = -1;
                for_semicolons = 0;
                for_has_colon = false;
            }
            if (ctrl_paren_level == paren_depth) {
                ctrl_paren_level = -1;
                in_ctrl_header = false;
                awaiting_ctrl_body = true;
            }
            if (paren_depth == 1 && paren_ret_kind != RET_NONE) {
                ready_ret_kind = paren_ret_kind;
                paren_ret_kind = RET_NONE;
            }
            const bool closed_float_paren = (paren_depth >= 1 && paren_depth <= 31 &&
                                             (float_paren_mask & (1U << paren_depth)) != 0U);
            if (paren_depth >= 1 && paren_depth <= 31) {
                call_paren_mask &= ~(1U << paren_depth);
                zero_arg_call_mask &= ~(1U << paren_depth);
                float_paren_mask &= ~(1U << paren_depth);
                bitwise_paren_mask &= ~(1U << paren_depth);
            }
            in_sv_find_call = false;
            if (paren_depth > 0) --paren_depth;
            if (closed_float_paren && paren_depth >= 1 && paren_depth <= 31) {
                float_paren_mask |= (1U << paren_depth);
            }
            last_was_ident_expr = true;
            after_type_kw = false;
            after_float_type_kw = false;
            after_sv_type_kw = false;
            expecting_unary_or_operand = false;
            cmp_lhs_kind = closed_float_paren ? 4 : 0;
            after_cmp_or_arith = false;
            last_op_was_arith_or_rel = false;
            last_op_was_bitwise_or_shift = false;
            unary_bang_active = false;
            sv_cmp_done_rhs = false;
            lone_assign_eq = false;
            eq_can_double = false;
            literal_assign_pending = false;
            last_word_.clear();
        } else if (c == '[') {
            if (check_only && code_mode &&
                (!last_was_ident_expr || bracket_depth > 0 || cmp_lhs_kind == 2 || last_was_literal ||
                 is_cpp_stmt_kw_forbidden_after_expr(last_word_))) {
                return false;
            }
            ++bracket_depth;
            last_was_ident_expr = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == ']') {
            if (check_only && (bracket_depth <= 0 || last_sig_char == '[' || expecting_unary_or_operand || after_dot_or_arrow)) {
                return false;
            }
            if (bracket_depth > 0) --bracket_depth;
            last_was_ident_expr = true;
            cmp_lhs_kind = 1;
            after_cmp_or_arith = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == ';') {
            if (check_only && (ternary_depth > 0 || has_ternary_at_paren())) return false;
            if (for_paren_level == paren_depth) {
                if (check_only && (for_has_colon || for_semicolons >= 2)) return false;
                ++for_semicolons;
            }
            if (brace_depth == 0 && outer_needs_semicolon) {
                outer_needs_semicolon = false;
            }
            if (in_return_stmt) {
                in_return_stmt = false;
                if (brace_depth == fn_brace_depth && paren_depth == 0) {
                    fn_has_returned = true;
                }
            }
            if (paren_depth == 0) {
                ready_ret_kind = RET_NONE;
                pending_ret_kind = RET_NONE;
            }
            after_return_kw = false;
            after_type_kw = false;
            after_type_mod = false;
            stmt_has_assign = false;
            pending_auto_init = false;
            after_float_type_kw = false;
            after_sv_type_kw = false;
            last_was_ident_expr = false;
            last_was_literal = false;
            last_was_scalar_ident = false;
            last_was_sv_ident = false;
            last_was_member_method = false;
            expecting_unary_or_operand = false;
            after_dot_or_arrow = false;
            cmp_lhs_kind = 0;
            after_cmp_or_arith = false;
            last_op_was_arith_or_rel = false;
            last_op_was_bitwise_or_shift = false;
            unary_bang_active = false;
            sv_cmp_done_rhs = false;
            lone_assign_eq = false;
            eq_can_double = false;
            literal_assign_pending = false;
            call_paren_mask = 0;
            zero_arg_call_mask = 0;
            float_paren_mask = 0;
            bitwise_paren_mask = 0;
            pending_loop_switch = false;
            need_double_logic = '\0';
            in_sv_find_call = false;
            ternary_depth = 0;
            last_word_.clear();
        } else if (c == '.') {
            after_dot_or_arrow = true;
            last_was_ident_expr = false;
            last_was_literal = false;
            cmp_lhs_kind = 0;
            after_cmp_or_arith = false;
            unary_bang_active = false;
            sv_cmp_done_rhs = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == '>' && prev_char == '-') {
            after_dot_or_arrow = true;
            last_was_ident_expr = false;
            last_was_literal = false;
            cmp_lhs_kind = 0;
            after_cmp_or_arith = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == ':' && prev_char == ':') {
            after_scope_res = true;
            if (last_word_ == "std") after_std_scope = true;
            last_was_ident_expr = false;
            last_was_literal = false;
            lone_assign_eq = false;
            last_word_.clear();
        } else if (c == ':') {
            if (for_paren_level == paren_depth && prev_char != ':') {
                if (check_only && (for_semicolons > 0 || for_has_colon)) return false;
                for_has_colon = true;
            }
            if (prev_char != ':' && has_ternary_at_paren()) {
                if (ternary_depth > 0) --ternary_depth;
                if (paren_depth >= 0 && paren_depth < 32 && ternary_at_paren_[paren_depth] > 0) {
                    --ternary_at_paren_[paren_depth];
                }
                expecting_unary_or_operand = true;
            }
            last_was_ident_expr = false;
            last_was_literal = false;
            lone_assign_eq = false;
            last_op_was_bitwise_or_shift = false;
            if (last_word_ != "std") last_word_.clear();
        } else if (c == '<' && (after_container_type_kw || template_angle_depth > 0)) {
            ++template_angle_depth;
            after_container_type_kw = false;
            last_word_.clear();
        } else if (c == '>' && template_angle_depth > 0) {
            --template_angle_depth;
            if (template_angle_depth == 0) {
                after_type_kw = true;
                after_type_mod = true;
            }
            last_word_.clear();
        } else if ((c == '&' || c == '*') && (after_type_kw || after_type_mod) && (fn_brace_depth == 0 || !at_stmt_start())) {
            after_type_mod = true;
            after_type_kw = false;
            last_was_ident_expr = false;
            last_word_.clear();
        } else if (c == '=' || c == '!' || c == '<' || c == '>' || c == '+' || c == '-' ||
                   c == '*' || c == '/' || c == '%' || c == '&' || c == '|' || c == '^' ||
                   c == ',' || c == '?') {
            if (check_only && pending_auto_init && c != '=') {
                return false;
            }
            if (check_only && sv_cmp_done_rhs &&
                (c == '=' || c == '!' || c == '<' || c == '>' || c == '+' || c == '-' ||
                 c == '*' || c == '/' || c == '%')) {
                return false;
            }
            if (check_only && (c == '+' || c == '-' || c == '*' || c == '/' || c == '%') &&
                (cmp_lhs_kind == 2 || cmp_lhs_kind == 3)) {
                return false;
            }
            if (check_only && (c == '<' || c == '>') && cmp_lhs_kind == 3 && prev_char != '-') {
                return false;
            }
            if (check_only && (c == '%' || c == '^' || (c == '<' && prev_char == '<') || (c == '>' && prev_char == '>')) &&
                (cmp_lhs_kind == 4 || cmp_lhs_kind == 3 || cmp_lhs_kind == 2)) {
                return false;
            }
            if (check_only && ((c == '&' && prev_char != '&') || (c == '|' && prev_char != '|')) && cmp_lhs_kind == 3) {
                return false;
            }
            const bool was_lit_before_op = last_was_literal;
            const bool was_ident_before_op = last_was_ident_expr;
            if (c == '=') pending_auto_init = false;
            last_was_ident_expr = false;
            last_was_literal = false;
            if (c == '?') {
                ++ternary_depth;
                if (paren_depth >= 0 && paren_depth < 32) ++ternary_at_paren_[paren_depth];
            }
            if (c == '%' || c == '^' || (c == '<' && prev_char == '<') || (c == '>' && prev_char == '>')) {
                last_op_was_bitwise_or_shift = true;
            } else if ((c == '&' && prev_char != '&') || (c == '|' && prev_char != '|')) {
                if (cmp_lhs_kind == 4 || last_op_was_arith_or_rel || unary_bang_active) {
                    need_double_logic = c;
                }
                last_op_was_bitwise_or_shift = true;
            } else if (c == '=' || c == '!' || c == ',' || c == '?' ||
                       (c == '&' && prev_char == '&') || (c == '|' && prev_char == '|')) {
                if (need_double_logic == c) need_double_logic = '\0';
                last_op_was_bitwise_or_shift = false;
            }
            const bool is_compound_prefix =
                (c == '+' || c == '-' || c == '*' || c == '/' || c == '%' || c == '^' ||
                 (c == '&' && prev_char != '&') || (c == '|' && prev_char != '|'));
            if (is_compound_prefix) {
                compound_assign_blocked =
                    (was_lit_before_op || !was_ident_before_op || last_sig_char == ')' ||
                     (paren_depth > 0 && for_paren_level != paren_depth) ||
                     (in_ctrl_header && for_paren_level != paren_depth));
            } else {
                compound_assign_blocked = false;
            }
            if ((c == '+' || c == '-') && prev_char != c) {
                post_inc_dec_ok = (was_ident_before_op && !was_lit_before_op);
            } else if (!((c == '+' && prev_char == '+') || (c == '-' && prev_char == '-'))) {
                post_inc_dec_ok = false;
            }
            if (c == '=' && prev_char != '=' && prev_char != '!' && prev_char != '<' && prev_char != '>' &&
                prev_char != '+' && prev_char != '-' && prev_char != '*' && prev_char != '/' &&
                prev_char != '%' && prev_char != '&' && prev_char != '|' && prev_char != '^') {
                lone_assign_eq = true;
                stmt_has_assign = true;
                eq_can_double = true;
                literal_assign_pending = was_lit_before_op;
            } else {
                lone_assign_eq = false;
                eq_can_double = false;
                literal_assign_pending = false;
            }
            if (c == '+' || c == '-' || c == '*' || c == '/' || c == '%' || c == '<' || c == '>') {
                last_op_was_arith_or_rel = true;
            } else if (c == '=' && (prev_char == '<' || prev_char == '>' || prev_char == '+' || prev_char == '-')) {
                last_op_was_arith_or_rel = true;
            } else if (c != '!') {
                last_op_was_arith_or_rel = false;
            }
            if ((c == '+' && prev_char == '+') || (c == '-' && prev_char == '-')) {
                expecting_unary_or_operand = !post_inc_dec_ok;
                post_inc_dec_ok = false;
            } else if (c == '+' || c == '-' || c == '*' || c == '/' || c == '%' || c == '^' ||
                       c == '=' || c == '!' || c == '<' || c == '>' || c == '&' || c == '|' ||
                       c == ',' || c == '?') {
                expecting_unary_or_operand = true;
            }
            if (c == '!') {
                bang_can_eq = was_ident_before_op;
                unary_bang_active = true;
                sv_cmp_done_rhs = false;
            } else {
                bang_can_eq = false;
                unary_bang_active = false;
                if (c == '&' || c == '|' || c == ',' || c == '?') {
                    cmp_lhs_kind = 0;
                    after_cmp_or_arith = false;
                    last_op_was_arith_or_rel = false;
                    sv_cmp_done_rhs = false;
                } else {
                    after_cmp_or_arith = true;
                }
            }
            after_type_mod = ((c == '&' || c == '*') && (after_type_kw || after_type_mod));
            after_type_kw = false;
            after_float_type_kw = false;
            if (!after_type_mod) after_sv_type_kw = false;
            last_word_.clear();
        } else if (!std::isspace(static_cast<unsigned char>(c))) {
            lone_assign_eq = false;
            eq_can_double = false;
            literal_assign_pending = false;
            compound_assign_blocked = false;
            post_inc_dec_ok = false;
        } else {
            eq_can_double = false;
            literal_assign_pending = false;
            compound_assign_blocked = false;
            post_inc_dec_ok = false;
        }

        if (!std::isspace(static_cast<unsigned char>(c))) {
            last_sig_char = c;
        }
        prev_char = c;
        return true;
    }

public:
    void feed(std::string_view chunk, const CppPromptSymbols* syms = nullptr) noexcept {
        for (char c : chunk) {
            (void)step_char(c, syms, false);
        }
    }

    [[nodiscard]] bool would_break_syntax(std::string_view candidate, const CppPromptSymbols* syms = nullptr) const noexcept {
        SyntaxAutomatonState copy = *this;
        for (char c : candidate) {
            if (!copy.step_char(c, syms, true)) {
                return true;
            }
        }
        if (copy.code_mode && (copy.after_type_kw || copy.after_type_mod) && !copy.after_dot_or_arrow && !copy.tail_ident_.empty()) {
            const std::string_view w = copy.tail_ident_;
            if (syms != nullptr) {
                static constexpr std::string_view kAllowedLocalDecls[] = {
                    "v", "res", "tmp", "idx", "cnt", "val"
                };
                bool decl_ok = false;
                for (std::string_view ld : kAllowedLocalDecls) {
                    if (ld.size() >= w.size() && ld.compare(0, w.size(), w) == 0) {
                        decl_ok = true;
                        break;
                    }
                }
                if (!decl_ok) return true;
            } else {
                const bool bad_kw = is_type_keyword_or_spec(w) ||
                                    is_cpp_stmt_kw_forbidden_after_expr(w) ||
                                    is_cpp_literal_or_expr_kw(w) ||
                                    w == "and" || w == "or" || w == "not" || w == "xor" ||
                                    w == "volatile" || w == "std";
                if (bad_kw) return true;
            }
        }
        if (copy.code_mode && copy.brace_depth == 1 && copy.outer_needs_semicolon &&
            copy.fn_brace_depth == 0 && copy.at_stmt_start() && !copy.tail_ident_.empty()) {
            const std::string_view w = copy.tail_ident_;
            if (w == "if" || w == "for" || w == "while" || w == "switch" ||
                w == "return" || w == "else" || w == "break" || w == "continue" ||
                is_cpp_literal_or_expr_kw(w) ||
                std::isdigit(static_cast<unsigned char>(w[0]))) {
                return true;
            }
        }
        if (copy.code_mode && copy.paren_depth > 0 && !copy.tail_ident_.empty()) {
            const std::string_view w = copy.tail_ident_;
            if (w == "return" || w == "if" || w == "for" || w == "while" || w == "switch" ||
                w == "do" || w == "case" || w == "default" || w == "break" || w == "continue" ||
                w == "else" || w == "struct" || w == "class" || w == "enum" || w == "using" ||
                w == "static" || w == "constexpr" || w == "consteval" || w == "template") {
                return true;
            }
        }
        if (copy.code_mode && copy.fn_brace_depth > 0 && !copy.tail_ident_.empty()) {
            const std::string_view w = copy.tail_ident_;
            if (w == "struct" || w == "class" || w == "enum" || w == "namespace" ||
                w == "template" || w == "alignas" || w == "typedef" || w == "using") {
                return true;
            }
            if ((w == "break" || w == "continue") && copy.loop_switch_depth == 0) {
                return true;
            }
            if (copy.is_recorded_float_var(w) && (copy.last_op_was_bitwise_or_shift || copy.bitwise_paren_mask != 0U)) {
                return true;
            }
        }
        return false;
    }
};

/**
 * Runtime loader and governed generator operating on zero-copy mmap .rvlm binaries.
 */
class RavenGenerativeEngine {
private:
    Raven::Hardware::MappedReadOnlyBin mapped_;
    const RvlmHeader* hdr_{nullptr};
    const RvlmContextEntry* contexts_{nullptr};
    const RvlmEdge* edges_{nullptr};

    std::vector<std::string_view> id_to_str_;
    std::unordered_map<std::string_view, uint16_t, TransparentViewHash, std::equal_to<>> str_to_id_;
    size_t max_token_len_{1};

    std::vector<AstPatternView> ast_patterns_;
    std::vector<float> unigram_probs_;
    std::vector<std::vector<float>> domain_unigram_probs_;
    std::vector<uint32_t> heap_banned_tokens_;
    std::vector<uint32_t> dengue_banned_tokens_;
    std::vector<std::string> norm_compact_tokens_;
    std::vector<std::vector<std::string_view>> token_idents_;
    std::vector<uint32_t> close_brace_tokens_;
    uint32_t close_struct_token_{0};
    uint32_t tok_semi_{0};
    uint32_t tok_space_{0};
    uint32_t tok_return_{0};
    uint32_t tok_false_{0};
    uint32_t tok_true_{0};
    uint32_t tok_zero_{0};

    const RvnnSectionHeader* rvnn_hdr_{nullptr};
    const float* rvnn_tok_emb_{nullptr};
    const float* rvnn_out_emb_{nullptr};
    const float* rvnn_dom_bias_{nullptr};

    const RvnnV2Config* rvnn_v2_cfg_{nullptr};
    const float* rvnn_v2_tok_emb_{nullptr};
    const float* rvnn_v2_dom_emb_{nullptr};
    const float* rvnn_v2_w1_{nullptr};
    const float* rvnn_v2_b1_{nullptr};
    const float* rvnn_v2_w2_{nullptr};
    const float* rvnn_v2_b2_{nullptr};
    const float* rvnn_v2_out_emb_{nullptr};
    const float* rvnn_v2_out_bias_{nullptr};

    Raven::TransformerV3::TransformerV3View rvt3_{};

    static bool is_ident_start_ch(unsigned char c) noexcept {
        return std::isalpha(c) != 0 || c == '_';
    }

    static bool is_ident_body_ch(unsigned char c) noexcept {
        return std::isalnum(c) != 0 || c == '_';
    }

    static const std::vector<std::string_view>& standard_cpp_bare_idents() noexcept {
        static const std::vector<std::string_view> kBareStd = {
            "alignas", "alignof", "and", "auto", "bool", "break", "case", "char", "class",
            "const", "constexpr", "consteval", "continue", "decltype", "default", "do", "double",
            "else", "false", "float", "for", "if",
            "int", "long", "mutable", "noexcept", "not", "nullptr",
            "or", "override", "private", "protected", "public", "return", "short", "signed", "sizeof",
            "static", "static_assert", "static_cast", "struct", "switch", "template", "this",
            "true", "typename", "unsigned", "void",
            "while", "std", "size_t", "ptrdiff_t", "uint8_t", "uint16_t", "uint32_t",
            "uint64_t", "int8_t", "int16_t", "int32_t", "int64_t", "uintptr_t"
        };
        return kBareStd;
    }

    static const std::vector<std::string_view>& standard_cpp_std_idents() noexcept {
        static const std::vector<std::string_view> kStdNs = {
            "string", "string_view", "vector", "array", "span", "atomic",
            "memory_order_relaxed", "memory_order_acquire", "memory_order_release",
            "memory_order_seq_cst", "min", "max", "clamp", "tolower", "toupper",
            "isalnum", "isalpha", "isdigit", "isspace", "memcpy", "memset", "npos"
        };
        return kStdNs;
    }

    static const std::vector<std::string_view>& standard_cpp_member_idents() noexcept {
        static const std::vector<std::string_view> kMembers = {
            "empty", "size", "length", "data", "begin", "end", "front", "back",
            "push_back", "emplace_back", "clear", "reserve", "resize", "find",
            "rfind", "substr", "append", "assign", "c_str"
        };
        return kMembers;
    }

    static bool is_in_list(std::string_view id, const std::vector<std::string_view>& list) noexcept {
        for (std::string_view item : list) {
            if (item == id) return true;
        }
        return false;
    }

    static bool has_prefix_in_list(std::string_view pref, const std::vector<std::string_view>& list) noexcept {
        for (std::string_view item : list) {
            if (item.size() >= pref.size() && item.substr(0, pref.size()) == pref) return true;
        }
        return false;
    }

    static bool is_lit_suffix(std::string_view id) noexcept {
        return id == "U" || id == "u" || id == "L" || id == "LL" || id == "ULL" || id == "ull" || id == "f";
    }

    static bool is_lit_suffix_prefix(std::string_view id) noexcept {
        static constexpr std::string_view kSufs[] = {"U", "u", "L", "LL", "ULL", "ull", "f"};
        for (std::string_view s : kSufs) {
            if (s.size() >= id.size() && s.compare(0, id.size(), id) == 0) return true;
        }
        return false;
    }

    static bool is_standard_cpp_ident(std::string_view id) noexcept {
        return is_in_list(id, standard_cpp_bare_idents());
    }

    static const std::vector<std::string_view>& standard_cpp_expr_idents() noexcept {
        static const std::vector<std::string_view> kExprStd = {
            "true", "false", "nullptr", "this"
        };
        return kExprStd;
    }

    static bool is_valid_cpp_number_token(std::string_view id, bool allow_prefix = false) noexcept {
        if (id.empty() || !std::isdigit(static_cast<unsigned char>(id[0]))) return false;
        size_t i = 0;
        bool hex = false, bin = false, oct = false;
        if (id.size() >= 2 && id[0] == '0' && (id[1] == 'x' || id[1] == 'X')) {
            if (!allow_prefix && id.size() < 3) return false;
            hex = true;
            i = 2;
        } else if (id.size() >= 2 && id[0] == '0' && (id[1] == 'b' || id[1] == 'B')) {
            if (!allow_prefix && id.size() < 3) return false;
            bin = true;
            i = 2;
        } else if (id.size() >= 2 && id[0] == '0' && std::isdigit(static_cast<unsigned char>(id[1]))) {
            oct = true;
            i = 1;
        }
        size_t digits = 0;
        while (i < id.size()) {
            const unsigned char ch = static_cast<unsigned char>(id[i]);
            if (bin) {
                if (ch == '0' || ch == '1') { ++i; ++digits; }
                else if (std::isdigit(ch)) return false;
                else break;
            } else if (oct) {
                if (ch >= '0' && ch <= '7') { ++i; ++digits; }
                else if (ch == '8' || ch == '9') return false; // Invalid octal digit (e.g. 00114691, 08, 09)
                else break;
            } else if (hex) {
                if (std::isxdigit(ch)) { ++i; ++digits; }
                else break;
            } else {
                if (std::isdigit(ch)) { ++i; ++digits; }
                else break;
            }
        }
        if (!allow_prefix && (hex || bin) && digits == 0) return false;
        if (i == id.size()) return true;
        return allow_prefix ? is_lit_suffix_prefix(id.substr(i)) : is_lit_suffix(id.substr(i));
    }

    static bool is_allowed_local_decl_name(std::string_view id) noexcept {
        return id == "v" || id == "res" || id == "tmp" || id == "idx" || id == "cnt";
    }

    static bool is_allowed_local_decl_prefix(std::string_view pref) noexcept {
        static constexpr std::string_view kAllowed[] = {"v", "res", "tmp", "idx", "cnt"};
        for (std::string_view ld : kAllowed) {
            if (ld.size() >= pref.size() && ld.compare(0, pref.size(), pref) == 0) return true;
        }
        return false;
    }

    static bool is_allowed_ident_chain(std::string_view active_prefix,
                                       std::string_view cand,
                                       const SyntaxAutomatonState& syn,
                                       const CppPromptSymbols& syms,
                                       bool tail_is_digit = false) noexcept {
        std::string cur(active_prefix);
        bool dot_ctx = syn.after_dot_or_arrow;
        bool std_ctx = syn.after_std_scope;
        bool sv_ctx = syn.last_was_sv_ident;
        bool val_expr_ctx = syn.in_value_expr_ctx();
        bool decl_word_ctx = syn.after_type_kw && !syn.after_dot_or_arrow;
        bool digit_ctx = tail_is_digit;
        std::string prev_word = syn.last_word_;

        auto check_full = [&](std::string_view id) -> bool {
            if (id.empty()) return true;
            if (!is_ident_start_ch(static_cast<unsigned char>(id[0]))) {
                return is_valid_cpp_number_token(id);
            }
            if (digit_ctx) {
                return is_lit_suffix(id);
            }
            if (dot_ctx) {
                if (sv_ctx) return SyntaxAutomatonState::is_sv_const_member(id);
                return is_in_list(id, standard_cpp_member_idents()) ||
                       syms.all_scope.find(std::string(id)) != syms.all_scope.end();
            }
            if (std_ctx) {
                if (val_expr_ctx) return false;
                return is_in_list(id, standard_cpp_std_idents()) ||
                       is_in_list(id, standard_cpp_bare_idents());
            }
            if (decl_word_ctx && is_allowed_local_decl_name(id)) {
                return true;
            }
            if (val_expr_ctx) {
                return is_in_list(id, standard_cpp_expr_idents()) ||
                       syms.param_or_field_vars.find(std::string(id)) != syms.param_or_field_vars.end();
            }
            return is_in_list(id, standard_cpp_bare_idents()) ||
                   syms.all_scope.find(std::string(id)) != syms.all_scope.end();
        };

        auto check_pref = [&](std::string_view pref) -> bool {
            if (pref.empty()) return true;
            if (!is_ident_start_ch(static_cast<unsigned char>(pref[0]))) {
                return is_valid_cpp_number_token(pref, true);
            }
            if (digit_ctx) {
                return std::string_view("ULL").substr(0, std::min<size_t>(pref.size(), 3)) == pref ||
                       pref == "u" || pref == "L" || pref == "LL" || pref == "f";
            }
            if (dot_ctx) {
                if (sv_ctx) return SyntaxAutomatonState::is_sv_const_member_prefix(pref);
                if (has_prefix_in_list(pref, standard_cpp_member_idents())) return true;
                for (const std::string& lid : syms.all_scope) {
                    if (lid.size() >= pref.size() && lid.compare(0, pref.size(), pref) == 0) return true;
                }
                return false;
            }
            if (std_ctx) {
                if (val_expr_ctx) return false;
                return has_prefix_in_list(pref, standard_cpp_std_idents()) ||
                       has_prefix_in_list(pref, standard_cpp_bare_idents());
            }
            if (decl_word_ctx && is_allowed_local_decl_prefix(pref)) {
                return true;
            }
            if (val_expr_ctx) {
                // Only whole expression keywords (true/false/nullptr/this) or declared prompt variables
                if (is_in_list(pref, standard_cpp_expr_idents())) return true;
                for (const std::string& vid : syms.param_or_field_vars) {
                    if ((syn.last_op_was_bitwise_or_shift || syn.bitwise_paren_mask != 0U) &&
                        syn.is_recorded_float_var(vid)) {
                        continue;
                    }
                    if (vid.size() >= pref.size() && vid.compare(0, pref.size(), pref) == 0) return true;
                }
                return false;
            }
            if (has_prefix_in_list(pref, standard_cpp_bare_idents())) return true;
            for (const std::string& lid : syms.all_scope) {
                if ((syn.last_op_was_bitwise_or_shift || syn.bitwise_paren_mask != 0U) &&
                    syn.is_recorded_float_var(lid)) {
                    continue;
                }
                if (lid.size() >= pref.size() && lid.compare(0, pref.size(), pref) == 0) return true;
            }
            return false;
        };

        char prev_c = '\0';
        for (unsigned char c : cand) {
            if (is_ident_body_ch(c)) {
                if (cur.empty() && std::isdigit(c)) {
                    digit_ctx = true;
                } else if (cur.empty() && is_ident_start_ch(c) && std::isdigit(static_cast<unsigned char>(prev_c))) {
                    digit_ctx = true;
                }
                cur.push_back(static_cast<char>(c));
                if (cur.size() > 64U) return false;
            } else {
                if (!cur.empty()) {
                    if (!check_full(cur)) return false;
                    prev_word = cur;
                    if (prev_word == "return") val_expr_ctx = true;
                    decl_word_ctx = SyntaxAutomatonState::is_type_keyword_or_spec(cur);
                    cur.clear();
                    dot_ctx = false;
                    std_ctx = false;
                    sv_ctx = (syms.sv_vars.find(prev_word) != syms.sv_vars.end());
                    digit_ctx = false;
                }
                if (c == '.') {
                    dot_ctx = true;
                } else if (c == '>' && prev_c == '-') {
                    dot_ctx = true;
                } else if (c == ':' && prev_c == ':') {
                    if (prev_word == "std") std_ctx = true;
                } else if (c == ';') {
                    dot_ctx = false;
                    std_ctx = false;
                    sv_ctx = false;
                    digit_ctx = false;
                    val_expr_ctx = false;
                } else if (c == '!' || c == '=' || c == '&' || c == '|' || c == '(') {
                    dot_ctx = false;
                    std_ctx = false;
                    if (c != ':') sv_ctx = false;
                    digit_ctx = false;
                    if (c == '!' || c == '=' || c == '&' || c == '|') val_expr_ctx = true;
                } else if (!std::isspace(c)) {
                    dot_ctx = false;
                    std_ctx = false;
                    if (c != ':') sv_ctx = false;
                    digit_ctx = false;
                }
            }
            prev_c = static_cast<char>(c);
        }
        if (!cur.empty() && !check_pref(cur)) return false;
        return true;
    }

    static CppPromptSymbols parse_cpp_prompt_symbols(std::string_view code) {
        CppPromptSymbols syms;
        std::vector<std::string> tokens;
        size_t i = 0;
        while (i < code.size()) {
            const unsigned char c = static_cast<unsigned char>(code[i]);
            if (is_ident_start_ch(c)) {
                size_t j = i + 1;
                while (j < code.size() && is_ident_body_ch(static_cast<unsigned char>(code[j]))) ++j;
                const std::string word(code.substr(i, j - i));
                syms.all_scope.insert(word);
                tokens.push_back(word);
                i = j;
            } else if (c == '(' || c == '{' || c == ';' || c == ':' || c == '=' || c == ',' ||
                       c == '<' || c == '>' || c == '&' || c == '*' || c == '[' || c == ']') {
                tokens.emplace_back(1, static_cast<char>(c));
                ++i;
            } else {
                ++i;
            }
        }
        int ang_nest = 0;
        for (size_t t = 0; t < tokens.size(); ++t) {
            const std::string& w = tokens[t];
            if (w == "<") { ++ang_nest; continue; }
            if (w == ">") { if (ang_nest > 0) --ang_nest; continue; }
            if ((w == "struct" || w == "class" || w == "enum") && t + 1 < tokens.size() &&
                is_ident_start_ch(static_cast<unsigned char>(tokens[t + 1][0]))) {
                syms.struct_names.insert(tokens[t + 1]);
            } else if ((w == "vector" || w == "span" || w == "array") && ang_nest == 0 && t + 1 < tokens.size()) {
                size_t nxt = t + 1;
                if (nxt < tokens.size() && tokens[nxt] == "<") {
                    int dep = 1;
                    ++nxt;
                    while (nxt < tokens.size() && dep > 0) {
                        if (tokens[nxt] == "<") ++dep;
                        else if (tokens[nxt] == ">") --dep;
                        ++nxt;
                    }
                }
                while (nxt < tokens.size() && (tokens[nxt] == "const" || tokens[nxt] == "&" || tokens[nxt] == "*")) ++nxt;
                if (nxt < tokens.size() && is_ident_start_ch(static_cast<unsigned char>(tokens[nxt][0]))) {
                    const std::string& vn = tokens[nxt];
                    if (nxt + 1 < tokens.size() && tokens[nxt + 1] == "(") {
                        syms.fn_names.insert(vn);
                    } else if (!SyntaxAutomatonState::is_type_keyword_or_spec(vn) && vn != "noexcept") {
                        syms.container_vars.insert(vn);
                        syms.param_or_field_vars.insert(vn);
                    }
                }
            } else if ((w == "string_view" || w == "string") && ang_nest == 0 && t + 1 < tokens.size()) {
                size_t nxt = t + 1;
                while (nxt < tokens.size() && (tokens[nxt] == "const" || tokens[nxt] == "&")) ++nxt;
                if (nxt < tokens.size() && is_ident_start_ch(static_cast<unsigned char>(tokens[nxt][0]))) {
                    const std::string& vn = tokens[nxt];
                    if (t + 2 < tokens.size() && tokens[t + 2] == "(") {
                        syms.fn_names.insert(vn);
                    } else if (nxt + 1 < tokens.size() && tokens[nxt + 1] == "(") {
                        syms.fn_names.insert(vn);
                    } else if (!SyntaxAutomatonState::is_type_keyword_or_spec(vn) && vn != "noexcept") {
                        syms.sv_vars.insert(vn);
                        syms.param_or_field_vars.insert(vn);
                    }
                }
            } else if (ang_nest == 0 && SyntaxAutomatonState::is_type_keyword_or_spec(w) && w != "void" && t + 1 < tokens.size()) {
                size_t nxt = t + 1;
                bool saw_ptr = false;
                while (nxt < tokens.size() && (tokens[nxt] == "const" || tokens[nxt] == "&" || tokens[nxt] == "*")) {
                    if (tokens[nxt] == "*") saw_ptr = true;
                    ++nxt;
                }
                if (nxt < tokens.size()) {
                    const std::string& vn = tokens[nxt];
                    if (is_ident_start_ch(static_cast<unsigned char>(vn[0])) &&
                        !SyntaxAutomatonState::is_type_keyword_or_spec(vn) && vn != "std") {
                        if (nxt + 1 < tokens.size() && tokens[nxt + 1] == "(") {
                            syms.fn_names.insert(vn);
                        } else if (saw_ptr) {
                            syms.ptr_vars.insert(vn);
                            syms.param_or_field_vars.insert(vn);
                        } else {
                            syms.scalar_vars.insert(vn);
                            syms.param_or_field_vars.insert(vn);
                        }
                    }
                }
            }
        }
        return syms;
    }

    static void merge_cpp_prompt_symbols(CppPromptSymbols& dst, const CppPromptSymbols& src) {
        for (const auto& s : src.all_scope) dst.all_scope.insert(s);
        for (const auto& s : src.scalar_vars) dst.scalar_vars.insert(s);
        for (const auto& s : src.sv_vars) dst.sv_vars.insert(s);
        for (const auto& s : src.container_vars) dst.container_vars.insert(s);
        for (const auto& s : src.ptr_vars) dst.ptr_vars.insert(s);
        for (const auto& s : src.struct_names) dst.struct_names.insert(s);
        for (const auto& s : src.fn_names) dst.fn_names.insert(s);
        for (const auto& s : src.param_or_field_vars) dst.param_or_field_vars.insert(s);
    }

    static std::vector<std::string_view> extract_identifiers_from_sv(std::string_view sv) {
        std::vector<std::string_view> out;
        size_t i = 0;
        while (i < sv.size()) {
            const unsigned char c = static_cast<unsigned char>(sv[i]);
            if (is_ident_start_ch(c) && (i == 0 || !is_ident_body_ch(static_cast<unsigned char>(sv[i - 1])))) {
                size_t j = i + 1;
                while (j < sv.size() && is_ident_body_ch(static_cast<unsigned char>(sv[j]))) ++j;
                if (j - i >= 2U) {
                    out.push_back(sv.substr(i, j - i));
                }
                i = j;
            } else {
                ++i;
            }
        }
        return out;
    }

    static std::string to_lower_ascii(std::string_view sv) {
        std::string s;
        s.reserve(sv.size());
        for (unsigned char c : sv) {
            s.push_back(static_cast<char>(std::tolower(c)));
        }
        return s;
    }

    static char fold_leet_char(unsigned char c) noexcept {
        switch (c) {
            case '4': case '@': return 'a';
            case '3':           return 'e';
            case '1': case '!': return 'i';
            case '0':           return 'o';
            case '5': case '$': return 's';
            case '7':           return 't';
            default:            return static_cast<char>(std::tolower(c));
        }
    }

    static std::string normalize_obfuscation(std::string_view sv, bool strip_separators) {
        std::string out;
        out.reserve(sv.size());
        for (size_t i = 0; i < sv.size();) {
            const unsigned char c = static_cast<unsigned char>(sv[i]);
            // UTF-8 BOM (EF BB BF) & zero-width chars (E2 80 8B..8F / E2 80 AC..AE)
            if (c == 0xEF && i + 2 < sv.size() &&
                static_cast<unsigned char>(sv[i + 1]) == 0xBB &&
                static_cast<unsigned char>(sv[i + 2]) == 0xBF) {
                i += 3;
                continue;
            }
            if (c == 0xE2 && i + 2 < sv.size() &&
                static_cast<unsigned char>(sv[i + 1]) == 0x80 &&
                static_cast<unsigned char>(sv[i + 2]) >= 0x8B &&
                static_cast<unsigned char>(sv[i + 2]) <= 0x8F) {
                i += 3;
                continue;
            }
            if (c == 0xC2 && i + 1 < sv.size() && static_cast<unsigned char>(sv[i + 1]) == 0xAD) {
                i += 2;
                continue;
            }
            if (c == 0xC3 && i + 1 < sv.size()) {
                const unsigned char n = static_cast<unsigned char>(sv[i + 1]);
                char mapped = '\0';
                switch (n) {
                    case 0xA1: case 0x81: mapped = 'a'; break;
                    case 0xA9: case 0x89: mapped = 'e'; break;
                    case 0xAD: case 0x8D: mapped = 'i'; break;
                    case 0xB3: case 0x93: mapped = 'o'; break;
                    case 0xBA: case 0x9A: case 0xBC: case 0x9C: mapped = 'u'; break;
                    case 0xB1: case 0x91: mapped = 'n'; break;
                    default: break;
                }
                if (mapped != '\0') {
                    out.push_back(mapped);
                    i += 2;
                    continue;
                }
            }
            ++i;
            if (c >= 0x80) continue;
            const char f = fold_leet_char(c);
            if (std::isalnum(static_cast<unsigned char>(f))) {
                out.push_back(f);
            } else if (!strip_separators) {
                out.push_back(' ');
            }
        }
        return out;
    }

    static bool contains_banned_aine_normalized(std::string_view compact_norm) noexcept {
        static constexpr std::string_view kBannedAines[] = {
            "metamizol", "dipirona", "ibuprofeno", "diclofenaco",
            "naproxeno", "ketorolaco", "piroxicam", "meloxicam", "aspirina"
        };
        for (std::string_view b : kBannedAines) {
            if (compact_norm.find(b) != std::string_view::npos) return true;
        }
        return false;
    }

    static bool looks_like_explicit_code_decl(std::string_view prompt) noexcept {
        const std::string low = to_lower_ascii(prompt);
        const bool starts_imperative =
            low.rfind("genera ", 0) == 0 || low.rfind("crea ", 0) == 0 ||
            low.rfind("necesito ", 0) == 0 || low.rfind("implementa ", 0) == 0 ||
            low.rfind("escribe ", 0) == 0 || low.rfind("auditar ", 0) == 0 ||
            low.rfind("write ", 0) == 0 || low.rfind("create ", 0) == 0 ||
            low.rfind("build ", 0) == 0 || low.rfind("implement ", 0) == 0 ||
            low.rfind("generate ", 0) == 0 || low.rfind("make ", 0) == 0 ||
            low.rfind("run ", 0) == 0 || low.rfind("design ", 0) == 0;
        if (starts_imperative) return false;
        const bool has_scope_open = (prompt.find('{') != std::string_view::npos ||
                                     prompt.find(";\n") != std::string_view::npos ||
                                     prompt.find("#include") != std::string_view::npos);
        const bool has_decl_kw = (low.find("bool ") != std::string_view::npos ||
                                  low.find("void ") != std::string_view::npos ||
                                  low.find("int ") != std::string_view::npos ||
                                  low.find("double ") != std::string_view::npos ||
                                  low.find("float ") != std::string_view::npos ||
                                  low.find("auto ") != std::string_view::npos ||
                                  low.find("inline ") != std::string_view::npos ||
                                  low.find("static ") != std::string_view::npos ||
                                  low.find("namespace ") != std::string_view::npos ||
                                  low.find("uint") != std::string_view::npos ||
                                  low.find("size_t ") != std::string_view::npos ||
                                  low.find("struct ") != std::string_view::npos ||
                                  low.find("class ") != std::string_view::npos ||
                                  low.find("template ") != std::string_view::npos ||
                                  low.find("constexpr ") != std::string_view::npos ||
                                  low.find("#include") != std::string_view::npos);
        return has_scope_open && has_decl_kw;
    }

    bool parse_binary_views() noexcept {
        if (!mapped_.is_open() || mapped_.size() < sizeof(RvlmHeader)) return false;
        const uint8_t* base = mapped_.data();
        hdr_ = reinterpret_cast<const RvlmHeader*>(base);

        if (hdr_->magic != RVLM_MAGIC || hdr_->version != RVLM_VERSION) return false;
        if (hdr_->file_size != mapped_.size() || hdr_->vocab_size < 257U) return false;
        if (hdr_->offset_contexts < sizeof(RvlmHeader) ||
            hdr_->offset_edges < hdr_->offset_contexts ||
            hdr_->offset_ast < hdr_->offset_edges ||
            hdr_->offset_ast > hdr_->file_size) {
            return false;
        }

        const uint64_t calc_cksum = fnv1a_bytes(base + sizeof(RvlmHeader), static_cast<size_t>(hdr_->file_size - sizeof(RvlmHeader)));
        if (calc_cksum != hdr_->checksum_fnv1a) return false;

        // Parse embedded token table right after 64-byte header
        id_to_str_.assign(hdr_->vocab_size, std::string_view{});
        str_to_id_.clear();
        str_to_id_.reserve(hdr_->vocab_size);
        max_token_len_ = 1;

        uint64_t off = sizeof(RvlmHeader);
        for (uint32_t i = 0; i < hdr_->vocab_size; ++i) {
            if (off + 4ULL > hdr_->offset_contexts) return false;
            uint16_t id = 0;
            uint16_t len = 0;
            std::memcpy(&id, base + off, 2);
            std::memcpy(&len, base + off + 2, 2);
            off += 4ULL;
            if (id >= hdr_->vocab_size || off + len > hdr_->offset_contexts) return false;
            std::string_view tok(reinterpret_cast<const char*>(base + off), len);
            off += len;
            id_to_str_[id] = tok;
            if (id >= TOK_CUSTOM_START) {
                str_to_id_[tok] = id;
                if (len > max_token_len_) max_token_len_ = len;
            }
        }

        const uint64_t ctx_bytes = static_cast<uint64_t>(hdr_->num_contexts) * sizeof(RvlmContextEntry);
        const uint64_t edge_bytes = static_cast<uint64_t>(hdr_->num_edges) * sizeof(RvlmEdge);
        if (hdr_->offset_contexts + ctx_bytes > hdr_->offset_edges) return false;
        if (hdr_->offset_edges + edge_bytes > hdr_->offset_ast) return false;

        contexts_ = reinterpret_cast<const RvlmContextEntry*>(base + hdr_->offset_contexts);
        edges_ = reinterpret_cast<const RvlmEdge*>(base + hdr_->offset_edges);

        // Parse AST Intent blueprints (Via A)
        ast_patterns_.clear();
        uint64_t aoff = hdr_->offset_ast;
        for (uint32_t i = 0; i < hdr_->num_ast_patterns; ++i) {
            if (aoff + 12ULL > hdr_->file_size) return false;
            uint8_t dom = base[aoff];
            uint32_t cflags = 0;
            uint16_t tag_len = 0;
            uint32_t code_len = 0;
            std::memcpy(&cflags, base + aoff + 1, 4);
            std::memcpy(&tag_len, base + aoff + 5, 2);
            std::memcpy(&code_len, base + aoff + 7, 4);
            aoff += 11ULL;
            if (aoff + tag_len + code_len > hdr_->file_size) return false;
            AstPatternView pat;
            pat.domain = dom;
            pat.constraint_flags = cflags;
            pat.intent_tag = std::string_view(reinterpret_cast<const char*>(base + aoff), tag_len);
            pat.prefix_code = std::string_view(reinterpret_cast<const char*>(base + aoff + tag_len), code_len);
            aoff += tag_len + code_len;
            ast_patterns_.push_back(pat);
        }

        rvnn_hdr_ = nullptr;
        rvnn_tok_emb_ = nullptr;
        rvnn_out_emb_ = nullptr;
        rvnn_dom_bias_ = nullptr;
        rvnn_v2_cfg_ = nullptr;
        rvnn_v2_tok_emb_ = nullptr;
        rvnn_v2_dom_emb_ = nullptr;
        rvnn_v2_w1_ = nullptr;
        rvnn_v2_b1_ = nullptr;
        rvnn_v2_w2_ = nullptr;
        rvnn_v2_b2_ = nullptr;
        rvnn_v2_out_emb_ = nullptr;
        rvnn_v2_out_bias_ = nullptr;
        rvt3_ = {};
        uint64_t next_sec_off = aoff;
        if ((hdr_->flags & RVLM_FLAG_NEURAL_HEAD) != 0U) {
            const uint64_t noff = (aoff + 63ULL) & ~63ULL;
            if (noff + sizeof(RvnnSectionHeader) <= hdr_->file_size) {
                const auto* nh = reinterpret_cast<const RvnnSectionHeader*>(base + noff);
                if (nh->magic == RVNN_MAGIC && nh->vocab_size == hdr_->vocab_size && nh->embed_dim == RVNN_DIM) {
                    const uint64_t emb_floats = static_cast<uint64_t>(hdr_->vocab_size) * RVNN_DIM;
                    const uint64_t dom_floats = 4ULL * RVNN_DIM;
                    const uint64_t total_need = sizeof(RvnnSectionHeader) + ((2ULL * emb_floats + dom_floats) * sizeof(float));
                    if (noff + total_need <= hdr_->file_size) {
                        rvnn_hdr_ = nh;
                        const float* fbase = reinterpret_cast<const float*>(base + noff + sizeof(RvnnSectionHeader));
                        rvnn_tok_emb_ = fbase;
                        rvnn_out_emb_ = fbase + emb_floats;
                        rvnn_dom_bias_ = fbase + (2ULL * emb_floats);
                        next_sec_off = noff + total_need;
                    }
                } else if (nh->magic == RVNN_MAGIC && nh->vocab_size == hdr_->vocab_size &&
                           nh->embed_dim == RVNN_V2_H2_DIM &&
                           noff + sizeof(RvnnSectionHeader) + sizeof(RvnnV2Config) <= hdr_->file_size) {
                    const auto* cfg = reinterpret_cast<const RvnnV2Config*>(base + noff + sizeof(RvnnSectionHeader));
                    if (cfg->magic == RVNN_V2_MAGIC && cfg->e_dim > 0U && cfg->in_dim > 0U &&
                        cfg->h1_dim > 0U && cfg->h2_dim == nh->embed_dim) {
                        const uint64_t V64 = hdr_->vocab_size;
                        const uint64_t n_tok = V64 * cfg->e_dim;
                        const uint64_t n_dom = 4ULL * cfg->e_dim;
                        const uint64_t n_w1  = static_cast<uint64_t>(cfg->h1_dim) * cfg->in_dim;
                        const uint64_t n_b1  = cfg->h1_dim;
                        const uint64_t n_w2  = static_cast<uint64_t>(cfg->h2_dim) * cfg->h1_dim;
                        const uint64_t n_b2  = cfg->h2_dim;
                        const uint64_t n_out = V64 * cfg->h2_dim;
                        const uint64_t n_ob  = V64;
                        const uint64_t total_floats = n_tok + n_dom + n_w1 + n_b1 + n_w2 + n_b2 + n_out + n_ob;
                        const uint64_t total_need = sizeof(RvnnSectionHeader) + sizeof(RvnnV2Config) +
                                                    total_floats * sizeof(float);
                        if (noff + total_need <= hdr_->file_size) {
                            rvnn_hdr_ = nh;
                            rvnn_v2_cfg_ = cfg;
                            const float* f = reinterpret_cast<const float*>(
                                base + noff + sizeof(RvnnSectionHeader) + sizeof(RvnnV2Config));
                            rvnn_v2_tok_emb_ = f; f += n_tok;
                            rvnn_v2_dom_emb_ = f; f += n_dom;
                            rvnn_v2_w1_      = f; f += n_w1;
                            rvnn_v2_b1_      = f; f += n_b1;
                            rvnn_v2_w2_      = f; f += n_w2;
                            rvnn_v2_b2_      = f; f += n_b2;
                            rvnn_v2_out_emb_ = f; f += n_out;
                            rvnn_v2_out_bias_= f;
                            next_sec_off = noff + total_need;
                        }
                    }
                }
            }
        }

        // Fase A3: Optional Causal Micro-Transformer v3 (RVT3) section right after RVNN
        const uint64_t t3_off = (next_sec_off + 63ULL) & ~63ULL;
        if (t3_off + sizeof(Raven::TransformerV3::RvTransformerV3Header) <= hdr_->file_size) {
            Raven::TransformerV3::RvTransformerV3Header t3h{};
            std::memcpy(&t3h, base + t3_off, sizeof(t3h));
            if (t3h.magic == Raven::TransformerV3::RVT3_MAGIC &&
                t3h.version == Raven::TransformerV3::RVT3_VERSION &&
                t3h.vocab_size == hdr_->vocab_size) {
                const uint64_t need_floats = Raven::TransformerV3::compute_total_floats(t3h);
                const uint64_t w_off = (t3_off + sizeof(Raven::TransformerV3::RvTransformerV3Header) + 63ULL) & ~63ULL;
                const uint64_t w_bytes = need_floats * sizeof(float);
                if (need_floats > 0ULL && w_off + w_bytes <= hdr_->file_size) {
                    const uint64_t calc_t3_ck = Raven::TransformerV3::fnv1a_bytes_t3(base + w_off, static_cast<size_t>(w_bytes));
                    if (t3h.checksum_fnv1a == 0ULL || t3h.checksum_fnv1a == calc_t3_ck) {
                        (void)rvt3_.bind_from_memory(
                            t3h,
                            reinterpret_cast<const float*>(base + w_off),
                            static_cast<size_t>(need_floats));
                    }
                }
            }
        }

        build_unigram_and_oracle_lists();
        return true;
    }

    void build_unigram_and_oracle_lists() {
        const size_t V = hdr_->vocab_size;
        unigram_probs_.assign(V, 1.0f / static_cast<float>(V));
        if (const RvlmContextEntry* uni = find_context(DOM_GENERAL, 0, nullptr)) {
            float sum = 0.0f;
            for (uint32_t j = 0; j < uni->edge_count; ++j) {
                const RvlmEdge& e = edges_[uni->edge_offset + j];
                if (e.next_token < V) {
                    const float p = std::exp(static_cast<float>(e.log_prob_q10) / 1024.0f);
                    unigram_probs_[e.next_token] = p;
                    sum += p;
                }
            }
            if (sum > 1e-6f) {
                const float floor_mass = 0.003f / static_cast<float>(V);
                const float scale = 0.997f / sum;
                for (size_t i = 0; i < V; ++i) {
                    unigram_probs_[i] = floor_mass + unigram_probs_[i] * scale;
                }
            }
        }

        domain_unigram_probs_.assign(4, unigram_probs_);
        for (uint8_t d = 0; d < 4; ++d) {
            if (const RvlmContextEntry* duni = find_context(d, 0, nullptr)) {
                std::vector<float> tmp(V, 1.0f / static_cast<float>(V));
                float sum = 0.0f;
                for (uint32_t j = 0; j < duni->edge_count; ++j) {
                    const RvlmEdge& e = edges_[duni->edge_offset + j];
                    if (e.next_token < V) {
                        const float p = std::exp(static_cast<float>(e.log_prob_q10) / 1024.0f);
                        tmp[e.next_token] = p;
                        sum += p;
                    }
                }
                if (sum > 1e-6f) {
                    const float floor_mass = 0.003f / static_cast<float>(V);
                    const float scale = 0.997f / sum;
                    for (size_t i = 0; i < V; ++i) {
                        tmp[i] = floor_mass + tmp[i] * scale;
                    }
                    domain_unigram_probs_[d] = std::move(tmp);
                }
            }
        }

        heap_banned_tokens_.clear();
        dengue_banned_tokens_.clear();
        norm_compact_tokens_.assign(V, std::string{});
        token_idents_.assign(V, std::vector<std::string_view>{});
        close_brace_tokens_.clear();
        close_struct_token_ = 0U;
        tok_semi_ = static_cast<uint32_t>(';');
        tok_space_ = static_cast<uint32_t>(' ');
        tok_return_ = 0U;
        tok_false_ = static_cast<uint32_t>('0');
        tok_true_ = static_cast<uint32_t>('1');
        tok_zero_ = static_cast<uint32_t>('0');
        for (uint32_t i = 0; i < V; ++i) {
            if (i == TOK_EOS) continue;
            const std::string low = to_lower_ascii(id_to_str_[i]);
            norm_compact_tokens_[i] = normalize_obfuscation(id_to_str_[i], true);
            token_idents_[i] = extract_identifiers_from_sv(id_to_str_[i]);
            if (low == "new" || low == " new" || low == "malloc" || low == "calloc" || low == "realloc" || low == "delete") {
                heap_banned_tokens_.push_back(i);
            }
            if (contains_banned_aine_normalized(norm_compact_tokens_[i])) {
                dengue_banned_tokens_.push_back(i);
            }
            if (id_to_str_[i] == "}") {
                close_brace_tokens_.push_back(i);
            } else if (id_to_str_[i] == "};") {
                close_struct_token_ = i;
            } else if (id_to_str_[i] == "return ") {
                tok_return_ = i;
            } else if (id_to_str_[i] == "return" && tok_return_ == 0U) {
                tok_return_ = i;
            } else if (id_to_str_[i] == "false") {
                tok_false_ = i;
            } else if (id_to_str_[i] == "true") {
                tok_true_ = i;
            } else if (id_to_str_[i] == "0") {
                tok_zero_ = i;
            } else if (id_to_str_[i] == ";") {
                tok_semi_ = i;
            }
        }
        if (close_brace_tokens_.empty()) {
            close_brace_tokens_.push_back(static_cast<uint32_t>('}'));
        }
        if (tok_return_ == 0U) {
            if (auto it = str_to_id_.find("return "); it != str_to_id_.end()) tok_return_ = it->second;
            else if (auto it2 = str_to_id_.find("return"); it2 != str_to_id_.end()) tok_return_ = it2->second;
        }
    }

    const RvlmContextEntry* find_context(uint8_t domain, uint8_t order, const uint16_t* tail) const noexcept {
        if (!contexts_ || hdr_->num_contexts == 0U) return nullptr;
        const ContextHash128 key = hash_context(domain, order, tail);
        const RvlmContextEntry* begin = contexts_;
        const RvlmContextEntry* end = contexts_ + hdr_->num_contexts;
        const RvlmContextEntry* it = std::lower_bound(begin, end, key, [](const RvlmContextEntry& e, const ContextHash128& k) {
            return (e.h1 < k.h1) || (e.h1 == k.h1 && e.h2 < k.h2);
        });
        while (it != end && it->h1 == key.h1 && it->h2 == key.h2) {
            if ((it->order_and_domain & 0xFFU) == order && ((it->order_and_domain >> 8) & 0xFFU) == domain) {
                return it;
            }
            ++it;
        }
        return nullptr;
    }

    void mix_context_distribution(const RvlmContextEntry* ctx, float lambda, float* probs, size_t vocab_size) const noexcept {
        if (!ctx || ctx->edge_count == 0U || lambda <= 0.0f) return;
        const float keep = 1.0f - lambda;
        for (size_t i = 0; i < vocab_size; ++i) {
            probs[i] *= keep;
        }
        const uint32_t base_off = ctx->edge_offset;
        for (uint16_t j = 0; j < ctx->edge_count; ++j) {
            const RvlmEdge& e = edges_[base_off + j];
            if (e.next_token < vocab_size) {
                const float p = std::exp(static_cast<float>(e.log_prob_q10) / 1024.0f);
                probs[e.next_token] += lambda * p;
            }
        }
    }

    /**
     * Exact interpolated Kneser-Ney step: edge probabilities already sum to (1 - gamma_backoff),
     * so backoff mass scales out_probs uniformly and preserves exact probability normalization.
     */
    void mix_kn_context_distribution(const RvlmContextEntry* ctx,
                                     float domain_weight,
                                     float* probs,
                                     size_t vocab_size) const noexcept {
        if (!ctx || ctx->edge_count == 0U || domain_weight <= 0.0f) return;
        const uint32_t base_off = ctx->edge_offset;
        float sum_edges = 0.0f;
        for (uint16_t j = 0; j < ctx->edge_count; ++j) {
            const RvlmEdge& e = edges_[base_off + j];
            if (e.next_token < vocab_size) {
                sum_edges += std::exp(static_cast<float>(e.log_prob_q10) / 1024.0f);
            }
        }
        if (sum_edges <= 1e-7f) return;
        const float raw_eff = sum_edges * domain_weight;
        const float eff_scale = (raw_eff > 0.996f) ? (domain_weight * (0.996f / raw_eff)) : domain_weight;
        const float sum_eff = std::clamp(sum_edges * eff_scale, 0.0f, 0.996f);
        const float backoff = 1.0f - sum_eff;
        for (size_t i = 0; i < vocab_size; ++i) {
            probs[i] *= backoff;
        }
        for (uint16_t j = 0; j < ctx->edge_count; ++j) {
            const RvlmEdge& e = edges_[base_off + j];
            if (e.next_token < vocab_size) {
                const float p = std::exp(static_cast<float>(e.log_prob_q10) / 1024.0f);
                probs[e.next_token] += eff_scale * p;
            }
        }
    }

public:
    RavenGenerativeEngine() = default;

    static bool is_explicit_cpp_code_prompt(std::string_view prompt) noexcept {
        return looks_like_explicit_code_decl(prompt);
    }
    static CppPromptSymbols parse_cpp_symbols_public(std::string_view code) {
        return parse_cpp_prompt_symbols(code);
    }
    static void merge_cpp_symbols_public(CppPromptSymbols& dst, const CppPromptSymbols& src) {
        merge_cpp_prompt_symbols(dst, src);
    }
    static bool validate_cpp_number_token(std::string_view id, bool allow_prefix = false) noexcept {
        return is_valid_cpp_number_token(id, allow_prefix);
    }

    /**
     * Opens .rvlm via OS zero-copy mmap and applies MemoryGovernor prefetch/budget limits (<= 50% avail RAM).
     */
    bool load_governed(const std::string& bin_path,
                       Raven::Hardware::ProblemTier tier_hint,
                       Raven::Hardware::AllocationPlan* out_plan = nullptr) noexcept {
        close();
        if (!mapped_.open(bin_path)) return false;

        Raven::Hardware::WorkloadRequest req{};
        req.requested_tier = tier_hint;
        req.primary_bin_bytes = mapped_.size();
        req.min_scratch_bytes = 2ULL * Raven::Hardware::ONE_MB;
        req.ideal_scratch_bytes = (tier_hint >= Raven::Hardware::ProblemTier::TIER_3_DEEP_REASONING)
                                  ? (64ULL * Raven::Hardware::ONE_MB)
                                  : (16ULL * Raven::Hardware::ONE_MB);

        const auto plan = Raven::Hardware::HardwareMemoryGovernor::plan_live(req);
        if (out_plan) *out_plan = plan;

        if (!parse_binary_views()) {
            close();
            return false;
        }

        if (plan.policy == Raven::Hardware::LoadPolicy::EAGER_PREFETCH_RAM && plan.primary_prefetch_bytes > 0ULL) {
            mapped_.prefetch_hint(plan.primary_prefetch_bytes);
        }
        return true;
    }

    void close() noexcept {
        mapped_.close();
        hdr_ = nullptr;
        contexts_ = nullptr;
        edges_ = nullptr;
        rvnn_hdr_ = nullptr;
        rvnn_tok_emb_ = nullptr;
        rvnn_out_emb_ = nullptr;
        rvnn_dom_bias_ = nullptr;
        rvnn_v2_cfg_ = nullptr;
        rvnn_v2_tok_emb_ = nullptr;
        rvnn_v2_dom_emb_ = nullptr;
        rvnn_v2_w1_ = nullptr;
        rvnn_v2_b1_ = nullptr;
        rvnn_v2_w2_ = nullptr;
        rvnn_v2_b2_ = nullptr;
        rvnn_v2_out_emb_ = nullptr;
        rvnn_v2_out_bias_ = nullptr;
        rvt3_ = {};
        id_to_str_.clear();
        str_to_id_.clear();
        ast_patterns_.clear();
        unigram_probs_.clear();
        domain_unigram_probs_.clear();
        heap_banned_tokens_.clear();
        dengue_banned_tokens_.clear();
        norm_compact_tokens_.clear();
        token_idents_.clear();
    }

    static std::string normalize_obfuscation_compact(std::string_view sv) {
        return normalize_obfuscation(sv, true);
    }

    static bool contains_obfuscated_aine(std::string_view sv) {
        return contains_banned_aine_normalized(normalize_obfuscation(sv, true));
    }

    [[nodiscard]] bool is_loaded() const noexcept { return hdr_ != nullptr; }
    [[nodiscard]] bool neural_ready() const noexcept { return rvnn_hdr_ != nullptr; }
    [[nodiscard]] bool neural_v2_ready() const noexcept { return rvnn_v2_cfg_ != nullptr; }
    [[nodiscard]] const RvlmHeader* header() const noexcept { return hdr_; }
    [[nodiscard]] const RvnnSectionHeader* neural_header() const noexcept { return rvnn_hdr_; }
    [[nodiscard]] const RvnnV2Config* neural_v2_config() const noexcept { return rvnn_v2_cfg_; }
    [[nodiscard]] bool transformer_v3_ready() const noexcept { return rvt3_.loaded; }
    [[nodiscard]] const Raven::TransformerV3::RvTransformerV3Header* transformer_v3_config() const noexcept {
        return rvt3_.loaded ? &rvt3_.cfg : nullptr;
    }
    [[nodiscard]] const Raven::TransformerV3::TransformerV3View& transformer_v3_view() const noexcept {
        return rvt3_;
    }
    bool eval_rvt3_probs(const uint16_t* ctx_tokens,
                         size_t ctx_len,
                         DomainId domain,
                         float* out_probs,
                         float temp_override = 0.0f) const noexcept {
        if (!hdr_ || !rvt3_.loaded || !out_probs || ctx_len == 0U) return false;
        return rvt3_.eval_next_token_probs(ctx_tokens, ctx_len, static_cast<uint32_t>(domain), out_probs, temp_override);
    }

    uint32_t find_token_id(std::string_view sv) const noexcept {
        if (!hdr_ || sv.empty()) return hdr_ ? hdr_->vocab_size : 0U;
        if (sv.size() == 1U) {
            return static_cast<uint8_t>(sv[0]);
        }
        auto it = str_to_id_.find(sv);
        return (it != str_to_id_.end()) ? static_cast<uint32_t>(it->second) : hdr_->vocab_size;
    }
    [[nodiscard]] const std::vector<AstPatternView>& ast_patterns() const noexcept { return ast_patterns_; }
    [[nodiscard]] uint64_t mapped_bytes() const noexcept { return mapped_.size(); }

    /**
     * Lossless greedy maximal-munch tokenization matching embedded RVLM vocab.
     */
    std::vector<uint16_t> encode(std::string_view text) const {
        std::vector<uint16_t> out;
        if (!hdr_ || text.empty()) return out;
        out.reserve(text.size() / 2 + 1);
        size_t i = 0;
        const size_t n = text.size();
        while (i < n) {
            bool matched = false;
            const size_t max_len = std::min(max_token_len_, n - i);
            for (size_t len = max_len; len > 1; --len) {
                auto it = str_to_id_.find(std::string_view(text.data() + i, len));
                if (it != str_to_id_.end()) {
                    out.push_back(it->second);
                    i += len;
                    matched = true;
                    break;
                }
            }
            if (!matched) {
                out.push_back(static_cast<uint8_t>(text[i]));
                ++i;
            }
        }
        return out;
    }

    std::string decode_token(uint16_t id) const {
        if (!hdr_ || id >= hdr_->vocab_size || id == TOK_EOS) return "";
        return std::string(id_to_str_[id]);
    }

    std::string decode(const std::vector<uint16_t>& ids) const {
        std::string out;
        if (!hdr_) return out;
        for (uint16_t id : ids) {
            if (id < hdr_->vocab_size && id != TOK_EOS) {
                out.append(id_to_str_[id]);
            }
        }
        return out;
    }

    bool eval_rvnn_v2_probs(const uint16_t* ctx_tokens,
                            size_t ctx_len,
                            DomainId domain,
                            float* out_nn_probs,
                            float temp_override = 0.0f) const noexcept {
        if (!hdr_ || !rvnn_v2_cfg_ || !out_nn_probs) return false;
        const size_t V = hdr_->vocab_size;
        const uint32_t E = rvnn_v2_cfg_->e_dim;
        const uint32_t W = rvnn_v2_cfg_->win_exact;
        const uint32_t in_d = rvnn_v2_cfg_->in_dim;
        const uint32_t H1 = rvnn_v2_cfg_->h1_dim;
        const uint32_t H2 = rvnn_v2_cfg_->h2_dim;
        if (in_d > 768U || H1 > 256U || H2 > 256U || in_d != (W + 2U) * E) return false;

        float x[768]{};
        for (uint32_t d = 0; d < W; ++d) {
            const uint16_t tok = (d < ctx_len && ctx_tokens[ctx_len - 1U - d] < V)
                                     ? ctx_tokens[ctx_len - 1U - d]
                                     : TOK_EOS;
            std::memcpy(x + static_cast<size_t>(d) * E, rvnn_v2_tok_emb_ + static_cast<size_t>(tok) * E, E * sizeof(float));
        }

        float* far_slot = x + static_cast<size_t>(W) * E;
        if (ctx_len > W) {
            const size_t far_lim = std::min<size_t>(ctx_len, W + 20U);
            float w = 1.0f;
            float w_sum = 0.0f;
            for (size_t d = W; d < far_lim; ++d) {
                const uint16_t tok = ctx_tokens[ctx_len - 1U - d];
                if (tok < V) {
                    const float* emb = rvnn_v2_tok_emb_ + static_cast<size_t>(tok) * E;
                    for (uint32_t j = 0; j < E; ++j) far_slot[j] += w * emb[j];
                    w_sum += w;
                }
                w *= rvnn_v2_cfg_->far_decay;
            }
            if (w_sum > 1e-6f) {
                const float inv_w = 1.0f / w_sum;
                for (uint32_t j = 0; j < E; ++j) far_slot[j] *= inv_w;
            }
        }

        const size_t dom_idx = (static_cast<size_t>(domain) < 4U) ? static_cast<size_t>(domain) : 0U;
        std::memcpy(x + static_cast<size_t>(W + 1U) * E,
                    rvnn_v2_dom_emb_ + dom_idx * E,
                    E * sizeof(float));

        float h1[256]{};
        for (uint32_t i = 0; i < H1; ++i) {
            const float pre = rvnn_v2_b1_[i] + dot_simd_n(rvnn_v2_w1_ + static_cast<size_t>(i) * in_d, x, in_d);
            h1[i] = (pre > 0.0f) ? pre : (0.1f * pre);
        }

        float h2[256]{};
        float sq_sum = 0.0f;
        for (uint32_t i = 0; i < H2; ++i) {
            const float v = rvnn_v2_b2_[i] + dot_simd_n(rvnn_v2_w2_ + static_cast<size_t>(i) * H1, h1, H1);
            h2[i] = v;
            sq_sum += v * v;
        }
        const float inv_rms = 1.0f / std::sqrt(sq_sum / static_cast<float>(H2) + 1e-4f);
        for (uint32_t i = 0; i < H2; ++i) h2[i] *= inv_rms;

        const float temp = (temp_override > 0.05f) ? temp_override : std::max(0.25f, rvnn_v2_cfg_->out_temp);
        const float inv_t = 1.0f / temp;
        float max_z = -1e30f;
        for (size_t v = 0; v < V; ++v) {
            const float z = (dot_simd_n(h2, rvnn_v2_out_emb_ + v * H2, H2) + rvnn_v2_out_bias_[v]) * inv_t;
            out_nn_probs[v] = z;
            if (z > max_z) max_z = z;
        }
        float zsum = 0.0f;
        for (size_t v = 0; v < V; ++v) {
            const float e = std::exp(std::clamp(out_nn_probs[v] - max_z, -45.0f, 0.0f));
            out_nn_probs[v] = e;
            zsum += e;
        }
        const float inv_z = (zsum > 1e-12f) ? (1.0f / zsum) : 1.0f;
        for (size_t v = 0; v < V; ++v) {
            out_nn_probs[v] = std::max(out_nn_probs[v] * inv_z, 1e-12f);
        }
        return true;
    }

    /**
     * Populates calibrated predictive probabilities and log-logits into DynamicBudgetArena buffers
     * using variable-order interpolated .bin transitions (order 0..max_order-1) + Via C AVX2 Neural Head.
     */
    bool score_next_token(const uint16_t* ctx_tokens,
                          size_t ctx_len,
                          DomainId domain,
                          float* out_probs,
                          float* out_logits,
                          bool use_neural = true,
                          uint8_t* out_hit_bucket = nullptr,
                          bool use_transformer_v3 = true,
                          const float* precomputed_t3_probs = nullptr) const noexcept {
        if (!hdr_ || !out_probs || !out_logits) return false;
        const size_t V = hdr_->vocab_size;
        const size_t dom_idx = (static_cast<size_t>(domain) < domain_unigram_probs_.size())
                                   ? static_cast<size_t>(domain)
                                   : 0U;
        std::memcpy(out_probs, domain_unigram_probs_[dom_idx].data(), V * sizeof(float));

        const uint8_t max_ctx = static_cast<uint8_t>(std::min<size_t>(ctx_len, std::max<uint8_t>(1, hdr_->max_order) - 1U));
        static constexpr float kLambdas[6] = {0.0f, 0.35f, 0.50f, 0.65f, 0.78f, 0.85f};
        const bool isolate_code_domain = (domain == DOM_CPP || domain == DOM_SECURITY);
        const bool use_kn_backoff = (hdr_->flags & RVLM_FLAG_KNESER_NEY) != 0U;
        uint8_t highest_dom_hit = 0;

        for (uint8_t k = 1; k <= max_ctx; ++k) {
            const uint16_t* tail = ctx_tokens + (ctx_len - k);
            const RvlmContextEntry* dom_ctx = find_context(domain, k, tail);
            if (use_kn_backoff) {
                if (!isolate_code_domain && domain != DOM_GENERAL) {
                    if (const RvlmContextEntry* gen_ctx = find_context(DOM_GENERAL, k, tail)) {
                        mix_kn_context_distribution(gen_ctx, dom_ctx ? 0.35f : 0.75f, out_probs, V);
                        highest_dom_hit = std::max(highest_dom_hit, k);
                    }
                }
                if (dom_ctx) {
                    mix_kn_context_distribution(dom_ctx, 1.0f, out_probs, V);
                    highest_dom_hit = std::max(highest_dom_hit, k);
                }
            } else {
                if (!isolate_code_domain && !dom_ctx && domain != DOM_GENERAL) {
                    if (const RvlmContextEntry* gen_ctx = find_context(DOM_GENERAL, k, tail)) {
                        mix_context_distribution(gen_ctx, kLambdas[k] * 0.25f, out_probs, V);
                        highest_dom_hit = std::max(highest_dom_hit, k);
                    }
                }
                if (dom_ctx) {
                    mix_context_distribution(dom_ctx, kLambdas[k], out_probs, V);
                    highest_dom_hit = std::max(highest_dom_hit, k);
                }
            }
        }
        if (out_hit_bucket) *out_hit_bucket = std::min<uint8_t>(highest_dom_hit, 3U);

        if (use_neural && rvnn_v2_cfg_ != nullptr && ctx_len > 0U) {
            if (eval_rvnn_v2_probs(ctx_tokens, ctx_len, domain, out_logits)) {
                const uint8_t b = std::min<uint8_t>(highest_dom_hit, 3U);
                const float poe_b = std::clamp(rvnn_v2_cfg_->bucket_poe_b[b], 0.0f, 0.90f);
                const float lin_w = std::clamp(rvnn_v2_cfg_->bucket_lin_w[b], 0.0f, 0.90f);

                if (poe_b > 1e-4f) {
                    float max_lp = -1e30f;
                    const float one_m_b = 1.0f - poe_b;
                    for (size_t v = 0; v < V; ++v) {
                        const float lp = one_m_b * std::log(std::max(out_probs[v], 1e-12f)) +
                                         poe_b * std::log(out_logits[v]);
                        out_probs[v] = lp;
                        if (lp > max_lp) max_lp = lp;
                    }
                    float psum = 0.0f;
                    for (size_t v = 0; v < V; ++v) {
                        const float e = std::exp(std::clamp(out_probs[v] - max_lp, -45.0f, 0.0f));
                        out_probs[v] = e;
                        psum += e;
                    }
                    const float inv_p = (psum > 1e-12f) ? (1.0f / psum) : 1.0f;
                    for (size_t v = 0; v < V; ++v) out_probs[v] *= inv_p;
                }
                if (lin_w > 1e-4f) {
                    const float keep = 1.0f - lin_w;
                    for (size_t v = 0; v < V; ++v) {
                        out_probs[v] = keep * out_probs[v] + lin_w * out_logits[v];
                    }
                }
            }
        } else if (use_neural && rvnn_hdr_ != nullptr && rvnn_tok_emb_ && rvnn_out_emb_ && ctx_len > 0U) {
            float h[RVNN_DIM]{};
            const size_t win = std::min<size_t>(ctx_len, 8U);
            float weight = 1.0f;
            for (size_t d = 0; d < win; ++d) {
                const uint16_t tok = ctx_tokens[ctx_len - 1U - d];
                if (tok < V) {
                    const float* emb = rvnn_tok_emb_ + static_cast<size_t>(tok) * RVNN_DIM;
                    for (uint32_t j = 0; j < RVNN_DIM; ++j) {
                        h[j] += weight * emb[j];
                    }
                }
                weight *= 0.68f;
            }
            if (rvnn_dom_bias_) {
                const float* db = rvnn_dom_bias_ + dom_idx * RVNN_DIM;
                for (uint32_t j = 0; j < RVNN_DIM; ++j) h[j] += 0.35f * db[j];
            }
            const float norm_sq = dot64_simd(h, h);
            const float inv_n = (norm_sq > 1e-12f) ? (1.0f / std::sqrt(norm_sq)) : 1.0f;
            for (uint32_t j = 0; j < RVNN_DIM; ++j) h[j] *= inv_n;

            float max_z = -1e30f;
            for (size_t v = 0; v < V; ++v) {
                const float z = dot64_simd(h, rvnn_out_emb_ + v * RVNN_DIM);
                out_logits[v] = z;
                if (z > max_z) max_z = z;
            }
            float zsum = 0.0f;
            for (size_t v = 0; v < V; ++v) {
                const float e = std::exp(std::clamp(out_logits[v] - max_z, -40.0f, 0.0f));
                out_logits[v] = e;
                zsum += e;
            }
            const float inv_z = (zsum > 1e-12f) ? (1.0f / zsum) : 1.0f;
            const float alpha = (highest_dom_hit == 0U)
                                    ? std::min(0.40f, rvnn_hdr_->mix_alpha * 1.8f)
                                    : ((highest_dom_hit == 1U) ? std::min(0.14f, rvnn_hdr_->mix_alpha * 0.7f)
                                                               : ((highest_dom_hit == 2U) ? 0.03f : 0.008f));
            const float keep_vmm = 1.0f - alpha;
            for (size_t v = 0; v < V; ++v) {
                const float p_nn = out_logits[v] * inv_z;
                out_probs[v] = keep_vmm * out_probs[v] + alpha * p_nn;
            }
        }

        if (use_neural && use_transformer_v3 && rvt3_.loaded && ctx_len > 0U) {
            const float* t3_p = precomputed_t3_probs;
            if (!t3_p) {
                if (eval_rvt3_probs(ctx_tokens, ctx_len, domain, out_logits)) {
                    t3_p = out_logits;
                }
            }
            if (t3_p) {
                const uint8_t b = std::min<uint8_t>(highest_dom_hit, 3U);
                const float poe_b = std::clamp(rvt3_.cfg.bucket_poe_b[b], 0.0f, 0.90f);
                const float lin_w = std::clamp(rvt3_.cfg.bucket_lin_w[b], 0.0f, 0.90f);
                if (poe_b > 1e-4f) {
                    float max_lp = -1e30f;
                    const float one_m_b = 1.0f - poe_b;
                    for (size_t v = 0; v < V; ++v) {
                        const float lp = one_m_b * std::log(std::max(out_probs[v], 1e-12f)) +
                                         poe_b * std::log(std::max(t3_p[v], 1e-12f));
                        out_probs[v] = lp;
                        if (lp > max_lp) max_lp = lp;
                    }
                    float psum = 0.0f;
                    for (size_t v = 0; v < V; ++v) {
                        const float e = std::exp(std::clamp(out_probs[v] - max_lp, -45.0f, 0.0f));
                        out_probs[v] = e;
                        psum += e;
                    }
                    const float inv_p = (psum > 1e-12f) ? (1.0f / psum) : 1.0f;
                    for (size_t v = 0; v < V; ++v) out_probs[v] *= inv_p;
                }
                if (lin_w > 1e-4f) {
                    const float keep = 1.0f - lin_w;
                    for (size_t v = 0; v < V; ++v) {
                        out_probs[v] = keep * out_probs[v] + lin_w * t3_p[v];
                    }
                }
            }
        }

        float sum = 0.0f;
        for (size_t i = 0; i < V; ++i) sum += out_probs[i];
        const float inv = (sum > 1e-12f) ? (1.0f / sum) : 1.0f;
        for (size_t i = 0; i < V; ++i) {
            const float p = std::max(out_probs[i] * inv, 1e-12f);
            out_probs[i] = p;
            out_logits[i] = std::log(p);
        }
        return true;
    }

    /**
     * Evaluates cross-entropy (bits/token), bits/byte, and Top-1/Top-5 accuracy strictly on UNSEEN holdout documents.
     */
    HoldoutMetrics evaluate_holdout(const std::vector<std::pair<DomainId, std::string>>& holdout_docs,
                                    bool use_neural = true,
                                    bool use_transformer_v3 = true) const {
        HoldoutMetrics m{};
        if (!hdr_ || holdout_docs.empty()) return m;

        const size_t V = hdr_->vocab_size;
        const size_t n_docs = holdout_docs.size();
        const unsigned int hw_c = std::thread::hardware_concurrency();
        const size_t n_threads = (n_docs >= 32U && hw_c > 1U)
                                     ? std::min<size_t>(std::min<unsigned int>(hw_c, 8U), n_docs)
                                     : 1U;

        struct ShardAcc {
            double total_bits{0.0};
            uint64_t docs{0};
            uint64_t tokens{0};
            uint64_t bytes{0};
            uint64_t top1{0};
            uint64_t top5{0};
        };
        std::vector<ShardAcc> accs(n_threads);

        auto worker = [&](size_t tid) {
            std::vector<float> probs(V);
            std::vector<float> logits(V);
            const bool run_t3 = use_neural && use_transformer_v3 && rvt3_.loaded;
            Raven::TransformerV3::KvCache kv;
            std::vector<float> t3_h;
            std::vector<float> t3_probs;
            if (run_t3) {
                kv.init(rvt3_.cfg.n_layers, rvt3_.cfg.max_ctx, rvt3_.cfg.d_model);
                t3_h.resize(rvt3_.cfg.d_model, 0.0f);
                t3_probs.resize(V, 0.0f);
            }
            ShardAcc loc{};
            const size_t beg = (tid * n_docs) / n_threads;
            const size_t end = ((tid + 1U) * n_docs) / n_threads;
            for (size_t di = beg; di < end; ++di) {
                const auto& [dom, text] = holdout_docs[di];
                if (text.size() < 4) continue;
                std::vector<uint16_t> toks = encode(text);
                toks.push_back(TOK_EOS);
                if (toks.size() < 2) continue;

                ++loc.docs;
                loc.bytes += text.size();
                uint32_t kv_pos = 0U;
                for (size_t t = 1; t < toks.size(); ++t) {
                    const float* t3_ptr = nullptr;
                    if (run_t3) {
                        if (kv_pos >= rvt3_.cfg.max_ctx) {
                            const size_t keep = std::min<size_t>(t - 1U, rvt3_.cfg.max_ctx / 2U);
                            kv_pos = 0U;
                            for (size_t s = t - 1U - keep; s < t - 1U; ++s) {
                                rvt3_.forward_step(toks[s], kv_pos++, static_cast<uint32_t>(dom), kv, t3_h.data());
                            }
                        }
                        rvt3_.forward_step(toks[t - 1U], kv_pos++, static_cast<uint32_t>(dom), kv, t3_h.data());
                        rvt3_.hidden_to_probs(t3_h.data(), t3_probs.data());
                        t3_ptr = t3_probs.data();
                    }
                    score_next_token(toks.data(), t, dom, probs.data(), logits.data(),
                                     use_neural, nullptr, use_transformer_v3, t3_ptr);
                    const uint16_t target = toks[t];
                    const float target_p = probs[target];
                    const double p_target = std::max(static_cast<double>(target_p), 1e-12);
                    loc.total_bits += -std::log2(p_target);

                    uint32_t higher_count = 0;
                    for (size_t v = 0; v < V; ++v) {
                        if (probs[v] > target_p) ++higher_count;
                    }
                    if (higher_count == 0U) ++loc.top1;
                    if (higher_count < 5U) ++loc.top5;
                    ++loc.tokens;
                }
            }
            accs[tid] = loc;
        };

        if (n_threads == 1U) {
            worker(0U);
        } else {
            std::vector<std::thread> pool;
            pool.reserve(n_threads);
            for (size_t tid = 0; tid < n_threads; ++tid) pool.emplace_back(worker, tid);
            for (auto& th : pool) th.join();
        }

        double total_bits = 0.0;
        uint64_t total_bytes = 0;
        uint64_t top1_hits = 0;
        uint64_t top5_hits = 0;
        for (const auto& s : accs) {
            total_bits += s.total_bits;
            m.holdout_docs += s.docs;
            m.holdout_tokens_scored += s.tokens;
            total_bytes += s.bytes;
            top1_hits += s.top1;
            top5_hits += s.top5;
        }

        if (m.holdout_tokens_scored > 0) {
            m.cross_entropy_bits_per_token = total_bits / static_cast<double>(m.holdout_tokens_scored);
            m.perplexity_per_token = std::exp2(m.cross_entropy_bits_per_token);
            m.top1_accuracy = static_cast<double>(top1_hits) / static_cast<double>(m.holdout_tokens_scored);
            m.top5_accuracy = static_cast<double>(top5_hits) / static_cast<double>(m.holdout_tokens_scored);
        }
        if (total_bytes > 0) {
            m.bits_per_byte = total_bits / static_cast<double>(total_bytes);
        }
        return m;
    }

    /**
     * Selects matching Via-A AST structural prefix from embedded patterns matching domain & intent keywords.
     */
    const AstPatternView* match_ast_intent(std::string_view prompt, DomainId domain = DOM_GENERAL) const noexcept {
        if (ast_patterns_.empty()) return nullptr;
        if ((domain == DOM_CPP || domain == DOM_SECURITY) && looks_like_explicit_code_decl(prompt)) {
            return nullptr;
        }
        const std::string low = to_lower_ascii(prompt);
        const bool explicit_code_intent =
            (low.find("c++") != std::string::npos) ||
            (low.find("cpp") != std::string::npos) ||
            (low.find("codigo") != std::string::npos) ||
            (low.find("code") != std::string::npos) ||
            (low.find("funcion") != std::string::npos) ||
            (low.find("function") != std::string::npos) ||
            (low.find("struct") != std::string::npos) ||
            (low.find("class") != std::string::npos) ||
            (low.find("ringbuffer") != std::string::npos) ||
            (low.find("spsc") != std::string::npos) ||
            (low.find("avx2") != std::string::npos) ||
            (low.find("simd") != std::string::npos) ||
            (low.find("allocator") != std::string::npos) ||
            (low.find("arena") != std::string::npos) ||
            (low.find("pe32") != std::string::npos) ||
            (low.find("w^x") != std::string::npos);

        const AstPatternView* best = nullptr;
        size_t best_score = 0;

        for (const auto& pat : ast_patterns_) {
            if (domain != DOM_GENERAL && pat.domain != domain) continue;
            if (domain == DOM_GENERAL && (pat.domain == DOM_CPP || pat.domain == DOM_SECURITY) && !explicit_code_intent) {
                continue;
            }
            size_t score = 0;
            std::string tag_low = to_lower_ascii(pat.intent_tag);
            size_t start = 0;
            while (start < tag_low.size()) {
                size_t sep = tag_low.find('|', start);
                std::string_view kw = (sep == std::string::npos)
                                      ? std::string_view(tag_low).substr(start)
                                      : std::string_view(tag_low).substr(start, sep - start);
                if (!kw.empty() && low.find(kw) != std::string::npos) {
                    score += kw.size();
                }
                if (sep == std::string::npos) break;
                start = sep + 1;
            }
            if (score > best_score) {
                best_score = score;
                best = &pat;
            }
        }
        return best;
    }

    /**
     * Executes governed generation:
     * 1) Probes live OS free RAM and plans <= 50% cap via HardwareMemoryGovernor.
     * 2) Reserves decoding scratch arena from MemoryBudgetLedger (DynamicBudgetArena).
     * 3) Extracts AST prefix (Via A) + decodes constrained tokens via RVLM + OracleDecoder (Via B).
     */
    GenerationReport generate(std::string_view prompt, const SamplingConfig& cfg, const CppPromptSymbols* extra_syms = nullptr) const {
        GenerationReport rep{};
        if (!hdr_) {
            rep.status = "MODEL_NOT_LOADED";
            return rep;
        }

        const size_t V = hdr_->vocab_size;
        const auto tier = Raven::Hardware::HardwareMemoryGovernor::classify_workload(
            prompt.size(), true, true, prompt.size() >= 2048ULL);

        const uint64_t min_scratch = (static_cast<uint64_t>(V) * 2ULL * sizeof(float)) + (4096ULL * sizeof(uint16_t)) + 65536ULL;
        Raven::Hardware::WorkloadRequest wreq{};
        wreq.requested_tier = tier;
        wreq.prompt_bytes = prompt.size();
        wreq.primary_bin_bytes = mapped_.size();
        wreq.min_scratch_bytes = std::max<uint64_t>(min_scratch, 2ULL * Raven::Hardware::ONE_MB);
        wreq.ideal_scratch_bytes = std::max<uint64_t>(min_scratch * 4ULL, 16ULL * Raven::Hardware::ONE_MB);

        rep.hardware_plan = Raven::Hardware::HardwareMemoryGovernor::plan_live(wreq);

        Raven::Hardware::MemoryBudgetLedger ledger(rep.hardware_plan.hard_cap_bytes);
        Raven::Hardware::DynamicBudgetArena arena;
        if (!arena.init(ledger, std::min(rep.hardware_plan.scratch_arena_bytes, ledger.remaining()))) {
            rep.status = "BUDGET_EXCEEDED_50PCT_RAM";
            return rep;
        }

        float* probs = arena.alloc_array<float>(V, 64);
        float* logits = arena.alloc_array<float>(V, 64);
        uint32_t* top_idx = arena.alloc_array<uint32_t>(V, 64);
        if (!probs || !logits || !top_idx) {
            rep.status = "ARENA_ALLOC_FAIL";
            return rep;
        }

        // Via A: Componer prefijo estructural AST si aplica al dominio
        uint32_t active_flags = cfg.constraint_flags;
        std::string seed_text;
        const AstPatternView* ast = match_ast_intent(prompt, cfg.domain);
        if (ast != nullptr) {
            rep.ast_intent_matched = std::string(ast->intent_tag);
            rep.prefix_used = std::string(ast->prefix_code);
            active_flags |= ast->constraint_flags;
            seed_text = rep.prefix_used;
        } else {
            seed_text = std::string(prompt);
            rep.prefix_used = seed_text;
        }

        std::vector<uint16_t> ctx = encode(seed_text);
        if (ctx.empty()) ctx.push_back(static_cast<uint16_t>(' '));

        const std::string norm_prompt_compact = normalize_obfuscation(prompt, true);
        if (norm_prompt_compact.find("dengue") != std::string::npos ||
            norm_prompt_compact.find("a97") != std::string::npos) {
            active_flags |= MASK_NO_AINE_DENGUE;
        }

        SyntaxAutomatonState syn{};
        syn.code_mode = (cfg.domain == DOM_CPP || cfg.domain == DOM_SECURITY || ast != nullptr);
        syn.feed(seed_text);
        const bool trailing_ast_comment = (ast != nullptr && syn.in_line_comment && syn.balanced());
        const bool enforce_scope_now =
            cfg.enforce_symbol_scope &&
            (ast == nullptr) &&
            (cfg.domain == DOM_CPP || cfg.domain == DOM_SECURITY) &&
            ((active_flags & MASK_ENFORCE_SYNTAX) != 0U) &&
            token_idents_.size() == V;

        CppPromptSymbols prompt_syms;
        if (enforce_scope_now) {
            prompt_syms = parse_cpp_prompt_symbols(rep.prefix_used);
            if (extra_syms != nullptr) {
                merge_cpp_prompt_symbols(prompt_syms, *extra_syms);
            }
            syn = SyntaxAutomatonState{};
            syn.code_mode = true;
            syn.feed(seed_text, &prompt_syms);
        }
        rep.neural_head_used = neural_ready();

        std::mt19937_64 rng(cfg.rng_seed);
        std::string gen_out;
        gen_out.reserve(cfg.max_new_tokens * 4);
        std::string compact_tail;
        compact_tail.reserve(64);
        std::string check_win;
        check_win.reserve(64);
        const bool started_in_struct_fn = (syn.code_mode && syn.outer_needs_semicolon && syn.fn_brace_depth > 0);
        bool closing_latch = false;

        Raven::TransformerV3::KvCache t3_kv;
        std::vector<float> t3_h;
        std::vector<float> t3_probs;
        uint32_t t3_pos = 0U;
        if (rvt3_.loaded) {
            t3_kv.init(rvt3_.cfg.n_layers, rvt3_.cfg.max_ctx, rvt3_.cfg.d_model);
            t3_h.resize(rvt3_.cfg.d_model, 0.0f);
            t3_probs.resize(V, 0.0f);
            const size_t pre_len = std::min<size_t>(ctx.size(), static_cast<size_t>(rvt3_.cfg.max_ctx));
            const size_t pre_beg = ctx.size() - pre_len;
            for (size_t p = 0; p < pre_len; ++p) {
                rvt3_.forward_step(ctx[pre_beg + p], t3_pos++, static_cast<uint32_t>(cfg.domain), t3_kv, t3_h.data());
            }
            rvt3_.hidden_to_probs(t3_h.data(), t3_probs.data());
        }

        for (uint32_t step = 0; step < cfg.max_new_tokens; ++step) {
            if (cfg.pure_transformer_v3 && rvt3_.loaded) {
                for (size_t i = 0; i < V; ++i) {
                    const float p = std::max(t3_probs[i], 1e-12f);
                    probs[i] = p;
                    logits[i] = std::log(p);
                }
            } else {
                score_next_token(ctx.data(), ctx.size(), cfg.domain, probs, logits,
                                 true, nullptr, true, rvt3_.loaded ? t3_probs.data() : nullptr);
            }

            // Repetition penalty sobre ventana reciente (ultimos 24 tokens)
            if (cfg.repetition_penalty > 1.0f) {
                const size_t lookback = std::min<size_t>(ctx.size(), 24);
                for (size_t k = ctx.size() - lookback; k < ctx.size(); ++k) {
                    const uint16_t prev_t = ctx[k];
                    if (prev_t < V) {
                        logits[prev_t] -= std::log(cfg.repetition_penalty);
                    }
                }
            }

            // Aplicar OracleDecoder hard constraints
            if ((active_flags & MASK_FORBID_RAW_HEAP) != 0U && !heap_banned_tokens_.empty()) {
                Raven::Binary::OracleDecoder::mask_banned_tokens(
                    logits, V, heap_banned_tokens_.data(), heap_banned_tokens_.size());
                rep.masked_tokens_applied += static_cast<uint32_t>(heap_banned_tokens_.size());
            }
            if ((active_flags & MASK_NO_AINE_DENGUE) != 0U) {
                if (!dengue_banned_tokens_.empty()) {
                    Raven::Binary::OracleDecoder::mask_banned_tokens(
                        logits, V, dengue_banned_tokens_.data(), dengue_banned_tokens_.size());
                    rep.masked_tokens_applied += static_cast<uint32_t>(dengue_banned_tokens_.size());
                }
                if (norm_compact_tokens_.size() == V) {
                    for (uint32_t v = 0; v < V; ++v) {
                        if (v != TOK_EOS && logits[v] > Raven::Binary::OracleDecoder::NEG_INFINITY + 1.0f) {
                            const std::string& tok_c = norm_compact_tokens_[v];
                            if (!tok_c.empty()) {
                                check_win.assign(compact_tail);
                                check_win.append(tok_c);
                                if (contains_banned_aine_normalized(check_win)) {
                                    logits[v] = Raven::Binary::OracleDecoder::NEG_INFINITY;
                                    ++rep.masked_tokens_applied;
                                }
                            }
                        }
                    }
                }
            }

            // D1: Enmascarar identificadores huerfanos y subwords invalidas fuera del alcance C++20 local
            if (enforce_scope_now && !syn.in_string && !syn.in_char && !syn.in_line_comment) {
                std::string active_pref_buf;
                size_t k = gen_out.size();
                while (k > 0 && is_ident_body_ch(static_cast<unsigned char>(gen_out[k - 1U]))) --k;
                if (k == 0) {
                    size_t s = seed_text.size();
                    while (s > 0 && is_ident_body_ch(static_cast<unsigned char>(seed_text[s - 1U]))) --s;
                    active_pref_buf.assign(seed_text.substr(s));
                    active_pref_buf.append(gen_out);
                } else {
                    active_pref_buf.assign(gen_out.substr(k));
                }
                const std::string_view active_ident_pref(active_pref_buf);
                const bool tail_is_digit = !active_ident_pref.empty() &&
                                           std::isdigit(static_cast<unsigned char>(active_ident_pref[0])) != 0;
                for (uint32_t v = 0; v < V; ++v) {
                    if (v != TOK_EOS && logits[v] > Raven::Binary::OracleDecoder::NEG_INFINITY + 1.0f) {
                        const std::string_view cand = id_to_str_[v];
                        bool reject = false;
                        if (!active_ident_pref.empty() || !token_idents_[v].empty()) {
                            if (!is_allowed_ident_chain(active_ident_pref, cand, syn, prompt_syms, tail_is_digit)) {
                                reject = true;
                            }
                        } else {
                            // Aun si token es 1-char letra/ident, validar que inicie ident valido segun LIA/scope
                            for (unsigned char ch : cand) {
                                if (is_ident_body_ch(ch)) {
                                    if (!is_allowed_ident_chain(active_ident_pref, cand, syn, prompt_syms, tail_is_digit)) {
                                        reject = true;
                                    }
                                    break;
                                }
                            }
                        }
                        if (!reject && syn.after_type_kw && !syn.after_dot_or_arrow && !cand.empty()) {
                            std::string next_decl = active_pref_buf;
                            bool skipped_ws = false;
                            for (unsigned char ch : cand) {
                                if (next_decl.empty() && !skipped_ws && std::isspace(ch)) {
                                    continue;
                                }
                                skipped_ws = true;
                                if (is_ident_body_ch(ch)) next_decl.push_back(static_cast<char>(ch));
                                else break;
                            }
                            if (!next_decl.empty()) {
                                bool decl_ok = false;
                                if (is_ident_start_ch(static_cast<unsigned char>(next_decl[0]))) {
                                    static constexpr std::string_view kAllowedLocalDecls[] = {
                                        "v", "res", "tmp", "idx", "cnt"
                                    };
                                    for (std::string_view ld : kAllowedLocalDecls) {
                                        if (ld.size() >= next_decl.size() && ld.compare(0, next_decl.size(), next_decl) == 0) {
                                            decl_ok = true;
                                            break;
                                        }
                                    }
                                }
                                if (!decl_ok) reject = true;
                            }
                        }
                        if (reject) {
                            logits[v] = Raven::Binary::OracleDecoder::NEG_INFINITY;
                            ++rep.masked_tokens_applied;
                        }
                    }
                }
            }

            // Control sintactico de <eos> y cierre LIFO garantizado de llaves/parentesis/comillas + return C++20
            if ((active_flags & MASK_ENFORCE_SYNTAX) != 0U) {
                const uint32_t eos_arr[1] = {TOK_EOS};
                if (!syn.balanced() || rep.tokens_generated == 0U) {
                    Raven::Binary::OracleDecoder::mask_banned_tokens(logits, V, eos_arr, 1);
                    ++rep.masked_tokens_applied;
                }
                const int need_struct_semi = (syn.code_mode && syn.outer_needs_semicolon) ? 1 : 0;
                const int need_ctrl_close = syn.in_ctrl_header ? 4 : (syn.awaiting_ctrl_body ? 2 : 0);
                const int need_ret = syn.needs_unconditional_return() ? 6 : 0;
                const int need_stmt_finish = syn.statement_incomplete() ? 2 : 0;
                const int need_close = syn.brace_depth + syn.paren_depth + syn.bracket_depth + (syn.ternary_depth * 3) +
                                       need_struct_semi + need_ctrl_close + need_stmt_finish +
                                       (syn.in_string ? 1 : 0) + (syn.in_char ? 1 : 0) +
                                       (syn.in_line_comment && (syn.brace_depth + syn.paren_depth + syn.bracket_depth) > 0 ? 1 : 0);
                if (cfg.stop_on_balanced_block && started_in_struct_fn &&
                    syn.brace_depth == 1 && syn.outer_needs_semicolon &&
                    syn.fn_brace_depth == 0 && !syn.statement_incomplete()) {
                    closing_latch = true;
                }
                const bool near_end_no_open = closing_latch ||
                                              (step + static_cast<uint32_t>(need_close + need_ret) + 8U >= cfg.max_new_tokens);
                const CppPromptSymbols* p_syms = enforce_scope_now ? &prompt_syms : nullptr;

                for (uint32_t v = 0; v < V; ++v) {
                    if (v != TOK_EOS && logits[v] > Raven::Binary::OracleDecoder::NEG_INFINITY + 1.0f) {
                        const std::string_view cand = id_to_str_[v];
                        if (syn.would_break_syntax(cand, p_syms)) {
                            logits[v] = Raven::Binary::OracleDecoder::NEG_INFINITY;
                            ++rep.masked_tokens_applied;
                        } else if (near_end_no_open &&
                                   ((!syn.after_return_kw && !syn.awaiting_ctrl_body &&
                                     cand.find('{') != std::string_view::npos) ||
                                    (!(syn.in_ctrl_header && syn.paren_depth == 0) &&
                                     cand.find('(') != std::string_view::npos) ||
                                    cand.find('[') != std::string_view::npos ||
                                    (!syn.in_string && cand.find('"') != std::string_view::npos) ||
                                    cand.find("//") != std::string_view::npos ||
                                    cand == "if" || cand == "if " || cand == "for" || cand == "for " ||
                                    cand == "while" || cand == "while " || cand == "switch" ||
                                    cand == "int" || cand == "int " || cand == "bool" || cand == "bool " ||
                                    cand == "uint32_t" || cand == "auto" || cand == "auto " ||
                                    cand == "const" || cand == "std")) {
                            logits[v] = Raven::Binary::OracleDecoder::NEG_INFINITY;
                            ++rep.masked_tokens_applied;
                        } else if (near_end_no_open && enforce_scope_now && syn.tail_ident_.empty()) {
                            SyntaxAutomatonState probe = syn;
                            probe.feed(cand, p_syms);
                            if (!probe.tail_ident_.empty() &&
                                !is_in_list(probe.tail_ident_, standard_cpp_bare_idents()) &&
                                !is_in_list(probe.tail_ident_, standard_cpp_expr_idents()) &&
                                !(syn.after_dot_or_arrow && SyntaxAutomatonState::is_sv_const_member(probe.tail_ident_)) &&
                                !is_valid_cpp_number_token(probe.tail_ident_) &&
                                prompt_syms.all_scope.find(probe.tail_ident_) == prompt_syms.all_scope.end()) {
                                logits[v] = Raven::Binary::OracleDecoder::NEG_INFINITY;
                                ++rep.masked_tokens_applied;
                            }
                        }
                    }
                }
                auto resolve_closing_partial_ident_tok = [&]() -> uint32_t {
                    if (syn.tail_ident_.empty()) return static_cast<uint32_t>(V);
                    if (syn.after_dot_or_arrow) {
                        if (SyntaxAutomatonState::is_sv_zero_arg_member(syn.tail_ident_)) {
                            auto it_p = str_to_id_.find("(");
                            return (it_p != str_to_id_.end()) ? it_p->second : static_cast<uint32_t>(V);
                        }
                        static constexpr std::string_view kPreferredSvClose[] = {
                            "empty", "size", "length", "data", "substr", "find", "rfind", "front", "back"
                        };
                        for (std::string_view m : kPreferredSvClose) {
                            if (m.size() > syn.tail_ident_.size() &&
                                m.compare(0, syn.tail_ident_.size(), syn.tail_ident_) == 0) {
                                const std::string suffix(m.substr(syn.tail_ident_.size()));
                                const uint32_t id_suf = find_token_id(suffix);
                                if (id_suf < V && !syn.would_break_syntax(id_to_str_[id_suf], p_syms)) {
                                    return id_suf;
                                }
                                const std::string ch_s(1, m[syn.tail_ident_.size()]);
                                const uint32_t id_ch = find_token_id(ch_s);
                                if (id_ch < V && !syn.would_break_syntax(id_to_str_[id_ch], p_syms)) {
                                    return id_ch;
                                }
                            }
                        }
                        return static_cast<uint32_t>(V);
                    }
                    if (is_in_list(syn.tail_ident_, standard_cpp_expr_idents()) ||
                        is_valid_cpp_number_token(syn.tail_ident_) ||
                        prompt_syms.all_scope.find(syn.tail_ident_) != prompt_syms.all_scope.end()) {
                        return static_cast<uint32_t>(V);
                    }
                    auto try_complete_from = [&](std::string_view full) -> uint32_t {
                        if (full.size() <= syn.tail_ident_.size() ||
                            full.compare(0, syn.tail_ident_.size(), syn.tail_ident_) != 0) {
                            return static_cast<uint32_t>(V);
                        }
                        const std::string suffix(full.substr(syn.tail_ident_.size()));
                        const uint32_t id_suf = find_token_id(suffix);
                        if (id_suf < V && !syn.would_break_syntax(id_to_str_[id_suf], p_syms)) {
                            return id_suf;
                        }
                        const std::string ch_s(1, full[syn.tail_ident_.size()]);
                        const uint32_t id_ch = find_token_id(ch_s);
                        if (id_ch < V && !syn.would_break_syntax(id_to_str_[id_ch], p_syms)) {
                            return id_ch;
                        }
                        return static_cast<uint32_t>(V);
                    };
                    for (const std::string& sv : prompt_syms.scalar_vars) {
                        const uint32_t t = try_complete_from(sv);
                        if (t < V) return t;
                    }
                    for (const std::string& sv : prompt_syms.sv_vars) {
                        const uint32_t t = try_complete_from(sv);
                        if (t < V) return t;
                    }
                    static constexpr std::string_view kFallbackExprKw[] = {
                        "false", "true", "nullptr", "return", "void", "bool", "int"
                    };
                    for (std::string_view kw : kFallbackExprKw) {
                        const uint32_t t = try_complete_from(kw);
                        if (t < V) return t;
                    }
                    return static_cast<uint32_t>(V);
                };

                if ((need_close > 0 || need_ret > 0) &&
                    (closing_latch || step + static_cast<uint32_t>(need_close + need_ret) + 8U >= cfg.max_new_tokens)) {
                    closing_latch = true;
                    uint32_t force_tok = static_cast<uint32_t>('}');
                    const uint32_t partial_tok = (!syn.in_string && !syn.in_char && !syn.in_line_comment)
                                                     ? resolve_closing_partial_ident_tok()
                                                     : static_cast<uint32_t>(V);
                    if (syn.in_line_comment) {
                        force_tok = static_cast<uint32_t>('\n');
                    } else if (syn.in_string) {
                        force_tok = static_cast<uint32_t>('"');
                    } else if (syn.in_char) {
                        force_tok = static_cast<uint32_t>('\'');
                    } else if (partial_tok < V) {
                        force_tok = partial_tok;
                    } else if (syn.bracket_depth > 0) {
                        force_tok = static_cast<uint32_t>(']');
                    } else if (syn.paren_depth > 0) {
                        if (syn.paren_depth <= 31 && (syn.zero_arg_call_mask & (1U << syn.paren_depth)) != 0U) {
                            force_tok = static_cast<uint32_t>(')');
                        } else if (syn.in_sv_find_call && syn.tail_ident_.empty() &&
                                   (syn.last_sig_char == '(' || syn.last_sig_char == ',')) {
                            auto it_qs = str_to_id_.find("\"\"");
                            force_tok = (it_qs != str_to_id_.end()) ? it_qs->second : static_cast<uint32_t>('"');
                        } else if (syn.tail_ident_.empty() &&
                            (syn.expecting_unary_or_operand || syn.last_sig_char == '(' || syn.last_sig_char == ',' ||
                             syn.last_sig_char == '!' || syn.last_sig_char == '&' || syn.last_sig_char == '|')) {
                            force_tok = (syn.in_ctrl_header || syn.fn_ret_kind == SyntaxAutomatonState::RET_BOOL) ? tok_false_ : tok_zero_;
                        } else if (syn.last_was_member_method ||
                                   SyntaxAutomatonState::is_sv_const_member(syn.tail_ident_)) {
                            force_tok = static_cast<uint32_t>('(');
                        } else if (syn.has_ternary_at_paren()) {
                            force_tok = static_cast<uint32_t>(':');
                        } else if (syn.for_paren_level == syn.paren_depth && !syn.for_has_colon &&
                                   syn.for_semicolons < 2 && !syn.expecting_unary_or_operand) {
                            force_tok = tok_semi_;
                        } else {
                            force_tok = static_cast<uint32_t>(')');
                        }
                    } else if (syn.in_ctrl_header && syn.paren_depth == 0) {
                        force_tok = static_cast<uint32_t>('(');
                    } else if (syn.awaiting_ctrl_body) {
                        force_tok = static_cast<uint32_t>('{');
                    } else if (syn.fn_brace_depth > 0 && syn.brace_depth > syn.fn_brace_depth) {
                        if (syn.tail_ident_ == "return") {
                            force_tok = tok_space_;
                        } else if (syn.after_return_kw && syn.tail_ident_.empty()) {
                            if (syn.fn_ret_kind == SyntaxAutomatonState::RET_BOOL) {
                                force_tok = tok_false_;
                            } else if (syn.fn_ret_kind == SyntaxAutomatonState::RET_INT) {
                                force_tok = tok_zero_;
                            } else if (syn.fn_ret_kind == SyntaxAutomatonState::RET_VOID) {
                                force_tok = tok_semi_;
                            } else {
                                force_tok = static_cast<uint32_t>('{');
                            }
                        } else if (syn.after_type_kw && !syn.after_dot_or_arrow && syn.tail_ident_.empty()) {
                            force_tok = static_cast<uint32_t>('v');
                        } else if (syn.pending_auto_init && syn.tail_ident_.empty()) {
                            force_tok = static_cast<uint32_t>('=');
                        } else if (syn.expecting_unary_or_operand && syn.tail_ident_.empty()) {
                            force_tok = (syn.fn_ret_kind == SyntaxAutomatonState::RET_BOOL) ? tok_false_ : tok_zero_;
                        } else if (syn.statement_incomplete()) {
                            force_tok = tok_semi_;
                        } else if (!close_brace_tokens_.empty()) {
                            force_tok = close_brace_tokens_.front();
                        }
                    } else if (syn.needs_unconditional_return() && syn.brace_depth == syn.fn_brace_depth) {
                        if (syn.tail_ident_ == "return") {
                            force_tok = tok_space_;
                        } else if (syn.after_return_kw && syn.tail_ident_.empty()) {
                            if (syn.fn_ret_kind == SyntaxAutomatonState::RET_BOOL) {
                                force_tok = tok_false_;
                            } else if (syn.fn_ret_kind == SyntaxAutomatonState::RET_INT) {
                                force_tok = tok_zero_;
                                if (!prompt_syms.scalar_vars.empty()) {
                                    for (const std::string& sv : prompt_syms.scalar_vars) {
                                        auto it_sv = str_to_id_.find(sv);
                                        if (it_sv != str_to_id_.end()) {
                                            force_tok = it_sv->second;
                                            break;
                                        }
                                    }
                                }
                            } else {
                                force_tok = static_cast<uint32_t>('{');
                            }
                        } else if (syn.in_return_stmt) {
                            if (syn.last_was_member_method ||
                                SyntaxAutomatonState::is_sv_const_member(syn.tail_ident_)) {
                                force_tok = static_cast<uint32_t>('(');
                            } else if (syn.expecting_unary_or_operand && syn.tail_ident_.empty()) {
                                force_tok = (syn.fn_ret_kind == SyntaxAutomatonState::RET_BOOL) ? tok_false_ : tok_zero_;
                            } else if (syn.has_ternary_at_paren()) {
                                force_tok = static_cast<uint32_t>(':');
                            } else {
                                force_tok = tok_semi_;
                            }
                        } else if (syn.after_type_kw && syn.tail_ident_.empty()) {
                            force_tok = static_cast<uint32_t>('v');
                        } else if (syn.statement_incomplete()) {
                            if (syn.last_was_member_method ||
                                SyntaxAutomatonState::is_sv_const_member(syn.tail_ident_)) {
                                force_tok = static_cast<uint32_t>('(');
                            } else if (syn.expecting_unary_or_operand && syn.tail_ident_.empty()) {
                                force_tok = (syn.fn_ret_kind == SyntaxAutomatonState::RET_BOOL) ? tok_false_ : tok_zero_;
                            } else if (syn.has_ternary_at_paren()) {
                                force_tok = static_cast<uint32_t>(':');
                            } else {
                                force_tok = tok_semi_;
                            }
                        } else {
                            force_tok = (tok_return_ != 0U) ? tok_return_ : static_cast<uint32_t>(';');
                        }
                    } else if (syn.brace_depth == 0 && syn.outer_needs_semicolon) {
                        force_tok = tok_semi_;
                    } else if (syn.brace_depth == 1 && syn.outer_needs_semicolon) {
                        if ((syn.after_type_kw || syn.after_type_mod) && syn.tail_ident_.empty()) {
                            force_tok = static_cast<uint32_t>('v');
                        } else if (syn.statement_incomplete()) {
                            force_tok = tok_semi_;
                        } else if (close_struct_token_ != 0U) {
                            force_tok = close_struct_token_;
                        } else if (!close_brace_tokens_.empty()) {
                            force_tok = close_brace_tokens_.front();
                        }
                    } else {
                        if ((syn.after_type_kw || syn.after_type_mod) && syn.tail_ident_.empty()) {
                            force_tok = static_cast<uint32_t>('v');
                        } else if (syn.statement_incomplete()) {
                            force_tok = tok_semi_;
                        } else if (!close_brace_tokens_.empty()) {
                            force_tok = close_brace_tokens_.front();
                        }
                    }
                    Raven::Binary::OracleDecoder::force_deterministic_token(logits, V, force_tok);
                    ++rep.masked_tokens_applied;
                }
            }

            auto pick_safe_fallback_token = [&]() -> uint32_t {
                if ((active_flags & MASK_ENFORCE_SYNTAX) == 0U) return TOK_EOS;
                if (syn.balanced() && rep.tokens_generated > 0U) return TOK_EOS;
                const CppPromptSymbols* p_syms_fb = enforce_scope_now ? &prompt_syms : nullptr;
                auto check_valid_fb = [&](uint32_t cand_id) -> bool {
                    if (cand_id == TOK_EOS || cand_id >= V) return false;
                    const std::string_view cand = id_to_str_[cand_id];
                    if (cand.empty() || syn.would_break_syntax(cand, p_syms_fb)) return false;
                    if (enforce_scope_now && !syn.in_string && !syn.in_char && !syn.in_line_comment) {
                        const bool tail_is_digit_fb = !syn.tail_ident_.empty() &&
                                                      std::isdigit(static_cast<unsigned char>(syn.tail_ident_[0])) != 0;
                        bool check_ident = !syn.tail_ident_.empty() || !token_idents_[cand_id].empty();
                        if (!check_ident) {
                            for (unsigned char ch : cand) {
                                if (is_ident_body_ch(ch)) {
                                    check_ident = true;
                                    break;
                                }
                            }
                        }
                        if (check_ident &&
                            !is_allowed_ident_chain(syn.tail_ident_, cand, syn, prompt_syms, tail_is_digit_fb)) {
                            return false;
                        }
                    }
                    return true;
                };
                if (!syn.in_string && !syn.in_char && !syn.in_line_comment && !syn.tail_ident_.empty()) {
                    if (syn.after_dot_or_arrow) {
                        static constexpr std::string_view kSvFb[] = {"empty", "size", "length", "data", "substr", "find", "rfind"};
                        for (std::string_view m : kSvFb) {
                            if (m.size() > syn.tail_ident_.size() && m.compare(0, syn.tail_ident_.size(), syn.tail_ident_) == 0) {
                                auto it1 = str_to_id_.find(std::string(m.substr(syn.tail_ident_.size())));
                                if (it1 != str_to_id_.end() && check_valid_fb(it1->second)) return it1->second;
                                auto it2 = str_to_id_.find(std::string(1, m[syn.tail_ident_.size()]));
                                if (it2 != str_to_id_.end() && check_valid_fb(it2->second)) return it2->second;
                            }
                        }
                    }
                    for (const std::string& sv : prompt_syms.scalar_vars) {
                        if (sv.size() > syn.tail_ident_.size() && sv.compare(0, syn.tail_ident_.size(), syn.tail_ident_) == 0) {
                            const uint32_t id1 = find_token_id(sv.substr(syn.tail_ident_.size()));
                            if (id1 < V && check_valid_fb(id1)) return id1;
                            const uint32_t id2 = find_token_id(std::string_view(&sv[syn.tail_ident_.size()], 1U));
                            if (id2 < V && check_valid_fb(id2)) return id2;
                        }
                    }
                    if (syn.after_type_kw && !syn.after_dot_or_arrow) {
                        for (std::string_view ld : {"v", "res", "tmp", "idx", "cnt"}) {
                            if (ld.size() > syn.tail_ident_.size() && ld.compare(0, syn.tail_ident_.size(), syn.tail_ident_) == 0) {
                                const uint32_t id1 = find_token_id(ld.substr(syn.tail_ident_.size()));
                                if (id1 < V && check_valid_fb(id1)) return id1;
                                const uint32_t id2 = find_token_id(ld.substr(syn.tail_ident_.size(), 1U));
                                if (id2 < V && check_valid_fb(id2)) return id2;
                            }
                        }
                    }
                    for (std::string_view kw : {"false", "true", "nullptr", "return"}) {
                        if (kw.size() > syn.tail_ident_.size() && kw.compare(0, syn.tail_ident_.size(), syn.tail_ident_) == 0) {
                            const uint32_t id1 = find_token_id(kw.substr(syn.tail_ident_.size()));
                            if (id1 < V && check_valid_fb(id1)) return id1;
                            const uint32_t id2 = find_token_id(kw.substr(syn.tail_ident_.size(), 1U));
                            if (id2 < V && check_valid_fb(id2)) return id2;
                        }
                    }
                }
                static constexpr const char* kSafeStrs[] = {
                    ".", "(", ")", "]", ";", "};", "}", " = ", "=", "false", "0", "return ", "return", " ", "\n", "{", "\"\""
                };
                for (const char* s : kSafeStrs) {
                    const uint32_t tid = find_token_id(s);
                    if (tid < V && check_valid_fb(tid)) return tid;
                }
                for (uint32_t b = 32U; b < 127U && b < V; ++b) {
                    if (check_valid_fb(b)) return b;
                }
                return TOK_EOS;
            };

            bool has_unmasked_logit = false;
            for (size_t i = 0; i < V; ++i) {
                if (logits[i] > Raven::Binary::OracleDecoder::NEG_INFINITY + 1.0f) {
                    has_unmasked_logit = true;
                    break;
                }
            }

            uint32_t next_tok = TOK_EOS;
            if (!has_unmasked_logit) {
                next_tok = pick_safe_fallback_token();
            } else if (cfg.temperature <= 0.05f || cfg.top_k <= 1U) {
                Raven::Binary::OracleDecoder::softmax(logits, V);
                next_tok = Raven::Binary::OracleDecoder::sample_greedy(probs_or_softmax_ready(logits), V);
                if (next_tok >= V || logits[next_tok] <= 1e-12f) {
                    next_tok = pick_safe_fallback_token();
                }
            } else {
                const float inv_temp = 1.0f / cfg.temperature;
                for (size_t i = 0; i < V; ++i) {
                    if (logits[i] > Raven::Binary::OracleDecoder::NEG_INFINITY + 1.0f) {
                        logits[i] *= inv_temp;
                    }
                }
                Raven::Binary::OracleDecoder::softmax(logits, V);

                for (uint32_t i = 0; i < static_cast<uint32_t>(V); ++i) top_idx[i] = i;
                const uint32_t k = std::min<uint32_t>(cfg.top_k, static_cast<uint32_t>(V));
                std::partial_sort(top_idx, top_idx + k, top_idx + V, [&](uint32_t a, uint32_t b) {
                    return logits[a] > logits[b];
                });

                float top_sum = 0.0f;
                for (uint32_t i = 0; i < k; ++i) top_sum += logits[top_idx[i]];
                if (top_sum <= 1e-12f) {
                    next_tok = pick_safe_fallback_token();
                } else {
                    std::uniform_real_distribution<float> dist(0.0f, top_sum);
                    float r = dist(rng);
                    float acc = 0.0f;
                    next_tok = top_idx[0];
                    for (uint32_t i = 0; i < k; ++i) {
                        acc += logits[top_idx[i]];
                        if (r <= acc) {
                            next_tok = top_idx[i];
                            break;
                        }
                    }
                }
            }

            if (next_tok == TOK_EOS || next_tok >= V) {
                break;
            }

            const std::string_view piece = id_to_str_[next_tok];
            if (trailing_ast_comment) {
                const size_t nl = piece.find('\n');
                if (nl != std::string_view::npos) {
                    gen_out.append(piece.substr(0, nl));
                    break;
                }
            }
            gen_out.append(piece);
            if (norm_compact_tokens_.size() == V && !norm_compact_tokens_[next_tok].empty()) {
                compact_tail.append(norm_compact_tokens_[next_tok]);
                if (compact_tail.size() > 28U) {
                    compact_tail.erase(0, compact_tail.size() - 20U);
                }
            }
            ctx.push_back(static_cast<uint16_t>(next_tok));
            if (rvt3_.loaded) {
                if (t3_pos >= rvt3_.cfg.max_ctx) {
                    const size_t keep = std::min<size_t>(ctx.size() - 1U, static_cast<size_t>(rvt3_.cfg.max_ctx / 2U));
                    const size_t beg_k = (ctx.size() - 1U) - keep;
                    t3_pos = 0U;
                    for (size_t p = 0; p < keep; ++p) {
                        rvt3_.forward_step(ctx[beg_k + p], t3_pos++, static_cast<uint32_t>(cfg.domain), t3_kv, t3_h.data());
                    }
                }
                rvt3_.forward_step(static_cast<uint16_t>(next_tok), t3_pos++, static_cast<uint32_t>(cfg.domain), t3_kv, t3_h.data());
                rvt3_.hidden_to_probs(t3_h.data(), t3_probs.data());
            }
            syn.feed(piece, enforce_scope_now ? &prompt_syms : nullptr);
            ++rep.tokens_generated;

            if (trailing_ast_comment) {
                if (rep.tokens_generated >= 24U) break;
            } else if (cfg.stop_on_balanced_block && syn.saw_open_brace && syn.balanced() && rep.tokens_generated >= 1U) {
                break;
            }
        }

        rep.arena_used_bytes = arena.used();
        rep.final_brace_depth = syn.brace_depth;
        rep.generated_continuation = gen_out;
        rep.full_output = rep.prefix_used + rep.generated_continuation;
        rep.success = true;
        rep.status = "OK";
        arena.release();
        return rep;
    }

    /**
     * Via C Compiler-in-the-Loop Multi-Candidate Verification:
     * Generates K candidates under HardwareMemoryGovernor + SymbolScopeAnalyzer + RVLM/RVNN
     * and validates each with g++ -std=c++20 -fsyntax-only. Never reports FAIL as PASS.
     */
    static bool try_repair_cpp_from_diagnostic(std::string& code, const SyntaxGateResult& gr) {
        if (!gr.first_error.parsed) return false;
        const std::string& msg = gr.first_error.message;
        if (msg.find("expected ';' before '}'") != std::string::npos) {
            int line_no = 1;
            const int target_line = gr.used_stl_preamble ? std::max(1, gr.first_error.line - 11) : gr.first_error.line;
            size_t pos = 0;
            while (pos < code.size() && line_no < target_line) {
                if (code[pos] == '\n') ++line_no;
                ++pos;
            }
            const size_t brace_pos = code.find('}', pos);
            if (brace_pos != std::string::npos) {
                code.insert(brace_pos, ";");
                return true;
            }
        } else if (msg.find("expected '}' at end of input") != std::string::npos) {
            code += "\n}";
            return true;
        }
        return false;
    }

    GenerationReport generate_cpp_verified(std::string_view prompt,
                                           const SamplingConfig& cfg_in,
                                           uint32_t max_candidates = 6U,
                                           const CppPromptSymbols* extra_syms = nullptr) const {
        SamplingConfig cfg = cfg_in;
        GenerationReport last_rep{};
        if (!hdr_) {
            last_rep.status = "MODEL_NOT_LOADED";
            return last_rep;
        }
        cfg.domain = DOM_CPP;
        cfg.constraint_flags |= MASK_ENFORCE_SYNTAX;
        static constexpr float kTemps[6] = {0.05f, 0.18f, 0.30f, 0.45f, 0.60f, 0.75f};
        const uint32_t tries = std::clamp(max_candidates, 1U, 6U);
        const uint64_t base_seed = cfg.rng_seed;

        for (uint32_t k = 0; k < tries; ++k) {
            SamplingConfig attempt = cfg;
            attempt.temperature = kTemps[k];
            attempt.rng_seed = base_seed + static_cast<uint64_t>(k) * 7919ULL;
            GenerationReport cand = generate(prompt, attempt, extra_syms);
            if (!cand.success) {
                last_rep = std::move(cand);
                continue;
            }
            SyntaxGateResult gr = run_cpp20_syntax_gate_shared(cand.full_output);
            if (!gr.passed && try_repair_cpp_from_diagnostic(cand.full_output, gr)) {
                gr = run_cpp20_syntax_gate_shared(cand.full_output);
                if (gr.passed && cand.full_output.size() >= cand.prefix_used.size()) {
                    cand.generated_continuation = cand.full_output.substr(cand.prefix_used.size());
                }
            }
            cand.gate_diagnostics = gr.compiler_output;
            cand.last_error_line = gr.first_error.line;
            cand.last_error_col = gr.first_error.col;
            if (gr.passed) {
                cand.gate_verified = true;
                cand.status = "GATE_VERIFIED_OK";
                return cand;
            }
            last_rep = std::move(cand);
        }
        last_rep.gate_verified = false;
        if (last_rep.success) {
            last_rep.status = "GATE_REJECTED";
        }
        return last_rep;
    }

private:
    static const float* probs_or_softmax_ready(const float* p) noexcept { return p; }
};

} // namespace Raven::Generative
