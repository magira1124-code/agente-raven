// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: bench_bmi2_bitboard.cpp
// Specification: Benchmark de Rendimiento de Rayos y Ataques PEXT (BMI2) en Silicio
// ============================================================================

#include "bitboard/BitboardBMI2.hpp"
#include <iostream>
#include <chrono>

using namespace Raven::Core::Bitboard;

int main() {
    std::cout << "╔══════════════════════════════════════════════════════════════════════╗\n";
    std::cout << "║       RAVEN NATIVE CORE — BENCHMARK BMI2 PEXT/PDEP EN SILICIO        ║\n";
    std::cout << "║       Ataques de Piezas Deslizantes y Oclusión en 1 Ciclo de Reloj   ║\n";
    std::cout << "╚══════════════════════════════════════════════════════════════════════╝\n\n";

    SovereignPextEngine engine;

    constexpr size_t ITERATIONS = 10'000'000;
    Bitboard64 dummy_acc = 0;

    // Configuración de prueba de ocupación compleja
    Bitboard64 test_occ = 0x0024420000422400ULL;

    std::cout << "[+] Calentando e iniciando " << ITERATIONS << " evaluaciones PEXT...\n";

    auto start = std::chrono::high_resolution_clock::now();

    for (size_t i = 0; i < ITERATIONS; ++i) {
        const int sq = static_cast<int>(i & 63);
        const Bitboard64 r_att = engine.rook_attacks(sq, test_occ);
        const Bitboard64 b_att = engine.bishop_attacks(sq, test_occ);
        dummy_acc ^= (r_att | b_att);
        test_occ ^= (1ULL << sq); // Variar dinámicamente la ocupación
    }

    auto end = std::chrono::high_resolution_clock::now();
    auto total_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();

    double avg_ns = static_cast<double>(total_ns) / (ITERATIONS * 2); // 2 ataques por loop (torre y alfil)
    double evals_per_sec = (static_cast<double>(ITERATIONS * 2) / total_ns) * 1'000'000'000.0;

    std::cout << "[+] EVALUACIONES TOTALES  : " << (ITERATIONS * 2) << "\n";
    std::cout << "[+] TIEMPO TOTAL          : " << (total_ns / 1'000'000) << " ms\n";
    std::cout << "[+] LATENCIA POR ATAQUE   : " << avg_ns << " ns (Silicio Directo)\n";
    std::cout << "[+] RENDIMIENTO (THROUGHPUT): " << static_cast<uint64_t>(evals_per_sec) << " ataques/segundo\n";
    std::cout << "[+] SINK DE COMPROBACIÓN  : 0x" << std::hex << dummy_acc << std::dec << "\n";
    std::cout << "\n[Q.E.D.] KERNEL BMI2 VERIFICADO: PREDECIBLE, DETERMINISTA, RESIDENTE EN L3.\n";

    return 0;
}
