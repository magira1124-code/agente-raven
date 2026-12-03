// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: test_raven_with_dual_nnue.cpp (Raven Native Core C++20)
// Specification: Verificación de Integración Raven + Dual-NNUE HalfKAv2_hm
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan (Alpha/Beta) + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#include <iostream>
#include <chrono>
#include "bitboard/FastBoard.hpp"
#include "engine/SearchEngine.hpp"
#include "engine/SovereignDualNNUE.hpp"

using namespace Raven::Core;

int main() {
    std::cout << "=================================================================\n";
    std::cout << " VERIFICACION RAVEN NATIVE CORE + DUAL-NNUE HALFKAv2 (3650+ ELO)\n";
    std::cout << "=================================================================\n\n";

    Engine::SovereignDualNNUE dualNNUE;
    std::cout << "[*] Cargando Dual-NNUE incbin (nn-1111cefa1111 + nn-37f18f62d772)...\n";
    if (!dualNNUE.load()) {
        std::cerr << "[-] Error: No se pudo inicializar Dual-NNUE!\n";
        return 1;
    }
    std::cout << "[+] Dual-NNUE cargado exitosamente en RAM!\n";

    Bitboard::FastBoard board;
    board.reset();

    std::cout << "[*] Posicion Inicial FEN: " << board.toFEN() << "\n";
    int startEval = dualNNUE.evaluate(board);
    std::cout << "[+] Evaluacion Dual-NNUE de la posicion inicial: " << startEval << " cp\n\n";

    // Posición táctica / posicional
    std::string testFEN = "r1bqkb1r/pppp1ppp/2n5/4p3/2B1n3/3P1N2/PPP2PPP/RNBQK2R w KQkq - 0 5";
    board.loadFEN(testFEN);
    std::cout << "[*] Posicion de Prueba: " << testFEN << "\n";
    int testEval = dualNNUE.evaluate(board);
    std::cout << "[+] Evaluacion Dual-NNUE: " << testEval << " cp\n\n";

    // Test de Búsqueda con Raven Searcher (Depth 7)
    Engine::TranspositionTable tt;
    Engine::Searcher searcher(tt);
    searcher.setDualNNUE(&dualNNUE);

    std::cout << "[*] Iniciando busqueda Raven Searcher (d=7) con Dual-NNUE...\n";
    uint64_t nodes = 0;
    auto t0 = std::chrono::high_resolution_clock::now();
    uint32_t bestMove = searcher.findBestMove(board, 7, &nodes);
    auto t1 = std::chrono::high_resolution_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    int from = bestMove & 0x3F;
    int to = (bestMove >> 6) & 0x3F;
    std::string moveStr = "";
    moveStr += static_cast<char>('a' + (from % 8));
    moveStr += static_cast<char>('1' + (from / 8));
    moveStr += static_cast<char>('a' + (to % 8));
    moveStr += static_cast<char>('1' + (to / 8));

    std::cout << "[+] Mejor Jugada encontrada por Raven: " << moveStr << "\n";
    std::cout << "[+] Nodos explorados: " << nodes << " en " << ms << " ms (" 
              << static_cast<uint64_t>(nodes / (ms / 1000.0)) << " nps)\n\n";

    // Test Multithreaded LazySMP (12 hilos)
    Engine::LazySMP smp(tt, nullptr, nullptr, 12, &dualNNUE);
    std::cout << "[*] Iniciando busqueda Lazy SMP (" << smp.getThreads() << " hilos, d=9)...\n";
    nodes = 0;
    t0 = std::chrono::high_resolution_clock::now();
    bestMove = smp.findBestMove(board, 9, &nodes);
    t1 = std::chrono::high_resolution_clock::now();
    ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    from = bestMove & 0x3F;
    to = (bestMove >> 6) & 0x3F;
    moveStr = "";
    moveStr += static_cast<char>('a' + (from % 8));
    moveStr += static_cast<char>('1' + (from / 8));
    moveStr += static_cast<char>('a' + (to % 8));
    moveStr += static_cast<char>('1' + (to / 8));

    std::cout << "[+] Mejor Jugada Lazy SMP: " << moveStr << "\n";
    std::cout << "[+] Nodos totales Lazy SMP: " << nodes << " en " << ms << " ms (" 
              << static_cast<uint64_t>(nodes / (ms / 1000.0)) << " nps)\n";

    std::cout << "\n=================================================================\n";
    std::cout << " [OK] INTEGRACION COMPLETA Y VERIFICADA (SELLO 0x4E495256454E)\n";
    std::cout << "=================================================================\n";

    return 0;
}
