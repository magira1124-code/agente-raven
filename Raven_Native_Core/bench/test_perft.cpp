#include <iostream>
#include <vector>
#include <chrono>
#include "bitboard/FastBoard.hpp"

using namespace Raven::Core::Bitboard;

uint64_t perft(FastBoard& board, int depth) {
    if (depth == 0) return 1ULL;
    std::vector<uint32_t> moves;
    board.generateLegalMoves(moves);
    if (depth == 1) return moves.size();

    uint64_t nodes = 0;
    for (uint32_t m : moves) {
        FastBoard copy = board;
        if (copy.makeMove(m)) {
            nodes += perft(copy, depth - 1);
        }
    }
    return nodes;
}

int main() {
    std::cout << "=== Raven Native Core C++20: Perft Benchmark ===\n";
    FastBoard b;
    b.reset();

    for (int d = 1; d <= 4; ++d) {
        auto t0 = std::chrono::high_resolution_clock::now();
        uint64_t nodes = perft(b, d);
        auto t1 = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        double nps = (nodes / (ms / 1000.0));
        std::cout << "Depth " << d << ": " << nodes << " nodos (" << ms << " ms, " << static_cast<uint64_t>(nps) << " NPS)\n";
    }
    return 0;
}
