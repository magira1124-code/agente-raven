// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: SovereignNNUE.hpp (Raven Native Core C++20)
// Specification: Micro-Red Neuronal NNUE RVTN_NUE (768 -> 128x2 -> 1)
// Architecture: AVX2 Vector Intrinsics | Dual ClippedReLU | Lazy Evaluation
// Autor Principal & Creador: Nirven Node Labs
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <array>
#include <vector>
#include <string>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <cmath>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

#include "../bitboard/FastBoard.hpp"

namespace Raven::Core::Engine {

// Acumulador Incremental Dual de 64 bytes para Inferencia Vectorial O(1)
struct alignas(64) NNUEAccumulator {
    alignas(64) std::array<float, 128> w{};
    alignas(64) std::array<float, 128> b{};
};

class SovereignNNUE {
public:
    static constexpr int INPUT_FEATURES = 768; // 12 piezas * 64 casillas
    static constexpr int HIDDEN_DIM = 128;
    static constexpr int OUTPUT_DIM = 256;
    static constexpr size_t EXPECTED_FILE_SIZE = 394784;

private:
    alignas(64) std::array<float, HIDDEN_DIM> featureBiases{};
    alignas(64) std::vector<float> featureWeights;
    float outputBias{0.0f};
    alignas(64) std::array<float, OUTPUT_DIM> outputWeights{};
    bool loaded{false};

public:
    SovereignNNUE() : featureWeights(INPUT_FEATURES * HIDDEN_DIM, 0.0f) {}

    [[nodiscard]] bool isLoaded() const noexcept {
        return loaded;
    }

    bool load(const std::string& primaryPath = "./01_Arena_y_Cerebro\\memory_data\\Raven_Titan_Sovereign.bin") {
        std::vector<std::string> candidatePaths = {
            primaryPath,
            "Raven_Core_Lib/brain/Raven_Titan_Sovereign.bin",
            "../Raven_Core_Lib/brain/Raven_Titan_Sovereign.bin",
            "../../Raven_Core_Lib/brain/Raven_Titan_Sovereign.bin",
            "repos/raven-sovereign-suite/Raven_Core_Lib/brain/Raven_Titan_Sovereign.bin",
            "01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin",
            "../01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin",
            "../../01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin",
            "repos/raven-sovereign-suite/01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin",
            "./01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin",
            "../01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin",
            "01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin",
            "./06_Data_Engine\\Raven_Titan_Sovereign.bin",
            "../06_Data_Engine/Raven_Titan_Sovereign.bin"
        };

        for (const auto& path : candidatePaths) {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file.is_open()) continue;

            std::streamsize fileSize = file.tellg();
            if (fileSize < static_cast<std::streamsize>(EXPECTED_FILE_SIZE)) {
                file.close();
                continue;
            }

            file.seekg(0, std::ios::beg);

            // 1. Leer cabecera (28 bytes)
            char magic[8]{0};
            file.read(magic, 8);
            if (std::string(magic, 8) != "RVTN_NUE") {
                file.close();
                continue;
            }

            uint32_t version = 0, inDim = 0, hidDim = 0, outDim = 0;
            float scale = 0.0f;
            file.read(reinterpret_cast<char*>(&version), 4);
            file.read(reinterpret_cast<char*>(&inDim), 4);
            file.read(reinterpret_cast<char*>(&hidDim), 4);
            file.read(reinterpret_cast<char*>(&outDim), 4);
            file.read(reinterpret_cast<char*>(&scale), 4);

            if (inDim != INPUT_FEATURES || hidDim != HIDDEN_DIM || outDim != OUTPUT_DIM) {
                file.close();
                continue;
            }

            // 2. Leer Biases de Características (Offset 28: 128 float32 = 512 bytes)
            file.read(reinterpret_cast<char*>(featureBiases.data()), HIDDEN_DIM * sizeof(float));

            // 3. Leer Pesos del Feature Transformer (Offset 540: 768 * 128 float32 = 393,216 bytes)
            file.read(reinterpret_cast<char*>(featureWeights.data()), INPUT_FEATURES * HIDDEN_DIM * sizeof(float));

            // 4. Leer Output Bias (Offset 393756: 1 float32 = 4 bytes)
            file.read(reinterpret_cast<char*>(&outputBias), sizeof(float));

            // 5. Leer Output Weights (Offset 393760: 256 float32 = 1,024 bytes)
            file.read(reinterpret_cast<char*>(outputWeights.data()), OUTPUT_DIM * sizeof(float));

            file.close();
            loaded = true;
            return true;
        }

        return false;
    }

    // Adición incremental de característica O(1) (16 instrucciones AVX2)
    void addFeature(NNUEAccumulator& acc, int p, int sq) const noexcept {
        int pIdx = p;
        int pIdxFlipped = (p < 6) ? (p + 6) : (p - 6);
        int sqFlipped = sq ^ 56;
        const float* wW = &featureWeights[(pIdx * 64 + sq) * HIDDEN_DIM];
        const float* wB = &featureWeights[(pIdxFlipped * 64 + sqFlipped) * HIDDEN_DIM];
#if defined(__AVX2__)
        for (int h = 0; h < HIDDEN_DIM; h += 8) {
            __m256 curW = _mm256_load_ps(&acc.w[h]);
            __m256 addW = _mm256_loadu_ps(&wW[h]);
            _mm256_store_ps(&acc.w[h], _mm256_add_ps(curW, addW));

            __m256 curB = _mm256_load_ps(&acc.b[h]);
            __m256 addB = _mm256_loadu_ps(&wB[h]);
            _mm256_store_ps(&acc.b[h], _mm256_add_ps(curB, addB));
        }
#else
        for (int h = 0; h < HIDDEN_DIM; ++h) {
            acc.w[h] += wW[h];
            acc.b[h] += wB[h];
        }
#endif
    }

    // Sustracción incremental de característica O(1) (16 instrucciones AVX2)
    void subFeature(NNUEAccumulator& acc, int p, int sq) const noexcept {
        int pIdx = p;
        int pIdxFlipped = (p < 6) ? (p + 6) : (p - 6);
        int sqFlipped = sq ^ 56;
        const float* wW = &featureWeights[(pIdx * 64 + sq) * HIDDEN_DIM];
        const float* wB = &featureWeights[(pIdxFlipped * 64 + sqFlipped) * HIDDEN_DIM];
#if defined(__AVX2__)
        for (int h = 0; h < HIDDEN_DIM; h += 8) {
            __m256 curW = _mm256_load_ps(&acc.w[h]);
            __m256 subW = _mm256_loadu_ps(&wW[h]);
            _mm256_store_ps(&acc.w[h], _mm256_sub_ps(curW, subW));

            __m256 curB = _mm256_load_ps(&acc.b[h]);
            __m256 subB = _mm256_loadu_ps(&wB[h]);
            _mm256_store_ps(&acc.b[h], _mm256_sub_ps(curB, subB));
        }
#else
        for (int h = 0; h < HIDDEN_DIM; ++h) {
            acc.w[h] -= wW[h];
            acc.b[h] -= wB[h];
        }
#endif
    }

    // Inicialización del acumulador completo desde la raíz
    void computeFullAccumulator(const Bitboard::FastBoard& board, NNUEAccumulator& acc) const noexcept {
#if defined(__AVX2__)
        for (int h = 0; h < HIDDEN_DIM; h += 8) {
            __m256 b = _mm256_load_ps(&featureBiases[h]);
            _mm256_store_ps(&acc.w[h], b);
            _mm256_store_ps(&acc.b[h], b);
        }
#else
        std::copy(featureBiases.begin(), featureBiases.end(), acc.w.begin());
        std::copy(featureBiases.begin(), featureBiases.end(), acc.b.begin());
#endif
        for (int p = 0; p < 12; ++p) {
            Bitboard::Bitboard64 b = board.pieces[p];
            while (b) {
                int sq = Bitboard::lsb(b);
                addFeature(acc, p, sq);
                b &= (b - 1);
            }
        }
    }

    // Evaluación Ultra-Rápida O(1) desde el Acumulador (Solo Capa de Salida: 16 instrucciones AVX2)
    [[nodiscard]] int evaluateAccumulator(const NNUEAccumulator& acc, bool turnWhite, int pestoCp) const noexcept {
        if (!loaded) return pestoCp;

        const float* myAcc = turnWhite ? acc.w.data() : acc.b.data();
        const float* oppAcc = turnWhite ? acc.b.data() : acc.w.data();

#if defined(__AVX2__)
        __m256 sum256 = _mm256_setzero_ps();
        const __m256 zero = _mm256_setzero_ps();
        const __m256 one = _mm256_set1_ps(1.0f);
        for (int h = 0; h < HIDDEN_DIM; h += 8) {
            __m256 myA = _mm256_min_ps(_mm256_max_ps(_mm256_load_ps(&myAcc[h]), zero), one);
            __m256 oppA = _mm256_min_ps(_mm256_max_ps(_mm256_load_ps(&oppAcc[h]), zero), one);
            __m256 wMy = _mm256_load_ps(&outputWeights[h]);
            __m256 wOpp = _mm256_load_ps(&outputWeights[HIDDEN_DIM + h]);
            sum256 = _mm256_add_ps(sum256, _mm256_add_ps(_mm256_mul_ps(myA, wMy), _mm256_mul_ps(oppA, wOpp)));
        }
        alignas(32) float temp[8];
        _mm256_store_ps(temp, sum256);
        float out = outputBias + (temp[0] + temp[1] + temp[2] + temp[3] + temp[4] + temp[5] + temp[6] + temp[7]);
#else
        float out = outputBias;
        for (int h = 0; h < HIDDEN_DIM; ++h) {
            float actMy = std::clamp(myAcc[h], 0.0f, 1.0f);
            float actOpp = std::clamp(oppAcc[h], 0.0f, 1.0f);
            out += actMy * outputWeights[h] + actOpp * outputWeights[HIDDEN_DIM + h];
        }
#endif
        int nnueCp = static_cast<int>(std::round(out * 120.0f));
        return static_cast<int>(std::round(nnueCp * 0.50f + pestoCp * 0.50f));
    }

    // Inferencia Híbrida Calibrada (PeSTO O(1) + NNUE RVTN_NUE)
    [[nodiscard]] int evaluate(const Bitboard::FastBoard& board, int pestoCp) const noexcept {
        if (!loaded) return pestoCp;
        NNUEAccumulator acc;
        computeFullAccumulator(board, acc);
        return evaluateAccumulator(acc, board.turnWhite, pestoCp);
    }
};

} // namespace Raven::Core::Engine
