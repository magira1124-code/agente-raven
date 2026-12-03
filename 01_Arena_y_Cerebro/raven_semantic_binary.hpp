// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN INTELLIGENCE CORE
// Module: raven_semantic_binary.hpp
// Specification: Formato Binario Semantico Soberano (.rvsb / Raven Sovereign Binary)
// Architecture: ISO C++17 Nativo Puro | Cero Dependencias | SIMD AVX2 Ready
// Author: Raven Titan Engine / NirvenLabs
// ============================================================================

#ifndef RAVEN_SEMANTIC_BINARY_HPP
#define RAVEN_SEMANTIC_BINARY_HPP

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <string_view>
#include <array>
#include <vector>
#include <cmath>
#include <iostream>

#if defined(__x86_64__) || defined(_M_X64)
    #if defined(__AVX2__) || (defined(_MSC_VER) && defined(__AVX2__))
        #include <immintrin.h>
        #define RVSB_HAS_AVX2 1
    #endif
#endif

namespace Raven::Binary {

    // Magic Bytes: 'R', 'V', 'S', 'B' (0x42535652 en Little-Endian)
    constexpr uint32_t RVSB_MAGIC = 0x42535652;
    constexpr uint16_t RVSB_VERSION_1_0 = 0x0100;

    // Tipos de Cuantizacion
    enum QuantType : uint8_t {
        QUANT_FP32        = 0, // 32-bit IEEE 754 Floating Point
        QUANT_FP16        = 1, // 16-bit Half Precision
        QUANT_INT8_SYMM   = 2, // 8-bit Symmetric Integer [-127, 127]
        QUANT_INT4_PACKED = 3  // 4-bit Packed Integers (2 por byte)
    };

    // Flags de Capacidad de Hardware
    enum HeaderFlags : uint8_t {
        FLAG_NONE               = 0x00,
        FLAG_ALIGNED_64B        = 0x01, // Payloads alineados a linea de cache L1D (64 bytes)
        FLAG_AVX2_OPTIMIZED     = 0x02, // Pesos organizados para registro __m256
        FLAG_RELATIONAL_GRAPH   = 0x04, // Contiene aristas semanticas relacionales
        FLAG_COMPACT_STRINGS    = 0x08, // String Pool con indexacion relativa
        FLAG_GENERATIVE_LEXICON = 0x10, // Matriz lexica y vocabulario autorregresivo
        FLAG_ORACLE_CONSTRAINED = 0x20  // Decodificacion enmascarada por oraculo determinista
    };

    // Categorias Semanticas
    enum SemanticCategory : uint16_t {
        CAT_GENERAL_LOGIC         = 1,  // Control de flujo, AST basico
        CAT_SECURITY_CVE          = 2,  // Vulnerabilidades, Reentrancy, Overflow
        CAT_CHESS_TACTIC          = 3,  // Aperturas, sacrificios, ataques dobles
        CAT_MAUI_HIEROGLYPH       = 4,  // Jeroglificos egipcios MAUI-L
        CAT_RPA_ACTION            = 5,  // Acciones de sistema, archivos, sockets
        CAT_NEURAL_WEIGHT         = 6,  // Pesos sinapticos y activaciones NNUE
        CAT_CONVERSATIONAL_INTENT = 7,  // Slots semanticos y gramaticas de dialogo
        CAT_ORACLE_CONSTRAINT     = 8   // Mascaras duras y axiomas de no-alucinacion
    };

    // Tipos de Relaciones en el Grafo Semantico
    enum RelationType : uint16_t {
        REL_IS_A              = 1,  // Jerarquia ontologica (ej: Reentrancy -> CVE)
        REL_CALLS             = 2,  // Dependencia funcional
        REL_COUNTER_TACTIC    = 3,  // Respuesta tactica directa en combate
        REL_EXPLOITS          = 4,  // Vector de ataque a vulnerabilidad
        REL_REMEDIATES        = 5,  // Parche defensivo que mitiga el riesgo
        REL_ASSOCIATED_WITH   = 6   // Co-ocurrencia semantica estadistica
    };

    // ========================================================================
    // 1. CABECERA MAESTRA (.RVSB) - Exactamente 64 bytes (L1 Cache Line)
    // ========================================================================
    #pragma pack(push, 1)
    struct alignas(64) RVSBHeader {
        uint32_t magic;               // 0x42535652 ('RVSB')
        uint16_t version;             // Version del formato (0x0110)
        uint8_t  quant_type;          // Tipo de cuantizacion (QuantType)
        uint8_t  flags;               // Flags de cabecera (HeaderFlags)
        uint16_t embedding_dim;       // Dimension de los tensores semanticos (D, ej: 128)
        uint16_t num_relations;       // Total de aristas relacionales (E)
        uint32_t num_concepts;        // Total de conceptos / nodos (N)
        uint64_t offset_concepts;     // Offset absoluto al indice conceptual (16..23)
        uint64_t offset_tensors;      // Offset absoluto al payload de tensores (24..31)
        uint64_t offset_relations;    // Offset absoluto al grafo de relaciones (32..39)
        uint64_t offset_strings;      // Offset absoluto al pool de cadenas UTF-8 (40..47)
        uint64_t file_size;           // Tamano total del archivo binario en bytes (48..55)
        uint64_t checksum_fnv1a;      // Checksum de verificacion de integridad (56..63)
    };
    static_assert(sizeof(RVSBHeader) == 64, "RVSBHeader debe ocupar exactamente 64 bytes");

    // ========================================================================
    // 2. ENTRADA DEL INDICE CONCEPTUAL - Exactamente 32 bytes
    // ========================================================================
    struct RVSBConceptEntry {
        uint64_t hash_id;             // Hash FNV-1a de 64 bits del simbolo/concepto
        uint16_t category_id;         // Categoria semantica (SemanticCategory)
        uint16_t flags;               // Flags de activacion / relevancia
        uint32_t tensor_idx;          // Indice del vector en el payload de tensores
        uint32_t label_offset;        // Offset en el String Pool para el nombre legible
        uint32_t payload_offset;      // Offset en el String Pool para el codigo o snippet
        uint32_t payload_len;         // Longitud en bytes del snippet de codigo
        uint32_t reserved;            // Padding a exactamente 32 bytes
    };
    static_assert(sizeof(RVSBConceptEntry) == 32, "RVSBConceptEntry debe ocupar exactamente 32 bytes");

    // ========================================================================
    // 3. ENTRADA DE RELACION SEMANTICA - Exactamente 16 bytes
    // ========================================================================
    struct RVSBRelationEntry {
        uint32_t src_concept_idx;     // Indice del concepto de origen
        uint16_t relation_type;       // Tipo de relacion (RelationType)
        uint16_t flags;               // Flags de la arista
        uint32_t dst_concept_idx;     // Indice del concepto de destino
        int16_t  weight;              // Peso cuantizado [-32768, 32767]
        uint16_t reserved;            // Padding a 16 bytes
    };
    static_assert(sizeof(RVSBRelationEntry) == 16, "RVSBRelationEntry debe ocupar exactamente 16 bytes");

    // ========================================================================
    // 4. CABECERA LEXICA SOBERANA (AUTORREGRESIVA) - Exactamente 32 bytes
    // ========================================================================
    struct alignas(32) RVSBLexiconHeader {
        uint32_t vocab_size;          // Tamano del vocabulario BPE (ej: 8192 o 32000)
        uint16_t hidden_dim;          // Dimension de proyeccion de atencion (ej: 256, 512)
        uint16_t num_layers;          // Numero de bloques de transformacion
        uint16_t context_window;      // Ventana de contexto maximo en tokens (ej: 512, 1024)
        uint16_t flags;               // Flags de cuantizacion lexica (HeaderFlags)
        uint32_t reserved;            // Padding a 32 bytes
        uint64_t offset_vocab_tokens; // Offset absoluto al pool de tokens BPE
        uint64_t offset_weights;      // Offset absoluto a los tensores neuronales
    };
    static_assert(sizeof(RVSBLexiconHeader) == 32, "RVSBLexiconHeader debe ocupar exactamente 32 bytes");
    #pragma pack(pop)

    // ========================================================================
    // 4. HASH FNV-1a (64-bit) CONSTEXPR PARA BUSQUEDA O(1)
    // ========================================================================
    constexpr uint64_t fnv1a_64(std::string_view str) noexcept {
        uint64_t hash = 0xcbf29ce484222325ULL;
        for (char c : str) {
            hash ^= static_cast<uint8_t>(c);
            hash *= 0x100000001b3ULL;
        }
        return hash;
    }

    // ========================================================================
    // 5. KERNEL DE VECTORIZACION SIMD AVX2 / ESCALAR (CERO DEPENDENCIAS)
    // ========================================================================
    inline float dot_product_simd(const float* a, const float* b, size_t dim) noexcept {
#if defined(RVSB_HAS_AVX2)
        __m256 sum = _mm256_setzero_ps();
        size_t i = 0;
        for (; i + 7 < dim; i += 8) {
            __m256 va = _mm256_loadu_ps(&a[i]);
            __m256 vb = _mm256_loadu_ps(&b[i]);
            sum = _mm256_fmadd_ps(va, vb, sum);
        }

        alignas(32) float buffer[8];
        _mm256_store_ps(buffer, sum);
        float total = buffer[0] + buffer[1] + buffer[2] + buffer[3] +
                      buffer[4] + buffer[5] + buffer[6] + buffer[7];

        for (; i < dim; ++i) {
            total += a[i] * b[i];
        }
        return total;
#else
        float total = 0.0f;
        for (size_t i = 0; i < dim; ++i) {
            total += a[i] * b[i];
        }
        return total;
#endif
    }

    inline float cosine_similarity_simd(const float* a, const float* b, size_t dim) noexcept {
        float dot = dot_product_simd(a, b, dim);
        float norm_a = dot_product_simd(a, a, dim);
        float norm_b = dot_product_simd(b, b, dim);
        if (norm_a <= 1e-8f || norm_b <= 1e-8f) return 0.0f;
        return dot / (std::sqrt(norm_a) * std::sqrt(norm_b));
    }

    // ========================================================================
    // 6. KERNEL INT8 CUANTIZADO SIMD AVX2 (32 Operaciones por Ciclo de Reloj)
    // ========================================================================
    inline int32_t dot_product_int8_simd(const int8_t* a, const int8_t* b, size_t dim) noexcept {
#if defined(RVSB_HAS_AVX2)
        __m256i sum = _mm256_setzero_si256();
        size_t i = 0;
        for (; i + 31 < dim; i += 32) {
            __m256i va = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&a[i]));
            __m256i vb = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(&b[i]));

            __m128i va_lo = _mm256_castsi256_si128(va);
            __m128i vb_lo = _mm256_castsi256_si128(vb);
            __m128i va_hi = _mm256_extracti128_si256(va, 1);
            __m128i vb_hi = _mm256_extracti128_si256(vb, 1);

            __m256i lo16_a = _mm256_cvtepi8_epi16(va_lo);
            __m256i lo16_b = _mm256_cvtepi8_epi16(vb_lo);
            __m256i hi16_a = _mm256_cvtepi8_epi16(va_hi);
            __m256i hi16_b = _mm256_cvtepi8_epi16(vb_hi);

            __m256i prod_lo = _mm256_madd_epi16(lo16_a, lo16_b);
            __m256i prod_hi = _mm256_madd_epi16(hi16_a, hi16_b);

            sum = _mm256_add_epi32(sum, _mm256_add_epi32(prod_lo, prod_hi));
        }

        alignas(32) int32_t buf[8];
        _mm256_store_si256(reinterpret_cast<__m256i*>(buf), sum);
        int32_t total = buf[0] + buf[1] + buf[2] + buf[3] + buf[4] + buf[5] + buf[6] + buf[7];

        for (; i < dim; ++i) {
            total += static_cast<int32_t>(a[i]) * static_cast<int32_t>(b[i]);
        }
        return total;
#else
        int32_t total = 0;
        for (size_t i = 0; i < dim; ++i) {
            total += static_cast<int32_t>(a[i]) * static_cast<int32_t>(b[i]);
        }
        return total;
#endif
    }

    // Activacion Clipped ReLU Cuantizada O(1) Branchless
    inline int32_t crelu_int32(int32_t val, int32_t min_val = 0, int32_t max_val = 255) noexcept {
        return (val < min_val) ? min_val : ((val > max_val) ? max_val : val);
    }

    // ========================================================================
    // 7. MOTOR DE MUESTREO Y ENMASCARAMIENTO DURO (LOGIT MASKING ZERO-HALLUCINATION)
    // ========================================================================
    namespace OracleDecoder {
        constexpr float NEG_INFINITY = -1.0e30f;

        // Enmascaramiento duro sobre lista de tokens prohibidos por el oraculo (ej: AINE en Dengue)
        inline void mask_banned_tokens(float* logits, size_t vocab_size, const uint32_t* banned_tokens, size_t count) noexcept {
            for (size_t i = 0; i < count; ++i) {
                uint32_t idx = banned_tokens[i];
                if (idx < vocab_size) {
                    logits[idx] = NEG_INFINITY;
                }
            }
        }

        // Forzado determinista de token exacto (ej: codigo CIE-10 inmutable o importe numerico)
        inline void force_deterministic_token(float* logits, size_t vocab_size, uint32_t forced_token) noexcept {
            for (size_t i = 0; i < vocab_size; ++i) {
                logits[i] = (i == forced_token) ? 100.0f : NEG_INFINITY;
            }
        }

        // Softmax numericamente estable con sustraccion de maximo
        inline void softmax(float* logits, size_t vocab_size) noexcept {
            float max_l = NEG_INFINITY;
            for (size_t i = 0; i < vocab_size; ++i) {
                if (logits[i] > max_l) max_l = logits[i];
            }
            float sum = 0.0f;
            for (size_t i = 0; i < vocab_size; ++i) {
                if (logits[i] > NEG_INFINITY + 1.0f) {
                    logits[i] = std::exp(logits[i] - max_l);
                    sum += logits[i];
                } else {
                    logits[i] = 0.0f;
                }
            }
            float inv_sum = (sum > 1e-12f) ? (1.0f / sum) : 0.0f;
            for (size_t i = 0; i < vocab_size; ++i) {
                logits[i] *= inv_sum;
            }
        }

        // Muestreo Greedy (ArgMax) O(N) branchless
        inline uint32_t sample_greedy(const float* probs, size_t vocab_size) noexcept {
            uint32_t best_idx = 0;
            float best_val = -1.0f;
            for (size_t i = 0; i < vocab_size; ++i) {
                if (probs[i] > best_val) {
                    best_val = probs[i];
                    best_idx = static_cast<uint32_t>(i);
                }
            }
            return best_idx;
        }
    }

} // namespace Raven::Binary

#endif // RAVEN_SEMANTIC_BINARY_HPP
