#include <iostream>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>
#include <string>
#include "bitboard/FastBoard.hpp"
#include "engine/OpeningBook.hpp"

using namespace Raven::Core;

int main() {
    std::cout << "=== EVALUACION DE PLANTILLAS SOBERANAS (RLVR) Y APERTURAS DE NEGRAS ===\n";

    std::ifstream f("./01_Arena_y_Cerebro/raven_sovereign_templates.json");
    if (!f.is_open()) {
        std::cerr << "Error al abrir raven_sovereign_templates.json\n";
        return 1;
    }

    std::unordered_map<uint64_t, std::pair<std::string, int>> templates;
    std::string line;
    size_t total = 0;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        uint64_t hash;
        std::string uci;
        int winCount = 1;
        if (iss >> hash >> uci) {
            iss >> winCount;
            templates[hash] = {uci, winCount};
            total++;
        }
    }
    f.close();
    std::cout << "Total plantillas cargadas: " << total << "\n";

    Engine::OpeningBook book;
    std::cout << "Posiciones en OpeningBook C++: " << book.getPositionCount() << "\n";

    // Probar respuestas comunes para Negras:
    // 1. e4 (e2e4: 12 -> 28)
    // 1. d4 (d2d4: 11 -> 27)
    // 1. c4 (c2c4: 10 -> 26)
    // 1. Nf3 (g1f3: 6 -> 21)

    struct FirstMoveTest {
        const char* name;
        int from;
        int to;
    };

    FirstMoveTest whiteMoves[] = {
        {"1. e4 (e2e4)", 12, 28},
        {"1. d4 (d2d4)", 11, 27},
        {"1. c4 (c2c4)", 10, 26},
        {"1. Nf3 (g1f3)", 6, 21}
    };

    std::mt19937_64 rng(42);

    for (const auto& wm : whiteMoves) {
        Bitboard::FastBoard b;
        uint32_t m = Bitboard::FastBoard::encodeMove(wm.from, wm.to, Bitboard::NO_PIECE);
        b.makeMove(m);

        std::cout << "\n--- Evaluando respuestas tras " << wm.name << " (Hash: " << b.zobrist << ") ---\n";
        
        // 1. En OpeningBook
        uint32_t bookMove = book.getBookMove(b, 1, rng);
        if (bookMove != 0) {
            int from = bookMove & 0x3F;
            int to = (bookMove >> 6) & 0x3F;
            char fCol = 'a' + (from % 8), fRow = '1' + (from / 8);
            char tCol = 'a' + (to % 8), tRow = '1' + (to / 8);
            std::cout << "  [OpeningBook GM] Movimiento sugerido: " << fCol << fRow << tCol << tRow << "\n";
        } else {
            std::cout << "  [OpeningBook GM] No tiene respuesta en libro GM.\n";
        }

        // 2. En raven_sovereign_templates.json
        auto it = templates.find(b.zobrist);
        if (it != templates.end()) {
            std::cout << "  [Templates RLVR] Movimiento encontrado: " << it->second.first 
                      << " (Victorias: " << it->second.second << ")\n";
        } else {
            std::cout << "  [Templates RLVR] No encontrada en plantillas RLVR.\n";
        }
    }

    return 0;
}
