#include <iostream>
#include <iomanip>
#include <chrono>
#include "bitboard/FastBoard.hpp"
#include "engine/SovereignNNUE.hpp"
#include "engine/SearchEngine.hpp"

using namespace Raven::Core::Bitboard;
using namespace Raven::Core::Engine;

int main() {
    std::cout << "=== BENCHMARK DE RENDIMIENTO LAZY SMP C++20 EN SILICIO PUERO ===\n";
    SovereignNNUE nnue;
    bool loaded = nnue.load();
    std::cout << "[+] NNUE cargado: " << (loaded ? "SI" : "NO") << "\n";

    FastBoard board; // Startpos

    for (int threads : { 1, 2, 4, 6, 12 }) {
        TranspositionTable tt;
        LazySMP smp(tt, loaded ? &nnue : nullptr, nullptr, threads);

        uint64_t nodes = 0;
        int depthReached = 0;
        int timeMs = 400; // 400 ms de búsqueda fija

        auto t0 = std::chrono::high_resolution_clock::now();
        uint32_t move = smp.findBestMove(board, 20, &nodes, timeMs, &depthReached, 0);
        auto t1 = std::chrono::high_resolution_clock::now();

        double elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        double mnps = (nodes / (elapsedMs * 1000.0));

        std::cout << "Hilos: " << std::setw(2) << threads 
                  << " | Profundidad: d=" << std::setw(2) << depthReached
                  << " | Nodos: " << std::setw(8) << nodes
                  << " en " << std::fixed << std::setprecision(1) << elapsedMs << " ms"
                  << " | Throughput: " << std::fixed << std::setprecision(2) << mnps << " MNPS"
                  << " | Jugada: " << (move & 0x3F) << "->" << ((move >> 6) & 0x3F) << "\n";
    }

    std::cout << ">>> BENCHMARK LAZY SMP COMPLETADO CON ÉXITO <<<\n";
    return 0;
}