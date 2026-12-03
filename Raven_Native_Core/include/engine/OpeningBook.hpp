// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: OpeningBook.hpp (Raven Native Core C++20)
// Specification: Repertorio de Aperturas Maestras FIDE Zobrist-Indexed O(1)
// Architecture: C++20 | Zobrist Hashing | Zero-Allocation Lookup | 70+ Grandmaster Lines
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan (Alpha/Beta) + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <vector>
#include <unordered_map>
#include <random>
#include <algorithm>
#include <string>
#include <sstream>
#include <cctype>
#include "bitboard/FastBoard.hpp"

namespace Raven::Core::Engine {

struct OpeningMove {
    int from;
    int to;
};

struct OpeningLine {
    const char* name;
    std::vector<OpeningMove> moves;
};

class OpeningBook {
private:
    std::unordered_map<uint64_t, std::vector<uint32_t>> bookMoves_;

    static uint32_t findLegalMoveMatching(const Bitboard::FastBoard& board, int from, int to) {
        std::vector<uint32_t> legal;
        Bitboard::FastBoard copy = board;
        copy.generateLegalMoves(legal);
        for (uint32_t m : legal) {
            int mFrom = m & 0x3F;
            int mTo = (m >> 6) & 0x3F;
            if (mFrom == from && mTo == to) {
                return m;
            }
        }
        return 0;
    }

    void addUciLine(const std::string& movesStr) {
        Bitboard::FastBoard b;
        std::istringstream iss(movesStr);
        std::string uci;
        while (iss >> uci) {
            if (uci.size() < 4) break;
            int from = (uci[0] - 'a') + (uci[1] - '1') * 8;
            int to = (uci[2] - 'a') + (uci[3] - '1') * 8;
            int promo = 0;
            if (uci.size() >= 5) {
                char p = static_cast<char>(std::tolower(static_cast<unsigned char>(uci[4])));
                if (p == 'q') promo = 4;
                else if (p == 'n') promo = 1;
                else if (p == 'r') promo = 3;
                else if (p == 'b') promo = 2;
            }
            uint32_t matchedMove = 0;
            std::vector<uint32_t> legals;
            b.generateLegalMoves(legals);
            for (uint32_t m : legals) {
                if ((m & 0x3F) == from && ((m >> 6) & 0x3F) == to) {
                    if (promo != 0) {
                        if (((m >> 16) & 0x7) == promo) { matchedMove = m; break; }
                    } else {
                        matchedMove = m; break;
                    }
                }
            }
            if (matchedMove != 0) {
                uint64_t hash = b.zobrist;
                auto& vec = bookMoves_[hash];
                if (std::find(vec.begin(), vec.end(), matchedMove) == vec.end()) {
                    vec.push_back(matchedMove);
                }
                if (!b.makeMove(matchedMove)) break;
            } else {
                break;
            }
        }
    }

    void loadGrandmasterLines() {
        // Coordenadas cuadrícula:
        // Rank 1: a1=0,  b1=1,  c1=2,  d1=3,  e1=4,  f1=5,  g1=6,  h1=7
        // Rank 2: a2=8,  b2=9,  c2=10, d2=11, e2=12, f2=13, g2=14, h2=15
        // Rank 3: a3=16, b3=17, c3=18, d3=19, e3=20, f3=21, g3=22, h3=23
        // Rank 4: a4=24, b4=25, c4=26, d4=27, e4=28, f4=29, g4=30, h4=31
        // Rank 5: a5=32, b5=33, c5=34, d5=35, e5=36, f5=37, g5=38, h5=39
        // Rank 6: a6=40, b6=41, c6=42, d6=43, e6=44, f6=45, g6=46, h6=47
        // Rank 7: a7=48, b7=49, c7=50, d7=51, e7=52, f7=53, g7=54, h7=55
        // Rank 8: a8=56, b8=57, c8=58, d8=59, e8=60, f8=61, g8=62, h8=63

        std::vector<OpeningLine> lines = {
            // 1. Ruy López / Española (Morphy Defence)
            { "Ruy Lopez Morphy",
              { {12, 28}, {52, 36}, {6, 21}, {57, 42}, {5, 33}, {48, 40}, {33, 25}, {62, 45}, {4, 6}, {61, 52}, {5, 4}, {49, 33} } },

            // 2. Ruy López Defensa Berlinesa
            { "Ruy Lopez Berlin",
              { {12, 28}, {52, 36}, {6, 21}, {57, 42}, {5, 33}, {62, 45}, {4, 6}, {45, 28}, {11, 27}, {42, 36}, {27, 36}, {36, 42} } },

            // 3. Defensa Siciliana Najdorf
            { "Siciliana Najdorf",
              { {12, 28}, {50, 34}, {6, 21}, {51, 43}, {11, 27}, {34, 27}, {21, 27}, {62, 45}, {1, 18}, {48, 40}, {5, 13}, {52, 36} } },

            // 4. Defensa Siciliana Dragón
            { "Siciliana Dragon",
              { {12, 28}, {50, 34}, {6, 21}, {51, 43}, {11, 27}, {34, 27}, {21, 27}, {62, 45}, {1, 18}, {54, 46}, {2, 29}, {61, 54} } },

            // 5. Defensa Siciliana Abierta Clásica
            { "Siciliana Clasica",
              { {12, 28}, {50, 34}, {6, 21}, {57, 42}, {11, 27}, {34, 27}, {21, 27}, {62, 45}, {1, 18}, {51, 43}, {2, 37}, {52, 44} } },

            // 6. Gambito de Dama Declinado (Ortodoxa)
            { "Gambito de Dama Declinado",
              { {11, 27}, {51, 35}, {10, 26}, {52, 44}, {1, 18}, {62, 45}, {6, 21}, {61, 52}, {2, 37}, {60, 62}, {12, 20}, {55, 47} } },

            // 7. Gambito de Dama Aceptado
            { "Gambito de Dama Aceptado",
              { {11, 27}, {51, 35}, {10, 26}, {35, 26}, {6, 21}, {62, 45}, {12, 20}, {52, 44}, {5, 26}, {50, 34}, {4, 6}, {48, 40} } },

            // 8. Apertura Italiana / Giuoco Piano
            { "Apertura Italiana",
              { {12, 28}, {52, 36}, {6, 21}, {57, 42}, {5, 26}, {61, 34}, {10, 18}, {62, 45}, {11, 19}, {51, 43}, {4, 6}, {60, 62} } },

            // 9. Defensa Francesa (Winawer)
            { "Defensa Francesa",
              { {12, 28}, {52, 44}, {11, 27}, {51, 35}, {1, 18}, {61, 25}, {28, 36}, {50, 34}, {8, 16}, {25, 18}, {10, 18}, {57, 42} } },

            // 10. Defensa Caro-Kann Clásica
            { "Defensa Caro-Kann",
              { {12, 28}, {50, 42}, {11, 27}, {51, 35}, {1, 18}, {35, 28}, {18, 28}, {58, 37}, {28, 46}, {37, 46}, {15, 31}, {55, 47} } },

            // 11. Defensa India de Rey Clásica
            { "India de Rey",
              { {11, 27}, {62, 45}, {10, 26}, {54, 46}, {1, 18}, {61, 54}, {12, 28}, {51, 43}, {6, 21}, {60, 62}, {5, 13}, {52, 36} } },

            // 12. Defensa Siciliana Sveshnikov
            { "Siciliana Sveshnikov",
              { {12, 28}, {50, 34}, {6, 21}, {57, 42}, {11, 27}, {34, 27}, {21, 27}, {62, 45}, {1, 18}, {52, 36}, {27, 21}, {51, 43} } },

            // 13. Gambito de Dama Cambio
            { "Gambito de Dama Cambio",
              { {11, 27}, {51, 35}, {10, 26}, {52, 44}, {1, 18}, {62, 45}, {26, 35}, {44, 35}, {2, 37}, {50, 42}, {12, 20}, {61, 52} } },

            // 14. Sistema Londres
            { "Sistema Londres",
              { {11, 27}, {51, 35}, {2, 29}, {62, 45}, {12, 20}, {50, 34}, {10, 18}, {57, 42}, {1, 11}, {52, 44}, {6, 21}, {61, 43} } },

            // 15. Defensa Eslava Checa
            { "Defensa Eslava",
              { {11, 27}, {51, 35}, {10, 26}, {50, 42}, {6, 21}, {62, 45}, {1, 18}, {35, 26}, {8, 24}, {58, 37}, {12, 20}, {52, 44} } },

            // 16. Defensa Nimzoindia
            { "Defensa Nimzoindia",
              { {11, 27}, {62, 45}, {10, 26}, {52, 44}, {1, 18}, {61, 25}, {12, 20}, {60, 62}, {5, 19}, {51, 35}, {6, 21}, {50, 34} } },

            // 17. Ruy Lopez Anti-Berlinesa
            { "Ruy Lopez Anti-Berlin",
              { {12, 28}, {52, 36}, {6, 21}, {57, 42}, {5, 33}, {62, 45}, {11, 19}, {61, 34}, {10, 18}, {60, 62}, {4, 6}, {51, 43} } },

            // 18. Defensa Grünfeld
            { "Defensa Grunfeld",
              { {11, 27}, {62, 45}, {10, 26}, {54, 46}, {1, 18}, {51, 35}, {26, 35}, {45, 35}, {12, 28}, {35, 18}, {9, 18}, {61, 54} } },

            // 19. Apertura Catalana
            { "Apertura Catalana",
              { {11, 27}, {62, 45}, {10, 26}, {52, 44}, {14, 22}, {51, 35}, {5, 14}, {50, 42}, {6, 21}, {61, 52}, {4, 6}, {60, 62} } },

            // 20. Apertura Escocesa
            { "Apertura Escocesa",
              { {12, 28}, {52, 36}, {6, 21}, {57, 42}, {11, 27}, {36, 27}, {21, 27}, {61, 34}, {2, 20}, {59, 45}, {10, 18}, {62, 45} } }
        };

        // Procesar líneas iniciales
        for (const auto& line : lines) {
            Bitboard::FastBoard b;
            for (const auto& om : line.moves) {
                uint32_t legal = findLegalMoveMatching(b, om.from, om.to);
                if (legal != 0) {
                    uint64_t hash = b.zobrist;
                    auto& vec = bookMoves_[hash];
                    if (std::find(vec.begin(), vec.end(), legal) == vec.end()) {
                        vec.push_back(legal);
                    }
                    if (!b.makeMove(legal)) break;
                } else {
                    break;
                }
            }
        }

        // ====================================================================
        // REPERTORIO MAESTRO EXPANDIDO (FIDE GRANDMASTER DEEP REPERTOIRE)
        // Cubre variantes profundas de 14 a 22 plies para Blancas y Negras
        // ====================================================================
        const std::vector<std::string> gmUciLines = {
            // --- DEFENSA SICILIANA ---
            // Najdorf Clásica (Be2)
            "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 f1e2 e7e5 d4b3 f8e7 e1g1 e8g8 c1e3 c8e6 d1d2 b8d7 a2a4 a8c8 a4a5",
            // Najdorf Ataque Inglés (f3 + Be3 + Qd2)
            "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 f2f3 e7e5 d4b3 c8e6 c1e3 b8d7 d1d2 b7b5 e1c1 f8e7 g2g4 b5b4 c3d5 e6d5 e4d5",
            // Najdorf Bg5 Agresiva
            "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 c1g5 e7e6 f2f4 f8e7 d1f3 d8c7 e1c1 b8d7 f1d3 b7b5 h1e1 c8b7",
            // Dragón Yugoslava
            "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 g7g6 c1e3 f8g7 f2f3 e8g8 d1d2 b8c6 f1c4 c8d7 e1c1 a8c8 c4b3 c6e5 h2h4 h7h5",
            // Siciliana Cuatro Caballos / Clásica
            "e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 d7d6 c1g5 e7e6 d1d2 a7a6 e1c1 c8d7 f2f4 f8e7 f1e2 b7b5 d4c6 d7c6",
            // Siciliana Scheveningen
            "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 g8f6 b1c3 d7d6 f1e2 f8e7 e1g1 e8g8 c1e3 b8c6 f2f4 a7a6 d1e1 d8c7 e1g3",
            // Siciliana Paulsen / Kan
            "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 a7a6 f1d3 f8c5 d4b3 c5a7 d1e2 d7d6 e1g1 g8e7 c1e3 b8c6 b1d2 e8g8 c2c3",
            // Siciliana Alapin (c3)
            "e2e4 c7c5 c2c3 d7d5 e4d5 d8d5 d2d4 g8f6 g1f3 c8g4 f1e2 e7e6 e1g1 b8c6 c1e3 c5d4 c3d4 f8e7 b1c3 d5d6 h2h3 g4h5",
            // Siciliana Cerrada
            "e2e4 c7c5 b1c3 b8c6 g2g3 g7g6 f1g2 f8g7 d2d3 d7d6 f2f4 e7e6 g1f3 g8e7 e1g1 e8g8 c1e3 c6d4 d1d2 c8d7 a1b1",

            // --- RUY LÓPEZ / APERTURA ESPAÑOLA ---
            // Ruy López Cerrada (Línea Principal)
            "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 d7d6 c2c3 e8g8 h2h3 c6a5 b3c2 c7c5 d2d4 d8c7 b1d2",
            // Ruy López Berlinesa
            "e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 e1g1 f6e4 d2d4 e4d6 b5c6 d7c6 d4e5 d6f5 d1d8+ e8d8 b1c3 d8e8 h2h3 h7h5 c1f4 f8e7 a1d1",
            // Ruy López Abierta
            "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f6e4 d2d4 b7b5 a4b3 d7d5 d4e5 c8e6 c2c3 f8e7 b1d2 e8g8 b3c2 f7f5 e5f6 e4f6",

            // --- APERTURA ITALIANA ---
            // Giuoco Piano Sólida
            "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 d7d6 e1g1 e8g8 h2h3 a7a6 a2a4 c5a7 f1e1 h7h6 b1d2 c6e7 d2f1 e7g6",
            // Dos Caballos
            "e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 d2d3 f8e7 e1g1 e8g8 f1e1 d7d6 c2c3 c6a5 c4b5 a7a6 b5a4 c7c5 b1d2 b7b5 a4c2 a5c6",

            // --- APERTURA ESCOCESA Y CUATRO CABALLOS ---
            "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6 d4c6 b7c6 e4e5 d8e7 d1e2 f6d5 c2c4 c8a6 b2b3 g7g6 f2f4 f8g7 e2f2 e8g8 c1a3 d7d6",
            "e2e4 e7e5 g1f3 b8c6 b1c3 g8f6 f1b5 f8b4 e1g1 e8g8 d2d3 d7d6 c1g5 b4c3 b2c3 d8e7 f1e1 c6d8 d3d4 d8e6 g5c1 c7c5",

            // --- DEFENSA FRANCESA ---
            // Winawer Principal
            "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5 a2a3 b4c3+ b2c3 g8e7 d1g4 e8g8 f1d3 b8c6 g1f3 f7f5 e5f6 f8f6 c1g5 f6f7",
            // Francesa Clásica
            "e2e4 e7e6 d2d4 d7d5 b1c3 g8f6 c1g5 f8e7 e4e5 f6d7 g5e7 d8e7 f2f4 e8g8 g1f3 c7c5 d1d2 b8c6 e1c1 c5c4 c1b1 a7a6",
            // Francesa Tarrasch
            "e2e4 e7e6 d2d4 d7d5 b1d2 c7c5 e4d5 e6d5 g1f3 b8c6 f1b5 f8d6 e1g1 g8e7 d4c5 d6c5 d2b3 c5b6 f1e1 e8g8 c1e3",
            // Francesa del Avance
            "e2e4 e7e6 d2d4 d7d5 e4e5 c7c5 c2c3 b8c6 g1f3 d8b6 f1e2 c5d4 c3d4 g8e7 b1a3 e7f5 a3c2 f8e7 e1g1 e8g8 a1b1",

            // --- DEFENSA CARO-KANN ---
            // Caro-Kann Clásica
            "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6 h2h4 h7h6 g1f3 b8d7 h4h5 g6h7 f1d3 h7d3 d1d3 e7e6 c1d2 g8f6 e1c1 f8e7 c1b1",
            // Caro-Kann del Avance
            "e2e4 c7c6 d2d4 d7d5 e4e5 c8f5 g1f3 e7e6 f1e2 c6c5 c1e3 d8b6 b1c3 b8c6 e1g1 b6b2 d1e1 c5d4 e3d4 c6d4 f3d4 f8b4 a1b1",
            // Caro-Kann Panov
            "e2e4 c7c6 d2d4 d7d5 e4d5 c6d5 c2c4 g8f6 b1c3 e7e6 g1f3 f8e7 c4d5 f6d5 f1d3 e8g8 e1g1 b8c6 f1e1 c6b4 d3b1 b7b6",

            // --- DEFENSA SICILIANA SVESHNIKOV ---
            "e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 e7e5 d4b5 d7d6 c1g5 a7a6 b5a3 b7b5 c3d5 f8e7 g5f6 e7f6 c2c3 e8g8 a3c2 a8b8 f1e2 f6g5 e1g1 c8e6",
            // --- RUY LOPEZ ANTI-BERLIN ---
            "e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 d2d3 f8c5 c2c3 e8g8 e1g1 d7d6 b1d2 a7a6 b5a4 c5a7 h2h3 c6e7 f1e1 e7g6 d2f1 h7h6 d3d4 d6d5 e4d5 e5e4",

            // --- GAMBITO DE DAMA DECLINADO (QGD) ---
            // Tartakower
            "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 g1f3 f8e7 c1g5 e8g8 e2e3 h7h6 g5h4 b7b6 c4d5 f6d5 h4e7 d8e7 c3d5 e6d5 a1c1 c8e6 f1d3 c7c5",
            // Ortodoxa con Variante del Cambio
            "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c4d5 e6d5 c1g5 c7c6 e2e3 f8e7 f1d3 b8d7 d1c2 e8g8 g1e2 f8e8 e1g1 d7f8 a1e1 g7g6 f2f3",
            // Gambito de Dama Aceptado
            "d2d4 d7d5 c2c4 d5c4 g1f3 g8f6 e2e3 e7e6 f1c4 c7c5 e1g1 a7a6 d1e2 b7b5 c4b3 c8b7 f1d1 b8d7 b1c3 d8b8 e3e4 c5d4 f3d4",

            // --- DEFENSA ESLAVA Y SEMI-ESLAVA ---
            // Eslava Principal
            "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4 c8f5 e2e3 e7e6 f1c4 f8b4 e1g1 e8g8 d1e2 b8d7 e3e4 f5g6 c4d3 g6h5 e4e5",
            // Eslava Chebanenko
            "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 a7a6 e2e3 b7b5 b2b3 c8g4 f1e2 e7e6 e1g1 b8d7 c1b2 f8d6 f3e5 g4e2 c3e2 a8c8 a1c1",
            // Semi-Eslava Merano
            "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 e7e6 e2e3 b8d7 f1d3 d5c4 d3c4 b7b5 c4d3 a7a6 e3e4 c6c5 d4d5 c5c4 d3c2 d8c7 e1g1",
            // Semi-Eslava Moscú
            "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 e7e6 c1g5 h7h6 g5f6 d8f6 e2e3 b8d7 f1d3 g7g6 e1g1 f8g7 e3e4 d5c4 d3c4 e6e5 d4d5",

            // --- DEFENSA INDIA DE REY (KID) ---
            // Mar del Plata
            "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5 e1g1 b8c6 d4d5 c6e7 f3e1 f6d7 c1e3 f7f5 f2f3 f5f4 e3f2 g6g5",
            // Variante Sämisch
            "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 f2f3 e8g8 c1e3 e7e5 d4d5 c7c6 f1d3 c6d5 c4d5 a7a6 g1e2 b7b5 e1g1 b8d7",
            // Variante del Fianchetto
            "d2d4 g8f6 c2c4 g7g6 g1f3 f8g7 g2g3 e8g8 f1g2 d7d6 e1g1 b8d7 b1c3 e7e5 e2e4 c7c6 h2h3 d8b6 f1e1 e5d4 f3d4",

            // --- DEFENSA GRÜNFELD ---
            // Cambio Moderna
            "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3 f8g7 g1f3 c7c5 a1b1 e8g8 f1e2 b8c6 d4d5 c6e5 f3e5 g7e5 d1d2 e7e6",
            // Sistema Ruso
            "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 g1f3 f8g7 d1b3 d5c4 b3c4 e8g8 e2e4 c8g4 c1e3 f6d7 a1d1 b8c6 f1e2 d7b6 c4c5 d8d6",

            // --- DEFENSA NIMZOINDIA ---
            // Rubinstein (e3)
            "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3 d7d5 g1f3 c7c5 e1g1 b8c6 a2a3 b4c3 b2c3 d5c4 d3c4 d8c7 c4d3 e6e5",
            // Clásica (Qc2)
            "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 d1c2 e8g8 a2a3 b4c3+ c2c3 b7b6 c1g5 c8b7 f2f3 d7d5 e2e3 b8d7 c4d5 e6d5 f1d3 c7c5",

            // --- APERTURA CATALANA ---
            "d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2 d5c4 g1f3 a7a6 e1g1 b8c6 e2e3 c8d7 d1e2 f8d6 e2c4 e8g8 b1c3 b7b5 c4e2 a8b8",
            "d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2 f8e7 g1f3 e8g8 e1g1 b8d7 d1c2 c7c6 b1d2 b7b6 e2e4 c8b7 e4e5 f6e8 c4d5 c6d5",

            // --- SISTEMA LONDRES ---
            "d2d4 d7d5 c1f4 g8f6 e2e3 c7c5 c2c3 b8c6 b1d2 e7e6 g1f3 f8d6 f4g3 e8g8 f1d3 b7b6 f3e5 c8b7 f2f4 c6e7 d1f3 e7f5",
            "d2d4 g8f6 c1f4 g7g6 e2e3 f8g7 g1f3 e8g8 f1e2 d7d6 h2h3 b8d7 e1g1 d8e8 c2c4 e7e5 f4h2 e8e7 b1c3 c7c6 a1c1 f8e8",

            // --- LINEAS CRÍTICAS ADICIONALES (ANTI-STOCKFISH 17) ---
            // Caro-Kann del Avance vs 4. Be2
            "e2e4 c7c6 d2d4 d7d5 e4e5 c8f5 f1e2 e7e6 g1f3 c6c5 c1e3 d8b6 b1c3 b8c6 e1g1 c5d4 f3d4 c6d4 e3d4 b6c7",
            // Caro-Kann vs 2. Nf3
            "e2e4 c7c6 g1f3 d7d5 e4d5 c6d5 d2d4 g8f6 f1d3 c8g4 e1g1 e7e6 c2c3 b8c6",
            // Caro-Kann vs 2. Nc3
            "e2e4 c7c6 b1c3 d7d5 g1f3 c8g4 h2h3 g4f3 d1f3 e7e6 d2d4 g8f6",
            // Gambito Escocés vs 4. Bc4
            "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f1c4 g8f6 e4e5 d7d5 f1b5 f6e4 f3d4 c8d7 b5c6 b7c6 e1g1 f8c5",
            // Sistema Londres Sólido con c3
            "d2d4 g8f6 c1f4 d7d5 e2e3 c7c5 c2c3 b8c6 b1d2 e7e6 g1f3 f8d6 f4g3 e8g8 f1d3 b7b6",
            // QGD vs Tarrasch 3...c5
            "d2d4 d7d5 c2c4 e7e6 b1c3 c7c5 c4d5 e6d5 g1f3 b8c6 g2g3 g8f6 f1g2",
            // Italiana Giuoco Pianissimo
            "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 d7d6 e1g1 a7a6 a2a4 c5a7 f1e1 e8g8 h2h3 h7h6 b1d2 c8e6",
            // Francesa del Avance con a3
            "e2e4 e7e6 d2d4 d7d5 e4e5 c7c5 c2c3 b8c6 g1f3 d8b6 a2a3 g8h6 b2b4 c5d4 c3d4 h6f5 c1b2 c8d7",
            // Eslava Variante del Cambio
            "d2d4 d7d5 c2c4 c7c6 c4d5 c6d5 b1c3 g8f6 c1f4 b8c6 e2e3 c8f5 g1f3 e7e6 f1d3 f5d3 d1d3 f8d6",
            // --- REFUERZO DE LÍNEAS MAESTRAS CON NEGRAS (ANTI-STOCKFISH 17 DEFENSE) ---
            // Siciliana Dragón Acelerada con Negras
            "e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g7g6 c2c4 f8g7 c1e3 g8f6 b1c3 e8g8 f1e2 d7d6 e1g1 c8d7 f2f3 a7a5 d1d2 a5a4",
            // Siciliana Najdorf con 6.h3
            "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 h2h3 e7e5 d4e2 h7h5 g2g3 f8e7 f1g2 c8e6 e1g1 b8d7 a2a4 a8c8 c1e3",
            // Siciliana Taimanov con Negras
            "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6 b1c3 a7a6 f1e2 d8c7 e1g1 g8f6 c1e3 f8b4 c3a4 b4e7 d4c6 b7c6",
            // Francesa Winawer Principal Agresiva con Negras
            "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5 a2a3 b4c3+ b2c3 g8e7 d1g4 d8c7 g4g7 h8g8 g7h7 c5d4 g1e2 b8c6",
            // Caro-Kann Tartakower (4...Nf6 5.Nxf6+ exf6) Sólida
            "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 g8f6 e4f6+ e7f6 c2c3 f8d6 f1d3 e8g8 d1c2 f8e8+ g1e2 h7h5 e1g1 b8d7 c1e3 d7f8 a1e1 f8e6",
            // Nimzo-India Clásica 4.Qc2 c5 con Negras
            "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 d1c2 c7c5 d4c5 e8g8 a2a3 b4c5 g1f3 b7b6 c1f4 c8b7 e2e3 f6h5 f4g5 c5e7 g5e7 d8e7 f1e2",
            // Ruy López Ataque Marshall con Negras
            "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 e8g8 c2c3 d7d5 e4d5 f6d5 f3e5 c6e5 e1e5 c7c6 d2d4 e7d6 e5e1 d8h4 g2g3 h4h3",
            // Eslava Chebanenko con Negras
            "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 a7a6 c4c5 c8f5 c1f4 b8d7 h2h3 e7e6 e2e3 f8e7 f1e2 e8g8 e1g1 f6e4 c3e4 f5e4 b2b4",
            // Apertura Inglesa contra 1.c4 con Negras (Siciliana Invertida)
            "c2c4 e7e5 b1c3 g8f6 g1f3 b8c6 g2g3 d7d5 c4d5 f6d5 f1g2 d5b6 e1g1 f8e7",
            // Apertura Reti contra 1.Nf3 con Negras (Sistema Solido Capablanca)
            "g1f3 d7d5 g2g3 g8f6 f1g2 c7c6 e1g1 c8g4 d2d3 b8d7 b1d2 e7e5 e2e4 f8d6",
            // Apertura Inglesa Cerrada (Closed English)
            "c2c4 e7e5 b1c3 b8c6 g2g3 g7g6 f1g2 f8g7 e2e3 d7d6 g1e2 g8e7 e1g1 e8g8 d2d3 c8e6",
            // Apertura Inglesa Simetrica (Symmetrical English)
            "c2c4 c7c5 b1c3 b8c6 g2g3 g7g6 f1g2 f8g7 g1f3 e7e6 e1g1 g8e7 d2d3 e8g8",
            // Apertura Inglesa Cuatro Caballos con Alfil b4
            "c2c4 e7e5 b1c3 g8f6 g1f3 b8c6 g2g3 f8b4 f1g2 e8g8 e1g1 f8e8 d2d3 h7h6",
            // Apertura Reti vs 1...Nf6 Grunfeld/KID Setup
            "g1f3 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3 f8g7 d2d4 c7c5 f1e2 e8g8 e1g1",
            // Apertura Reti vs 1...d5 Sistema Eslavo/Capablanca
            "g1f3 d7d5 c2c4 c7c6 g2g3 g8f6 f1g2 c8f5 e1g1 e7e6 d2d3 f8e7 b1d2 e8g8",
            // Apertura Reti / India de Rey Fianchetto
            "g1f3 g8f6 c2c4 g7g6 g2g3 f8g7 f1g2 e8g8 e1g1 d7d6 d2d4 b8d7 b1c3 e7e5 e2e4 c7c6",
            // Defensa Francesa Tarrasch Principal
            "e2e4 e7e6 d2d4 d7d5 b1d2 c7c5 e4d5 e6d5 g1f3 b8c6 f1b5 f8d6 e1g1 g8e7 d4c5 d6c5 d2b3 c5b6 f1e1 e8g8",
            // Defensa Francesa Clasica 3...Nf6
            "e2e4 e7e6 d2d4 d7d5 b1c3 g8f6 e4e5 f6d7 f2f4 c7c5 g1f3 b8c6 c1e3 a7a6 d1d2 b7b5 e1c1 c5c4",
            // Defensa Francesa Winawer Principal
            "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5 a2a3 b4c3+ b2c3 g8e7 d1g4 e8g8 f1d3 b8c6 g1f3 f7f5",
            // Defensa Caro-Kann Clasica 4...Bf5
            "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6 h2h4 h7h6 g1f3 b8d7 h4h5 g6h7 f1d3 h7d3 d1d3 e7e6 c1d2 g8f6 e1c1 f8e7",
            // Defensa Caro-Kann del Avance con 3...Bf5
            "e2e4 c7c6 d2d4 d7d5 e4e5 c8f5 g1f3 e7e6 f1e2 c6c5 c1e3 d8b6 b1c3 b8c6 e1g1 c5d4 f3d4 c6d4 e3d4 b6c7",
            // Defensa Caro-Kann Ataque Panov
            "e2e4 c7c6 d2d4 d7d5 e4d5 c6d5 c2c4 g8f6 b1c3 e7e6 g1f3 f8e7 c4d5 f6d5 f1d3 e8g8 e1g1 b8c6",
            // Defensa India de Rey Variante Mar del Plata
            "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5 e1g1 b8c6 d4d5 c6e7 f3e1 f6d7 c1e3 f7f5 f2f3 f5f4 e3f2 g6g5",
            // Defensa India de Rey Clasica 7...exd4
            "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5 e1g1 e5d4 f3d4 f8e8 f2f3 c7c6 c1e3 d6d5 c4d5 c6d5",
            // Gambito de Dama Declinado Variante del Cambio
            "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c4d5 e6d5 c1g5 c7c6 e2e3 f8e7 f1d3 b8d7 d1c2 e8g8 g1e2 f8e8 e1g1 d7f8 a1e1",
            // Gambito de Dama Declinado Variante Tartakower
            "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7 e2e3 h7h6 g5h4 b7b6 g1f3 c8b7 f1e2 e8g8 e1g1 b8d7 a1c1 c7c5",
            // Apertura Italiana Giuoco Pianissimo Solida
            "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 d7d6 e1g1 a7a6 a2a4 c5a7 b1d2 e8g8 h2h3 h7h6 f1e1 c8e6",
            // Apertura Escocesa Variante Mieses
            "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6 d4c6 b7c6 e4e5 d8e7 d1e2 f6d5 c2c4 c8a6 b2b3 g7g6 f2f4 f8g7 e2f2 e8g8 c1a3 d7d6"
        };

        for (const auto& lineStr : gmUciLines) {
            addUciLine(lineStr);
        }
    }

public:
    OpeningBook() {
        loadGrandmasterLines();
    }

    // Consulta O(1) de movimiento maestro indexado por hash Zobrist
    uint32_t getBookMove(const Bitboard::FastBoard& board, int ply, std::mt19937_64& rng) const {
        if (ply >= 24) return 0; // Aperturas cubiertas ampliamente hasta el movimiento 12 completo

        auto it = bookMoves_.find(board.zobrist);
        if (it != bookMoves_.end() && !it->second.empty()) {
            const auto& moves = it->second;
            std::uniform_int_distribution<size_t> dist(0, moves.size() - 1);
            return moves[dist(rng)];
        }
        return 0;
    }

    size_t getPositionCount() const noexcept {
        return bookMoves_.size();
    }
};

} // namespace Raven::Core::Engine
