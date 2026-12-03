// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: bench_profiling_tier3.cpp (Raven Native Core C++20)
// Specification: Microarchitectural Profiler for Tier 3 Execution
// Breakdown: % Search & TT vs % PeSTO Eval vs % MoveGen BMI2 vs % SPSC Ring Buffer
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#include <iostream>
#include <fstream>
#include <vector>
#include <chrono>
#include <iomanip>
#include <cmath>
#include "bitboard/FastBoard.hpp"
#include "engine/SearchEngine.hpp"
#include "concurrency/SPSCQueue.hpp"

using namespace Raven::Core;

int main() {
    std::cout << "===============================================================================\n"
              << " NIRVEN LABS - PERFILADOR DE CARGA DE MICROARQUITECTURA (TIER 3)\n"
              << " Sello de Integridad: 0x4E495256454E | Compilado C++20 Clang++ UCRT\n"
              << "===============================================================================\n\n";

    constexpr int ITERATIONS = 10000;
    Bitboard::FastBoard board;
    board.reset();

    Engine::TranspositionTable tt;
    Engine::Searcher searcher(tt);
    Concurrency::SPSCQueue<uint64_t, 1024> spscQueue;

    // 1. Perfilado aislado de Generación de Jugadas (BMI2 _pext_u64)
    std::vector<uint32_t> moveBuf;
    moveBuf.reserve(256);
    auto t0_gen = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < ITERATIONS; ++i) {
        board.generateLegalMoves(moveBuf);
    }
    auto t1_gen = std::chrono::high_resolution_clock::now();
    double durMoveGenNs = std::chrono::duration<double, std::nano>(t1_gen - t0_gen).count() / ITERATIONS;

    // 2. Perfilado aislado de Evaluación Posicional (PeSTO O(1))
    volatile int dummyEval = 0;
    auto t0_eval = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < ITERATIONS; ++i) {
        dummyEval += board.evaluate();
    }
    auto t1_eval = std::chrono::high_resolution_clock::now();
    double durEvalNs = std::chrono::duration<double, std::nano>(t1_eval - t0_eval).count() / ITERATIONS;

    // 3. Perfilado aislado de SPSC Lock-Free Ring Buffer (Push + Pop)
    auto t0_spsc = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < ITERATIONS; ++i) {
        spscQueue.push(0xDEADBEEFCAFEULL);
        uint64_t outVal;
        spscQueue.pop(outVal);
    }
    auto t1_spsc = std::chrono::high_resolution_clock::now();
    double durSpscNs = std::chrono::duration<double, std::nano>(t1_spsc - t0_spsc).count() / ITERATIONS;

    // 4. Perfilado integral de Búsqueda Negamax Alpha-Beta (d=3 Tier 3)
    constexpr int SEARCH_GAMES = 200;
    auto t0_search = std::chrono::high_resolution_clock::now();
    uint64_t totalNodes = 0;
    for (int g = 0; g < SEARCH_GAMES; ++g) {
        tt.clear();
        searcher.findBestMove(board, 3);
        totalNodes += searcher.getStats().nodes.load(std::memory_order_relaxed);
    }
    auto t1_search = std::chrono::high_resolution_clock::now();
    double totalSearchTimeMs = std::chrono::duration<double, std::milli>(t1_search - t0_search).count();
    double timePerSearchUs = (totalSearchTimeMs * 1000.0) / SEARCH_GAMES;

    // Estimación analítica del desglose porcentual de un ciclo completo de entrenamiento
    // En un ciclo de juego típico d=3:
    // Se evalúan N nodos. En cada nodo interior se genera lista de jugadas y se ordena.
    // En cada hoja de quiescence se evalúa PeSTO.
    // Entre jugadas de debate se transmite por SPSC.
    double avgNodesPerSearch = static_cast<double>(totalNodes) / SEARCH_GAMES;
    double estimatedMoveGenTotalNs = avgNodesPerSearch * durMoveGenNs;
    double estimatedEvalTotalNs = avgNodesPerSearch * durEvalNs;
    double estimatedSpscTotalNs = durSpscNs * 2.0; // 2 turnos dialécticos por movimiento
    double totalSearchNs = timePerSearchUs * 1000.0;
    double searchLogicNs = std::max(0.0, totalSearchNs - (estimatedMoveGenTotalNs + estimatedEvalTotalNs));

    double totalCycleNs = estimatedMoveGenTotalNs + estimatedEvalTotalNs + searchLogicNs + estimatedSpscTotalNs;

    double pctSearchLogic = (searchLogicNs / totalCycleNs) * 100.0;
    double pctEval        = (estimatedEvalTotalNs / totalCycleNs) * 100.0;
    double pctMoveGen     = (estimatedMoveGenTotalNs / totalCycleNs) * 100.0;
    double pctSPSC        = (estimatedSpscTotalNs / totalCycleNs) * 100.0;

    std::cout << "-------------------------------------------------------------------------------\n"
              << " MÉTRICAS UNITARIAS EN NANOSEGUNDOS POR OPERACIÓN:\n"
              << "-------------------------------------------------------------------------------\n"
              << " 1. Generación de Jugadas Legales (BMI2 PEXT):  " << std::fixed << std::setprecision(2) << durMoveGenNs << " ns / posición\n"
              << " 2. Evaluación Posicional PeSTO O(1):           " << durEvalNs << " ns / posición\n"
              << " 3. Roundtrip Cola SPSC Lock-Free (L3 Cache):   " << durSpscNs << " ns / mensaje\n"
              << " 4. Búsqueda Negamax d=3 (Promedio):            " << timePerSearchUs << " us / jugada (" << avgNodesPerSearch << " nodos)\n\n"
              << "-------------------------------------------------------------------------------\n"
              << " DISTRIBUCIÓN PORCENTUAL DEL TIEMPO DE CPU (PERFIL TIER 3):\n"
              << "-------------------------------------------------------------------------------\n"
              << " - Lógica Negamax, TT & Move Ordering:  " << std::setprecision(1) << pctSearchLogic << " %\n"
              << " - Generación de Jugadas (BMI2):        " << pctMoveGen << " %\n"
              << " - Evaluación Posicional (PeSTO O(1)):  " << pctEval << " %\n"
              << " - IPC Dialéctico SPSC (Lock-Free L3):  " << pctSPSC << " %\n"
              << "-------------------------------------------------------------------------------\n\n";

    // Exportar a JSON
    auto writeJson = [&](const std::string& path) {
        std::ofstream f(path);
        if (f.is_open()) {
            f << "{\n"
              << "  \"module\": \"bench_profiling_tier3\",\n"
              << "  \"move_generation_ns\": " << durMoveGenNs << ",\n"
              << "  \"pesto_evaluation_ns\": " << durEvalNs << ",\n"
              << "  \"spsc_roundtrip_ns\": " << durSpscNs << ",\n"
              << "  \"search_d3_us\": " << timePerSearchUs << ",\n"
              << "  \"avg_nodes_d3\": " << avgNodesPerSearch << ",\n"
              << "  \"breakdown_pct\": {\n"
              << "    \"search_and_tt\": " << pctSearchLogic << ",\n"
              << "    \"move_generation_bmi2\": " << pctMoveGen << ",\n"
              << "    \"pesto_eval\": " << pctEval << ",\n"
              << "    \"spsc_ipc\": " << pctSPSC << "\n"
              << "  },\n"
              << "  \"watermark\": \"0x4E495256454E\"\n"
              << "}\n";
            f.close();
            std::cout << "Resultados guardados en: " << path << "\n";
        }
    };

    writeJson("D:\\NirvenProyec\\Raven_Native_Core\\bench\\profiling_tier3_results.json");
    writeJson("./01_Arena_y_Cerebro\\profiling_tier3_results.json");

    return 0;
}
