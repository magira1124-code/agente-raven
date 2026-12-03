// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Module: SovereignDualNNUE.cpp (Raven Native Core C++20)
// Specification: Implementación del Evaluador Dual-NNUE Superhumano (3650+ ELO)
// Concurrencia: std::call_once atómico integral + thread_local per-core caches
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan (Alpha/Beta) + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#include "engine/SovereignDualNNUE.hpp"
#include "engine/SovereignNNUE.hpp"
#include <iostream>
#include <mutex>
#include <array>

#if __has_include("types.h")
#define RAVEN_HAS_SF_NNUE_HEADERS 1
#include "types.h"
#include "bitboard.h"
#include "position.h"
#include "evaluate.h"
#include "nnue/network.h"
#else
#define RAVEN_HAS_SF_NNUE_HEADERS 0
#endif

namespace Raven::Core::Engine {

struct ThreadEvalCache {
    struct Entry {
        uint64_t key{0};
        int16_t score{0};
    };
    static constexpr size_t SIZE = 65536; // 65K entradas locales por núcleo (1 MB L2)
    static constexpr size_t MASK = SIZE - 1;
    std::array<Entry, SIZE> entries{};
};

#if RAVEN_HAS_SF_NNUE_HEADERS
struct SovereignDualNNUE::Impl {
    Stockfish::Eval::NNUE::Networks networks;

    Impl() : networks(
        Stockfish::Eval::NNUE::NetworkBig({EvalFileDefaultNameBig, "None", ""}, Stockfish::Eval::NNUE::EmbeddedNNUEType::BIG),
        Stockfish::Eval::NNUE::NetworkSmall({EvalFileDefaultNameSmall, "None", ""}, Stockfish::Eval::NNUE::EmbeddedNNUEType::SMALL)
    ) {}
};
#else
struct SovereignDualNNUE::Impl {
    SovereignNNUE nativeNnue;
    Impl() = default;
};
#endif

SovereignDualNNUE::SovereignDualNNUE() : pImpl(std::make_unique<Impl>()) {}
SovereignDualNNUE::~SovereignDualNNUE() = default;

SovereignDualNNUE::SovereignDualNNUE(SovereignDualNNUE&& other) noexcept
    : pImpl(std::move(other.pImpl)), loaded(other.loaded.load(std::memory_order_relaxed)) {}

SovereignDualNNUE& SovereignDualNNUE::operator=(SovereignDualNNUE&& other) noexcept {
    if (this != &other) {
        pImpl = std::move(other.pImpl);
        loaded.store(other.loaded.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }
    return *this;
}

bool SovereignDualNNUE::load() {
    static std::once_flag initFlag;
    static bool initSuccess = false;

    std::call_once(initFlag, [this]() {
#if RAVEN_HAS_SF_NNUE_HEADERS
        try {
            Stockfish::Bitboards::init();
            Stockfish::Position::init();
            pImpl->networks.big.load("", EvalFileDefaultNameBig);
            pImpl->networks.small.load("", EvalFileDefaultNameSmall);
            initSuccess = true;
        } catch (const std::exception& e) {
            std::cerr << "[-] Error critico al inicializar redes Dual-NNUE: " << e.what() << "\n";
            initSuccess = false;
        } catch (...) {
            std::cerr << "[-] Error desconocido al inicializar redes Dual-NNUE.\n";
            initSuccess = false;
        }
#else
        // En compilacion soberana C++20 sin cabeceras externas, usa SovereignNNUE AVX2
        bool ok = pImpl->nativeNnue.load("memory_data/Raven_Titan_Sovereign.bin");
        if (!ok) ok = pImpl->nativeNnue.load("../01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin");
        if (!ok) ok = pImpl->nativeNnue.load("01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin");
        if (!ok) ok = pImpl->nativeNnue.load("./01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin");
        initSuccess = ok;
#endif
    });

    loaded.store(initSuccess, std::memory_order_release);
    return initSuccess;
}

int SovereignDualNNUE::evaluate(const Bitboard::FastBoard& board) const noexcept {
    if (!loaded.load(std::memory_order_acquire)) return board.evaluate();

    if (board.isInCheck()) {
        return board.evaluate();
    }

#if RAVEN_HAS_SF_NNUE_HEADERS
    thread_local ThreadEvalCache l1Cache;
    uint64_t key = board.zobrist;
    size_t idx = key & ThreadEvalCache::MASK;
    if (l1Cache.entries[idx].key == key && key != 0) {
        return l1Cache.entries[idx].score;
    }

    thread_local std::string fenBuffer;
    if (fenBuffer.capacity() < 96) fenBuffer.reserve(96);
    board.toFEN(fenBuffer);
    int score = evaluateFEN(fenBuffer);
    l1Cache.entries[idx] = { key, static_cast<int16_t>(score) };
    return score;
#else
    if (pImpl->nativeNnue.isLoaded()) {
        int pesto = board.evaluate();
        return pImpl->nativeNnue.evaluate(board, pesto);
    }
    return board.evaluate();
#endif
}

int SovereignDualNNUE::evaluateFEN(const std::string& fen) const noexcept {
    if (!loaded.load(std::memory_order_acquire)) return 0;

#if RAVEN_HAS_SF_NNUE_HEADERS
    thread_local Stockfish::StateInfo si;
    thread_local Stockfish::Position pos;
    thread_local std::unique_ptr<Stockfish::Eval::NNUE::AccumulatorCaches> pCaches;

    if (!pCaches) {
        pCaches = std::make_unique<Stockfish::Eval::NNUE::AccumulatorCaches>(pImpl->networks);
    }

    pos.set(fen, false, &si);
    if (pos.checkers()) {
        return 0;
    }

    Stockfish::Value val = Stockfish::Eval::evaluate(pImpl->networks, pos, *pCaches, Stockfish::VALUE_ZERO);
    return static_cast<int>(val);
#else
    (void)fen;
    return 0;
#endif
}

} // namespace Raven::Core::Engine
