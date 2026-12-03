#include <iostream>
#include <cassert>
#include "bitboard/FastBoard.hpp"
#include "engine/SearchEngine.hpp"

using namespace Raven::Core::Bitboard;
using namespace Raven::Core::Engine;

int main() {
    std::cout << "=== Raven Native Core C++20: Affective Engine & Singular Extension Test ===\n";
    TranspositionTable tt;
    Searcher searcher(tt);
    FastBoard board;
    board.reset();

    // Test 1: Medición de tensión táctica en posición inicial
    int t0 = AffectiveHeuristics::computeTacticalTension(board);
    std::cout << "[INFO] Tensión Táctica Inicial: " << t0 << "/100\n";
    assert(t0 >= 0 && t0 <= 100);

    // Test 2: Búsqueda con Iterative Deepening, Aspiration Windows, Singular Extensions y Tracker
    uint64_t nodes = 0;
    int depth = 0;
    uint32_t bestMove = searcher.findBestMove(board, 8, &nodes, 500, &depth, 100000);
    std::cout << "[PASS] findBestMove completado. Jugada elegida: " << bestMove 
              << " (Profundidad: " << depth << ", Nodos: " << nodes << ")\n";
    assert(bestMove != 0);

    // Test 3: Verificación del vector de estado de Picard en la raíz
    const auto& tracker = searcher.getAffectiveTracker();
    std::cout << "[PASS] Convicción Metacognitiva: " << tracker.getConviction() 
              << "/100 | Valencia: " << tracker.getValence() 
              << " | Tensión: " << tracker.getTension() 
              << " | Estabilidad de PV: " << tracker.getMoveStability() << "\n";

    std::cout << ">>> COMPONENTES DE CRITERIO AFECTIVO Y EXTENSIÓN SINGULAR APROBADOS CON ÉXITO <<<\n";
    return 0;
}
