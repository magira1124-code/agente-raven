#include <iostream>
#include <chrono>
#include "engine/SovereignDualNNUE.hpp"
#include "bitboard/FastBoard.hpp"

int main() {
    Raven::Core::Engine::SovereignDualNNUE dualNNUE;
    if (!dualNNUE.load()) {
        std::cerr << "[-] Error cargando dualNNUE\n";
        return 1;
    }
    Raven::Core::Bitboard::FastBoard board;
    board.reset();

    // 10,000 evaluaciones para medir throughput
    auto t0 = std::chrono::high_resolution_clock::now();
    int sum = 0;
    int iters = 10000;
    for (int i = 0; i < iters; ++i) {
        sum += dualNNUE.evaluate(board);
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << "[+] 10,000 evals (con L1 cache): " << ms << " ms (" << (iters / (ms / 1000.0)) << " evals/sec)\n";

    // Medir 1,000 evals FEN sin cache (posiciones cambiantes)
    auto t2 = std::chrono::high_resolution_clock::now();
    int fIters = 1000;
    for (int i = 0; i < fIters; ++i) {
        board.zobrist = i + 1; // Forzar cache miss
        sum += dualNNUE.evaluate(board);
    }
    auto t3 = std::chrono::high_resolution_clock::now();
    double fms = std::chrono::duration<double, std::milli>(t3 - t2).count();
    std::cout << "[+] 1,000 evals FEN sin cache: " << fms << " ms (" << (fIters / (fms / 1000.0)) << " evals/sec, " << (fms * 1000.0 / fIters) << " us/eval)\n";

    return 0;
}
