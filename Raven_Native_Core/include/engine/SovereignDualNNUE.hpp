// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: SovereignDualNNUE.hpp (Raven Native Core C++20)
// Specification: Evaluador Dual-NNUE HalfKAv2_hm (3650+ ELO Superhumano)
// Big Net: nn-1111cefa1111.nnue (133 MiB, 22528 -> 3072x2 -> 15 -> 32 -> 1)
// Small Net: nn-37f18f62d772.nnue (3.5 MiB, 22528 -> 128x2 -> 15 -> 32 -> 1)
// Vectorización: AVX2 / BMI2 Puro Silicio | Zero Allocations en Loop de Búsqueda
// Concurrencia: std::atomic<bool> thread-safe + thread_local per-core caches
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan (Alpha/Beta) + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <string>
#include <memory>
#include <cstdint>
#include <atomic>
#include "../bitboard/FastBoard.hpp"

namespace Raven::Core::Engine {

class SovereignDualNNUE {
private:
    struct Impl;
    std::unique_ptr<Impl> pImpl;
    std::atomic<bool> loaded{false};

public:
    SovereignDualNNUE();
    ~SovereignDualNNUE();

    SovereignDualNNUE(const SovereignDualNNUE&) = delete;
    SovereignDualNNUE& operator=(const SovereignDualNNUE&) = delete;
    SovereignDualNNUE(SovereignDualNNUE&& other) noexcept;
    SovereignDualNNUE& operator=(SovereignDualNNUE&& other) noexcept;

    bool load();
    [[nodiscard]] bool isLoaded() const noexcept {
        return loaded.load(std::memory_order_acquire);
    }

    // Evaluación directa desde FastBoard con negamax perspective
    [[nodiscard]] int evaluate(const Bitboard::FastBoard& board) const noexcept;

    // Evaluación directa desde cadena FEN
    [[nodiscard]] int evaluateFEN(const std::string& fen) const noexcept;
};

} // namespace Raven::Core::Engine
