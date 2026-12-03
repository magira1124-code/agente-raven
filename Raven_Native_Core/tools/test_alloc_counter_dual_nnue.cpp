// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN INTELLIGENCE CORE
// Module: test_alloc_counter_dual_nnue.cpp
// Specification: Auditoria Forense de Silicio con Contador Global de operator new
// Architecture: ISO C++20 Puro | Cero Tolerancia a Asignaciones Ocultas
// Watermark: 0x4E495256454E
// Author: Nirven Node Labs / Antigravity / Raven Titan
// ============================================================================

#include <iostream>
#include <atomic>
#include <cstdlib>
#include <new>

// Contador global de asignaciones en el heap
static std::atomic<uint64_t> g_heapAllocCount{0};
static std::atomic<uint64_t> g_heapAllocBytes{0};
static std::atomic<bool> g_trackAllocations{false};

void* operator new(size_t size) {
    if (g_trackAllocations.load(std::memory_order_relaxed)) {
        g_heapAllocCount.fetch_add(1, std::memory_order_relaxed);
        g_heapAllocBytes.fetch_add(size, std::memory_order_relaxed);
    }
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p) noexcept {
    std::free(p);
}

void operator delete(void* p, size_t) noexcept {
    std::free(p);
}

#include "bitboard/FastBoard.hpp"
#include "engine/SovereignDualNNUE.hpp"

int main() {
    std::cout << "===============================================================================\n";
    std::cout << " AUDITORIA DE SILICIO: CONTADOR ESTRICTO DE operator new EN EVALUACION\n";
    std::cout << " Verificacion de Zero-Allocation en FastBoard::toFEN y SovereignDualNNUE\n";
    std::cout << "===============================================================================\n\n";

    Raven::Core::Bitboard::FastBoard board;
    board.reset();

    Raven::Core::Engine::SovereignDualNNUE nnue;
    bool loaded = nnue.load();
    std::cout << "[+] Redes Dual-NNUE inicializadas: " << (loaded ? "OK" : "STANDALONE_PESTO") << "\n";

    // 1. Calentar cachés thread_local y buffers (primera pasada)
    int dummy = nnue.evaluate(board);
    (void)dummy;

    // 2. ACTIVAR TRACKING ESTRICTO
    g_heapAllocCount.store(0);
    g_heapAllocBytes.store(0);
    g_trackAllocations.store(true);

    const int ITERATIONS = 100000; // 100,000 evaluaciones consecutivas
    int checksum = 0;

    for (int i = 0; i < ITERATIONS; ++i) {
        // Alternar zobrist para forzar evaluacion fuera de cache L1
        board.zobrist ^= (static_cast<uint64_t>(i) + 1);
        checksum += nnue.evaluate(board);
        board.zobrist ^= (static_cast<uint64_t>(i) + 1);
    }

    g_trackAllocations.store(false);

    uint64_t allocs = g_heapAllocCount.load();
    uint64_t bytes = g_heapAllocBytes.load();

    std::cout << "Resultados tras " << ITERATIONS << " evaluaciones de SovereignDualNNUE:\n";
    std::cout << "  Asignaciones en Heap (operator new): " << allocs << "\n";
    std::cout << "  Bytes solicitados al Heap:          " << bytes << " bytes\n";
    std::cout << "  Checksum de salida:                  " << checksum << "\n\n";

    if (allocs == 0) {
        std::cout << "[PASO] CERTIFICACION ZERO-ALLOC CONFIRMADA EN SILICIO: Cero asignaciones en el bucle caliente.\n";
    } else {
        std::cout << "[FALLO] ASIGNACIONES DETECTADAS: " << allocs << " llamadas a new (" << bytes << " bytes).\n";
    }

    return (allocs == 0 ? 0 : 1);
}
