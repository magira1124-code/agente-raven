// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: FastBoard.hpp (Raven Native Core C++20)
// Specification: Bitboard Chess Board con PeSTO O(1), Zobrist y Generación BMI2
// Architecture: C++20 | 12 Bitboards | Rayos PEXT | Branchless Evaluation
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan (Alpha/Beta) + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <array>
#include <vector>
#include <string>
#include <algorithm>
#include <initializer_list>
#include <sstream>
#include "BitboardBMI2.hpp"

namespace Raven::Core::Bitboard {

enum Piece : uint8_t {
    W_PAWN = 0, W_KNIGHT = 1, W_BISHOP = 2, W_ROOK = 3, W_QUEEN = 4, W_KING = 5,
    B_PAWN = 6, B_KNIGHT = 7, B_BISHOP = 8, B_ROOK = 9, B_QUEEN = 10, B_KING = 11,
    NO_PIECE = 12
};

// PeSTO Midgame Piece-Square Tables
constexpr int PESTO_MG_PAWN[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
     98, 134,  61,  95,  68, 126,  34, -11,
     -6,   7,  26,  31,  65,  56,  25, -20,
    -14,  13,   6,  21,  23,  12,  17, -23,
    -27,  -2,  -5,  12,  17,   6,  10, -25,
    -26,  -4,  -4, -10,   3,   3,  33, -12,
    -35,  -1, -20, -23, -15,  24,  38, -22,
      0,   0,   0,   0,   0,   0,   0,   0
};

constexpr int PESTO_MG_KNIGHT[64] = {
    -167, -89, -34, -49,  61, -97, -15, -107,
     -73, -41,  72,  36,  23,  62,   7,  -17,
     -47,  60,  37,  65,  84, 129,  73,   44,
      -9,  17,  19,  53,  37,  69,  18,   22,
     -13,   4,  16,  13,  28,  19,  21,   -8,
     -23,  -9,  12,  10,  19,  17,  25,  -16,
     -29, -53, -12,  -3,  -1,  18, -14,  -19,
    -105, -21, -58, -33, -17, -28, -19,  -23
};

constexpr int PESTO_MG_BISHOP[64] = {
    -29,   4, -82, -37, -25, -42,   7,  -8,
    -26,  16, -18, -13,  30,  59,  18, -47,
    -16,  37,  43,  40,  35,  50,  37,  -2,
     -4,   5,  19,  50,  37,  37,   7,  -2,
     -6,  13,  13,  26,  34,  12,  10,   4,
      0,  15,  15,  15,  14,  27,  18,  10,
      4,  15,  16,   0,   7,  21,  33,   1,
    -33,  -3, -14, -21, -13, -12, -39, -21
};

constexpr int PESTO_MG_ROOK[64] = {
     32,  42,  32,  51,  63,   9,  31,  43,
     27,  32,  58,  62,  80,  67,  26,  44,
     -5,  19,  26,  36,  17,  45,  61,  16,
    -24, -11,   7,  26,  24,  35,  -8, -20,
    -36, -26, -12,  -1,   9,  -7,   6, -23,
    -45, -25, -16, -17,   3,   0,  -5, -33,
    -44, -16, -20,  -9,  -1,  11,  -6, -71,
    -19, -13,   1,  17,  16,   7, -37, -26
};

constexpr int PESTO_MG_QUEEN[64] = {
    -28,   0,  29,  12,  59,  44,  43,  45,
    -24, -39,  -5,   1, -16,  57,  28,  54,
    -13, -17,   7,   8,  29,  56,  47,  57,
    -27, -27, -16, -16,  -1,  17,  -2,   1,
     -9, -26,  -9, -10,  -2,  -4,   3,  -3,
    -14,   2, -11,  -2,  -5,   2,  14,   5,
    -35,  -8,  11,   2,   8,  15,  -3,   1,
     -1, -18,  -9,  10, -15, -25, -31, -50
};

constexpr int PESTO_MG_KING[64] = {
    -65,  23,  16, -15, -56, -34,   2,  13,
     29,  -1, -20,  -7,  -8,  -4, -38, -29,
     -9,  24,   2, -16, -20,   6,  22, -22,
    -17, -20, -12, -27, -30, -25, -14, -36,
    -49,  -1, -27, -39, -46, -44, -33, -51,
    -14, -14, -22, -46, -44, -30, -15, -27,
      1,   7,  -8, -64, -43, -16,   9,   8,
    -15,  36,  12, -54,   8, -28,  24,  14
};

constexpr int PESTO_EG_PAWN[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
    178, 173, 158, 134, 147, 132, 165, 187,
     94, 100,  85,  67,  56,  53,  82,  84,
     32,  24,  13,   5,  -2,   4,  17,  17,
     13,   9,  -3,  -7,  -7,  -8,   3,  -1,
      4,   7,  -6,   1,   0,  -5,  -1,  -8,
     13,   8,   8,  10,  13,   0,   2,  -7,
      0,   0,   0,   0,   0,   0,   0,   0
};

constexpr int PESTO_EG_KNIGHT[64] = {
    -58, -38, -13, -28, -31, -27, -63, -99,
    -25,  -8, -25,  -2,  -9, -25, -24, -52,
    -24, -20,  10,   9,  -1,  -9, -19, -41,
    -17,   3,  22,  22,  22,  11,   8, -18,
    -18,  -6,  16,  25,  16,  17,   4, -18,
    -23,  -3,  -1,  15,  10,  -3, -20, -22,
    -42, -20, -10,  -5,  -2, -20, -23, -44,
    -29, -51, -23, -15, -22, -18, -50, -64
};

constexpr int PESTO_EG_BISHOP[64] = {
    -14, -21, -11,  -8,  -7,  -9, -17, -24,
     -8,  -4,   7, -12,  -3, -13,  -4, -14,
      2,  -8,   0,  -1,  -2,   6,   0,   4,
     -3,   9,  12,   9,  14,  10,   3,   2,
     -6,   3,  13,  19,   7,  10,  -3,  -9,
    -12,  -3,   8,  10,  13,   3,  -7, -15,
    -14, -18,  -7,  -1,   4,  -9, -15, -27,
    -23,  -9, -23,  -5,  -9, -16,  -5, -17
};

constexpr int PESTO_EG_ROOK[64] = {
     13,  10,  18,  15,  12,  12,   8,   5,
     11,  13,  13,  11,  -3,   3,   8,   3,
      7,   7,   7,   5,   4,  -3,  -5,  -3,
      4,   3,  13,   1,   2,   1,  -1,   2,
      3,   5,   8,   4,  -5,  -6,  -8, -11,
     -4,   0,  -5,  -1,  -7, -12,  -8, -16,
     -6,  -6,   0,   2,  -9,  -9, -11,  -3,
     -9,   2,   3,  -1,  -5, -13,   4, -20
};

constexpr int PESTO_EG_QUEEN[64] = {
     -9,  22,  22,  27,  27,  19,  10,  20,
    -17,  20,  32,  41,  58,  25,  30,   0,
    -20,   6,   9,  49,  47,  35,  19,   9,
      3,  22,  24,  45,  57,  40,  57,  36,
    -18,  28,  19,  47,  31,  34,  39,  23,
    -16, -27,  15,   6,   9,  17,  10,   5,
    -22, -23, -30, -16, -16, -23, -36, -32,
    -33, -28, -22, -43,  -5, -32, -20, -41
};

constexpr int PESTO_EG_KING[64] = {
    -74, -35, -18, -18, -11,  15,   4, -17,
    -12,  17,  14,  17,  17,  38,  23,  11,
     10,  17,  23,  15,  20,  45,  44,  13,
     -8,  22,  24,  27,  26,  33,  26,   3,
    -18,  -4,  21,  24,  27,  23,   9, -11,
    -19,  -3,  11,  21,  23,  16,   7,  -9,
    -27, -11,   4,  13,  14,   4,  -5, -17,
    -53, -34, -21, -11, -28, -14, -24, -43
};

// Tablas precalculadas de zona de seguridad del rey (3x3 circundante + 3 casillas de amortiguamiento frontal)
inline constexpr std::array<Bitboard64, 64> initKingZoneWhite() noexcept {
    std::array<Bitboard64, 64> zones{};
    for (int sq = 0; sq < 64; ++sq) {
        int r = sq / 8;
        int c = sq % 8;
        Bitboard64 b = 0ULL;
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                int nr = r + dr;
                int nc = c + dc;
                if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8) {
                    b |= (1ULL << (nr * 8 + nc));
                }
            }
        }
        int frontRank = r + 2;
        if (frontRank < 8) {
            for (int dc = -1; dc <= 1; ++dc) {
                int nc = c + dc;
                if (nc >= 0 && nc < 8) {
                    b |= (1ULL << (frontRank * 8 + nc));
                }
            }
        }
        zones[sq] = b;
    }
    return zones;
}

inline constexpr std::array<Bitboard64, 64> initKingZoneBlack() noexcept {
    std::array<Bitboard64, 64> zones{};
    for (int sq = 0; sq < 64; ++sq) {
        int r = sq / 8;
        int c = sq % 8;
        Bitboard64 b = 0ULL;
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                int nr = r + dr;
                int nc = c + dc;
                if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8) {
                    b |= (1ULL << (nr * 8 + nc));
                }
            }
        }
        int frontRank = r - 2;
        if (frontRank >= 0) {
            for (int dc = -1; dc <= 1; ++dc) {
                int nc = c + dc;
                if (nc >= 0 && nc < 8) {
                    b |= (1ULL << (frontRank * 8 + nc));
                }
            }
        }
        zones[sq] = b;
    }
    return zones;
}

inline constexpr auto KING_ZONE_WHITE = initKingZoneWhite();
inline constexpr auto KING_ZONE_BLACK = initKingZoneBlack();

class FastBoard {
public:
    std::array<Bitboard64, 12> pieces{};
    Bitboard64 occWhite{0};
    Bitboard64 occBlack{0};
    Bitboard64 occAll{0};

    bool turnWhite{true};
    uint8_t castling{15}; // 1=WK, 2=WQ, 4=BK, 8=BQ
    int8_t epSquare{-1};
    uint8_t halfmove{0};
    uint64_t zobrist{0};
    uint64_t pawnZobrist{0};

    static SovereignPextEngine pextEngine;

    FastBoard() {
        reset();
    }

    void reset() {
        pieces[W_PAWN]   = 0x000000000000FF00ULL;
        pieces[W_KNIGHT] = 0x0000000000000042ULL;
        pieces[W_BISHOP] = 0x0000000000000024ULL;
        pieces[W_ROOK]   = 0x0000000000000081ULL;
        pieces[W_QUEEN]  = 0x0000000000000008ULL;
        pieces[W_KING]   = 0x0000000000000010ULL;

        pieces[B_PAWN]   = 0x00FF000000000000ULL;
        pieces[B_KNIGHT] = 0x4200000000000000ULL;
        pieces[B_BISHOP] = 0x2400000000000000ULL;
        pieces[B_ROOK]   = 0x8100000000000000ULL;
        pieces[B_QUEEN]  = 0x0800000000000000ULL;
        pieces[B_KING]   = 0x1000000000000000ULL;

        turnWhite = true;
        castling = 15;
        epSquare = -1;
        halfmove = 0;
        updateOccupancies();
        computeZobrist();
    }

    bool loadFEN(const std::string& fen) {
        pieces.fill(0ULL);
        occWhite = 0ULL;
        occBlack = 0ULL;
        occAll = 0ULL;
        turnWhite = true;
        castling = 0;
        epSquare = -1;
        halfmove = 0;

        std::istringstream iss(fen);
        std::string boardPart, turnPart, castlingPart, epPart;
        int halfPart = 0, fullPart = 1;

        if (!(iss >> boardPart)) return false;

        int rank = 7;
        int file = 0;
        for (char c : boardPart) {
            if (c == '/') {
                rank--;
                file = 0;
            } else if (c >= '1' && c <= '8') {
                file += (c - '0');
            } else {
                int sq = rank * 8 + file;
                if (sq >= 0 && sq < 64) {
                    switch (c) {
                        case 'P': pieces[W_PAWN]   |= (1ULL << sq); break;
                        case 'N': pieces[W_KNIGHT] |= (1ULL << sq); break;
                        case 'B': pieces[W_BISHOP] |= (1ULL << sq); break;
                        case 'R': pieces[W_ROOK]   |= (1ULL << sq); break;
                        case 'Q': pieces[W_QUEEN]  |= (1ULL << sq); break;
                        case 'K': pieces[W_KING]   |= (1ULL << sq); break;
                        case 'p': pieces[B_PAWN]   |= (1ULL << sq); break;
                        case 'n': pieces[B_KNIGHT] |= (1ULL << sq); break;
                        case 'b': pieces[B_BISHOP] |= (1ULL << sq); break;
                        case 'r': pieces[B_ROOK]   |= (1ULL << sq); break;
                        case 'q': pieces[B_QUEEN]  |= (1ULL << sq); break;
                        case 'k': pieces[B_KING]   |= (1ULL << sq); break;
                        default: break;
                    }
                }
                file++;
            }
        }

        if (iss >> turnPart) {
            turnWhite = (turnPart == "w");
        }
        if (iss >> castlingPart) {
            for (char c : castlingPart) {
                if (c == 'K') castling |= 1;
                else if (c == 'Q') castling |= 2;
                else if (c == 'k') castling |= 4;
                else if (c == 'q') castling |= 8;
            }
        }
        if (iss >> epPart && epPart != "-") {
            if (epPart.length() >= 2) {
                int col = epPart[0] - 'a';
                int r = epPart[1] - '1';
                if (col >= 0 && col < 8 && r >= 0 && r < 8) {
                    epSquare = static_cast<int8_t>(r * 8 + col);
                }
            }
        }
        if (iss >> halfPart) {
            halfmove = static_cast<uint8_t>(halfPart);
        }

        updateOccupancies();
        computeZobrist();
        return true;
    }

    void updateOccupancies() noexcept {
        occWhite = pieces[0] | pieces[1] | pieces[2] | pieces[3] | pieces[4] | pieces[5];
        occBlack = pieces[6] | pieces[7] | pieces[8] | pieces[9] | pieces[10] | pieces[11];
        occAll = occWhite | occBlack;
    }

    void computeZobrist() noexcept {
        // Zobrist determinista simplificado y rápido con hash específico para estructura de peones
        uint64_t z = 0;
        uint64_t pz = 0;
        for (int p = 0; p < 12; ++p) {
            Bitboard64 b = pieces[p];
            while (b) {
                int sq = lsb(b);
                uint64_t pieceZ = (static_cast<uint64_t>(sq * 107 + p * 311) * 0x9E3779B97F4A7C15ULL);
                z ^= pieceZ;
                if (p == W_PAWN || p == B_PAWN) {
                    pz ^= pieceZ;
                }
                b &= (b - 1);
            }
        }
        if (!turnWhite) z ^= 0xBF58476D1CE4E5B9ULL;
        // Hashear derechos de enroque y casilla al paso (FIDE Zobrist)
        z ^= (static_cast<uint64_t>(castling & 0x0F) * 0x3C6EF372FE94F82AULL);
        if (epSquare >= 0 && epSquare < 64) {
            z ^= (static_cast<uint64_t>(epSquare + 1) * 0x7F4A7C159E3779B9ULL);
        }
        zobrist = z;
        pawnZobrist = pz;
    }

    [[nodiscard]] int evaluate() const noexcept {
        int mg = 0;
        int eg = 0;

        // Base material values y tablas PeSTO
        // MG: P=100, N=320, B=330, R=500, Q=900, K=20000
        // EG: P=110, N=280, B=310, R=520, Q=950, K=20000
        // Piezas blancas - Zero-Heap Allocations (Puro Silicio AVX2/BMI2)
        Bitboard64 bWP = pieces[W_PAWN];
        while (bWP) {
            int sq = lsb(bWP);
            mg += 100 + PESTO_MG_PAWN[sq ^ 56];
            eg += 110 + PESTO_EG_PAWN[sq ^ 56];
            bWP &= (bWP - 1);
        }
        Bitboard64 bWN = pieces[W_KNIGHT];
        while (bWN) {
            int sq = lsb(bWN);
            mg += 320 + PESTO_MG_KNIGHT[sq ^ 56];
            eg += 280 + PESTO_EG_KNIGHT[sq ^ 56];
            bWN &= (bWN - 1);
        }
        Bitboard64 bWB = pieces[W_BISHOP];
        while (bWB) {
            int sq = lsb(bWB);
            mg += 330 + PESTO_MG_BISHOP[sq ^ 56];
            eg += 310 + PESTO_EG_BISHOP[sq ^ 56];
            bWB &= (bWB - 1);
        }
        Bitboard64 bWR = pieces[W_ROOK];
        while (bWR) {
            int sq = lsb(bWR);
            mg += 500 + PESTO_MG_ROOK[sq ^ 56];
            eg += 520 + PESTO_EG_ROOK[sq ^ 56];
            bWR &= (bWR - 1);
        }
        Bitboard64 bWQ = pieces[W_QUEEN];
        while (bWQ) {
            int sq = lsb(bWQ);
            mg += 900 + PESTO_MG_QUEEN[sq ^ 56];
            eg += 950 + PESTO_EG_QUEEN[sq ^ 56];
            bWQ &= (bWQ - 1);
        }
        if (pieces[W_KING]) {
            int sq = lsb(pieces[W_KING]);
            mg += 20000 + PESTO_MG_KING[sq ^ 56];
            eg += 20000 + PESTO_EG_KING[sq ^ 56];
        }

        // Piezas negras - Zero-Heap Allocations (Puro Silicio AVX2/BMI2)
        Bitboard64 bBP = pieces[B_PAWN];
        while (bBP) {
            int sq = lsb(bBP);
            mg -= (100 + PESTO_MG_PAWN[sq]);
            eg -= (110 + PESTO_EG_PAWN[sq]);
            bBP &= (bBP - 1);
        }
        Bitboard64 bBN = pieces[B_KNIGHT];
        while (bBN) {
            int sq = lsb(bBN);
            mg -= (320 + PESTO_MG_KNIGHT[sq]);
            eg -= (280 + PESTO_EG_KNIGHT[sq]);
            bBN &= (bBN - 1);
        }
        Bitboard64 bBB = pieces[B_BISHOP];
        while (bBB) {
            int sq = lsb(bBB);
            mg -= (330 + PESTO_MG_BISHOP[sq]);
            eg -= (310 + PESTO_EG_BISHOP[sq]);
            bBB &= (bBB - 1);
        }
        Bitboard64 bBR = pieces[B_ROOK];
        while (bBR) {
            int sq = lsb(bBR);
            mg -= (500 + PESTO_MG_ROOK[sq]);
            eg -= (520 + PESTO_EG_ROOK[sq]);
            bBR &= (bBR - 1);
        }
        Bitboard64 bBQ = pieces[B_QUEEN];
        while (bBQ) {
            int sq = lsb(bBQ);
            mg -= (900 + PESTO_MG_QUEEN[sq]);
            eg -= (950 + PESTO_EG_QUEEN[sq]);
            bBQ &= (bBQ - 1);
        }
        if (pieces[B_KING]) {
            int sq = lsb(pieces[B_KING]);
            mg -= (20000 + PESTO_MG_KING[sq]);
            eg -= (20000 + PESTO_EG_KING[sq]);
        }

        // Términos Posicionales Avanzados de Gran Maestro:
        // 1. Pareja de Alfiles (+45 cp en MG, +65 cp en EG por finales abiertos)
        if (popcount(pieces[W_BISHOP]) >= 2) { mg += 45; eg += 65; }
        if (popcount(pieces[B_BISHOP]) >= 2) { mg -= 45; eg -= 65; }

        // 2. Control Central y Puestos Avanzados de Caballos (Outposts)
        constexpr Bitboard64 CENTER_MASK = (1ULL << 27) | (1ULL << 28) | (1ULL << 35) | (1ULL << 36);
        int wCenterKn = popcount(pieces[W_KNIGHT] & CENTER_MASK);
        int bCenterKn = popcount(pieces[B_KNIGHT] & CENTER_MASK);
        mg += (wCenterKn - bCenterKn) * 25;
        eg += (wCenterKn - bCenterKn) * 15;

        Bitboard64 wKnights = pieces[W_KNIGHT];
        while (wKnights) {
            int sq = lsb(wKnights);
            int r = sq / 8;
            if (r >= 3 && r <= 5) {
                int col = sq % 8;
                bool prot = false;
                if (col > 0 && (pieces[W_PAWN] & (1ULL << (sq - 9)))) prot = true;
                if (col < 7 && (pieces[W_PAWN] & (1ULL << (sq - 7)))) prot = true;
                if (prot) { mg += 25; eg += 20; }
            }
            wKnights &= (wKnights - 1);
        }
        Bitboard64 bKnights = pieces[B_KNIGHT];
        while (bKnights) {
            int sq = lsb(bKnights);
            int r = sq / 8;
            if (r >= 2 && r <= 4) {
                int col = sq % 8;
                bool prot = false;
                if (col > 0 && (pieces[B_PAWN] & (1ULL << (sq + 7)))) prot = true;
                if (col < 7 && (pieces[B_PAWN] & (1ULL << (sq + 9)))) prot = true;
                if (prot) { mg -= 25; eg -= 20; }
            }
            bKnights &= (bKnights - 1);
        }

        // Casillas de Reyes disponibles para evaluación posicional y de finales
        int wKingSq = pieces[W_KING] ? lsb(pieces[W_KING]) : -1;
        int bKingSq = pieces[B_KING] ? lsb(pieces[B_KING]) : -1;

        // 3. Peones Pasados Escalados Cuadráticamente con Soporte de Silicio & Proximidad de Reyes
        constexpr int PASSED_PAWN_MG[8] = { 0, 10, 25, 50, 95, 160, 260, 0 };
        constexpr int PASSED_PAWN_EG[8] = { 0, 20, 45, 85, 155, 275, 460, 0 };
        Bitboard64 wP = pieces[W_PAWN];
        Bitboard64 bP = pieces[B_PAWN];
        while (wP) {
            int sq = lsb(wP);
            int rank = sq / 8;
            int col = sq % 8;
            Bitboard64 fileMask = 0x0101010101010101ULL << col;
            if (col > 0) fileMask |= (0x0101010101010101ULL << (col - 1));
            if (col < 7) fileMask |= (0x0101010101010101ULL << (col + 1));
            Bitboard64 ahead = ~((1ULL << ((rank + 1) * 8)) - 1);
            if (!(bP & fileMask & ahead)) {
                int mgBonus = PASSED_PAWN_MG[rank];
                int egBonus = PASSED_PAWN_EG[rank];
                // Casilla de avance libre y control de bloqueo
                if (!(occAll & (1ULL << (sq + 8)))) {
                    mgBonus += 15;
                    egBonus += 25;
                    if (rank >= 4) egBonus += 35; // Corredor peligroso de avance libre
                } else if (occBlack & (1ULL << (sq + 8))) {
                    // Bloqueo directo por pieza negra: el peon esta neutralizado
                    mgBonus -= 20;
                    egBonus -= 45;
                }
                // Peón pasado defendido por peón amigo (Defended Passed Pawn)
                if ((col > 0 && (pieces[W_PAWN] & (1ULL << (sq - 9)))) ||
                    (col < 7 && (pieces[W_PAWN] & (1ULL << (sq - 7))))) {
                    mgBonus += 30;
                    egBonus += 55;
                }
                // Proximidad de Reyes a la casilla de coronación (King Proximity to Promo)
                if (wKingSq >= 0 && bKingSq >= 0) {
                    int wKDist = std::max(std::abs(wKingSq / 8 - 7), std::abs(wKingSq % 8 - col));
                    int bKDist = std::max(std::abs(bKingSq / 8 - 7), std::abs(bKingSq % 8 - col));
                    int egKingBonus = (bKDist - wKDist) * (rank >= 4 ? 20 : 8);
                    egBonus += std::clamp(egKingBonus, -120, 160);
                }
                mg += mgBonus;
                eg += egBonus;
            }
            wP &= (wP - 1);
        }
        while (bP) {
            int sq = lsb(bP);
            int rank = sq / 8;
            int relRank = 7 - rank;
            int col = sq % 8;
            Bitboard64 fileMask = 0x0101010101010101ULL << col;
            if (col > 0) fileMask |= (0x0101010101010101ULL << (col - 1));
            if (col < 7) fileMask |= (0x0101010101010101ULL << (col + 1));
            Bitboard64 behind = (1ULL << (rank * 8)) - 1;
            if (!(pieces[W_PAWN] & fileMask & behind)) {
                int mgBonus = PASSED_PAWN_MG[relRank];
                int egBonus = PASSED_PAWN_EG[relRank];
                // Casilla de avance libre y control de bloqueo
                if (!(occAll & (1ULL << (sq - 8)))) {
                    mgBonus += 15;
                    egBonus += 25;
                    if (relRank >= 4) egBonus += 35; // Corredor peligroso de avance libre
                } else if (occWhite & (1ULL << (sq - 8))) {
                    // Bloqueo directo por pieza blanca: el peon negro esta neutralizado
                    mgBonus -= 20;
                    egBonus -= 45;
                }
                // Peón pasado defendido por peón amigo (Defended Passed Pawn)
                if ((col > 0 && (pieces[B_PAWN] & (1ULL << (sq + 7)))) ||
                    (col < 7 && (pieces[B_PAWN] & (1ULL << (sq + 9))))) {
                    mgBonus += 30;
                    egBonus += 55;
                }
                // Proximidad de Reyes a la casilla de coronación (King Proximity to Promo)
                if (bKingSq >= 0 && wKingSq >= 0) {
                    int bKDist = std::max(std::abs(bKingSq / 8 - 0), std::abs(bKingSq % 8 - col));
                    int wKDist = std::max(std::abs(wKingSq / 8 - 0), std::abs(wKingSq % 8 - col));
                    int egKingBonus = (wKDist - bKDist) * (relRank >= 4 ? 20 : 8);
                    egBonus += std::clamp(egKingBonus, -120, 160);
                }
                mg -= mgBonus;
                eg -= egBonus;
            }
            bP &= (bP - 1);
        }

        // 4. Seguridad del Rey (Universal King Safety: Escudo 3 Columnas + King Ring Attackers)

        // 4a. Escudo de Peones de 3 Columnas (Universal para cualquier casilla de Rey)
        if (wKingSq >= 0 && wKingSq < 64) {
            int wFile = wKingSq % 8;
            for (int f = std::max(0, wFile - 1); f <= std::min(7, wFile + 1); ++f) {
                Bitboard64 fileM = 0x0101010101010101ULL << f;
                Bitboard64 wPawnsOnFile = pieces[W_PAWN] & fileM;
                if (!wPawnsOnFile) {
                    mg -= 32; // Columna propia abierta en medio juego
                    if (!(pieces[B_PAWN] & fileM)) {
                        Bitboard64 bMajor = (pieces[B_ROOK] | pieces[B_QUEEN]) & fileM;
                        if (bMajor) mg -= 40; // Columna abierta total con piezas pesadas rivales
                    }
                } else {
                    int pawnRank = lsb(wPawnsOnFile) / 8;
                    if (pawnRank == 2) {
                        mg -= 10; // Avanzado 1 casilla (ej. g3/h3)
                    } else if (pawnRank == 3) {
                        mg -= 25; // Avanzado 2 casillas (ej. g4/h4)
                    } else if (pawnRank >= 4) {
                        mg -= 45; // Muy avanzado, escudo roto
                    }
                    if (!(pieces[B_PAWN] & fileM) && ((pieces[B_ROOK] | pieces[B_QUEEN]) & fileM)) {
                        mg -= 25; // Columna semi-abierta enemiga presionando el peón
                    }
                }
            }
        }

        if (bKingSq >= 0 && bKingSq < 64) {
            int bFile = bKingSq % 8;
            for (int f = std::max(0, bFile - 1); f <= std::min(7, bFile + 1); ++f) {
                Bitboard64 fileM = 0x0101010101010101ULL << f;
                Bitboard64 bPawnsOnFile = pieces[B_PAWN] & fileM;
                if (!bPawnsOnFile) {
                    mg += 32; // Columna negra abierta en medio juego (+32 a blancas)
                    if (!(pieces[W_PAWN] & fileM)) {
                        Bitboard64 wMajor = (pieces[W_ROOK] | pieces[W_QUEEN]) & fileM;
                        if (wMajor) mg += 40; // Columna abierta total con piezas pesadas blancas
                    }
                } else {
                    int pawnRank = msb(bPawnsOnFile) / 8;
                    if (pawnRank == 5) {
                        mg += 10; // Avanzado 1 casilla (ej. g6/h6)
                    } else if (pawnRank == 4) {
                        mg += 25; // Avanzado 2 casillas (ej. g5/h5)
                    } else if (pawnRank <= 3) {
                        mg += 45; // Muy avanzado, escudo roto
                    }
                    if (!(pieces[W_PAWN] & fileM) && ((pieces[W_ROOK] | pieces[W_QUEEN]) & fileM)) {
                        mg += 25; // Columna semi-abierta blanca presionando el peón
                    }
                }
            }
        }

        // 4a-2. Bonificación por Enroque Realizado y Penalización por Rey Atrapado en el Centro
        bool wCastled = (wKingSq == 6 || wKingSq == 7 || wKingSq == 2 || wKingSq == 1);
        bool bCastled = (bKingSq == 62 || bKingSq == 63 || bKingSq == 58 || bKingSq == 57);
        if (wCastled) { mg += 45; }
        if (bCastled) { mg -= 45; }

        // Penalización severa si el Rey blanco sigue varado en el centro (e1/d1)
        if (!wCastled && (wKingSq == 4 || wKingSq == 3)) {
            if (!(castling & 3)) {
                mg -= 90; // Perdió derechos de enroque y quedó varado en el centro
            } else {
                mg -= 35; // Sigue en el centro en medio juego
            }
            if (!(pieces[W_PAWN] & 0x1010101010101010ULL)) mg -= 50; // Columna e abierta
            if (!(pieces[W_PAWN] & 0x0808080808080808ULL)) mg -= 40; // Columna d abierta
        }

        // Penalización severa si el Rey negro sigue varado en el centro (e8/d8)
        if (!bCastled && (bKingSq == 60 || bKingSq == 59)) {
            if (!(castling & 12)) {
                mg += 90;
            } else {
                mg += 35;
            }
            if (!(pieces[B_PAWN] & 0x1010101010101010ULL)) mg += 50; // Columna e abierta
            if (!(pieces[B_PAWN] & 0x0808080808080808ULL)) mg += 40; // Columna d abierta
        }

        // Control Central de Peones en Casillas Críticas (d4, e4, d5, e5)
        if (pieces[W_PAWN] & (1ULL << 27)) { mg += 30; } // d4
        if (pieces[W_PAWN] & (1ULL << 28)) { mg += 30; } // e4
        if (pieces[W_PAWN] & (1ULL << 26)) { mg += 18; } // c4
        if (pieces[W_PAWN] & (1ULL << 29)) { mg += 15; } // f4

        if (pieces[B_PAWN] & (1ULL << 35)) { mg -= 30; } // d5
        if (pieces[B_PAWN] & (1ULL << 36)) { mg -= 30; } // e5
        if (pieces[B_PAWN] & (1ULL << 34)) { mg -= 18; } // c5
        if (pieces[B_PAWN] & (1ULL << 37)) { mg -= 15; } // f5

        // 4b. Penalización por Alfil Bloqueando Peón Central en d2/e2 o d7/e7
        if ((pieces[W_BISHOP] & (1ULL << 19)) && (pieces[W_PAWN] & (1ULL << 11))) mg -= 50; // Bd3 bloquea d2
        if ((pieces[W_BISHOP] & (1ULL << 20)) && (pieces[W_PAWN] & (1ULL << 12))) mg -= 50; // Be3 bloquea e2
        if ((pieces[B_BISHOP] & (1ULL << 43)) && (pieces[B_PAWN] & (1ULL << 51))) mg += 50; // Bd6 bloquea d7
        if ((pieces[B_BISHOP] & (1ULL << 44)) && (pieces[B_PAWN] & (1ULL << 52))) mg += 50; // Be6 bloquea e7

        // 4c. King Ring Attackers (Anillo del Rey Universal con Escala Cuadrática en Medio Juego)
        // Blanco: atacado por piezas menores y mayores negras
        if (wKingSq >= 0 && wKingSq < 64) {
            Bitboard64 wRing = KING_ZONE_WHITE[wKingSq];
            int bAttackUnits = 0;
            int bAttackersCount = 0;

            Bitboard64 bKn = pieces[B_KNIGHT];
            while (bKn) {
                int sq = lsb(bKn);
                if (getKnightAttacks(sq) & wRing) { bAttackUnits += 2; bAttackersCount++; }
                bKn &= (bKn - 1);
            }
            Bitboard64 bBi = pieces[B_BISHOP];
            while (bBi) {
                int sq = lsb(bBi);
                if (pextEngine.bishop_attacks(sq, occAll) & wRing) { bAttackUnits += 2; bAttackersCount++; }
                bBi &= (bBi - 1);
            }
            Bitboard64 bRo = pieces[B_ROOK];
            while (bRo) {
                int sq = lsb(bRo);
                if (pextEngine.rook_attacks(sq, occAll) & wRing) { bAttackUnits += 3; bAttackersCount++; }
                bRo &= (bRo - 1);
            }
            Bitboard64 bQu = pieces[B_QUEEN];
            while (bQu) {
                int sq = lsb(bQu);
                if (pextEngine.queen_attacks(sq, occAll) & wRing) { bAttackUnits += 5; bAttackersCount++; }
                bQu &= (bQu - 1);
            }

            if (bAttackersCount >= 2) {
                int danger = std::min(bAttackUnits * bAttackUnits * 3, 280);
                mg -= danger;
            }
        }

        // Negro: atacado por piezas menores y mayores blancas
        if (bKingSq >= 0 && bKingSq < 64) {
            Bitboard64 bRing = KING_ZONE_BLACK[bKingSq];
            int wAttackUnits = 0;
            int wAttackersCount = 0;

            Bitboard64 wKn = pieces[W_KNIGHT];
            while (wKn) {
                int sq = lsb(wKn);
                if (getKnightAttacks(sq) & bRing) { wAttackUnits += 2; wAttackersCount++; }
                wKn &= (wKn - 1);
            }
            Bitboard64 wBi = pieces[W_BISHOP];
            while (wBi) {
                int sq = lsb(wBi);
                if (pextEngine.bishop_attacks(sq, occAll) & bRing) { wAttackUnits += 2; wAttackersCount++; }
                wBi &= (wBi - 1);
            }
            Bitboard64 wRo = pieces[W_ROOK];
            while (wRo) {
                int sq = lsb(wRo);
                if (pextEngine.rook_attacks(sq, occAll) & bRing) { wAttackUnits += 3; wAttackersCount++; }
                wRo &= (wRo - 1);
            }
            Bitboard64 wQu = pieces[W_QUEEN];
            while (wQu) {
                int sq = lsb(wQu);
                if (pextEngine.queen_attacks(sq, occAll) & bRing) { wAttackUnits += 5; wAttackersCount++; }
                wQu &= (wQu - 1);
            }

            if (wAttackersCount >= 2) {
                int danger = std::min(wAttackUnits * wAttackUnits * 3, 280);
                mg += danger;
            }
        }

        // 5. Estructura de Peones: Penalización por Peones Doblados y Aislados
        for (int col = 0; col < 8; ++col) {
            Bitboard64 fileM = 0x0101010101010101ULL << col;
            int wCount = popcount(pieces[W_PAWN] & fileM);
            if (wCount > 1) {
                int pen = (wCount - 1);
                mg -= pen * 22;
                eg -= pen * 30;
            }

            int bCount = popcount(pieces[B_PAWN] & fileM);
            if (bCount > 1) {
                int pen = (bCount - 1);
                mg += pen * 22;
                eg += pen * 30;
            }

            Bitboard64 adjM = 0ULL;
            if (col > 0) adjM |= (0x0101010101010101ULL << (col - 1));
            if (col < 7) adjM |= (0x0101010101010101ULL << (col + 1));
            if (wCount > 0 && !(pieces[W_PAWN] & adjM)) { mg -= 18; eg -= 25; }
            if (bCount > 0 && !(pieces[B_PAWN] & adjM)) { mg += 18; eg += 25; }
        }

        // 6. Movilidad Segura Tapered de Piezas (Safe Mobility: ~occOwn & ~oppPawnAttacks)
        Bitboard64 bPawnAttacks = ((pieces[B_PAWN] >> 7) & 0x7F7F7F7F7F7F7F7FULL) | ((pieces[B_PAWN] >> 9) & 0xFEFEFEFEFEFEFEFEULL);
        Bitboard64 wPawnAttacks = ((pieces[W_PAWN] << 7) & 0xFEFEFEFEFEFEFEFEULL) | ((pieces[W_PAWN] << 9) & 0x7F7F7F7F7F7F7F7FULL);

        // Caballos: 4 cp en MG, 2 cp en EG por casilla segura sobre 4
        constexpr Bitboard64 RIM_FILES = 0x8181818181818181ULL;
        Bitboard64 wKn = pieces[W_KNIGHT];
        while (wKn) {
            int sq = lsb(wKn);
            int mob = popcount(getKnightAttacks(sq) & ~occWhite & ~bPawnAttacks);
            mg += (mob - 4) * 4;
            eg += (mob - 4) * 2;
            if ((1ULL << sq) & RIM_FILES) {
                mg -= 25; // Caballo blanco en la banda
                if ((1ULL << sq) & bPawnAttacks) mg -= 75;
            }
            wKn &= (wKn - 1);
        }
        Bitboard64 bKn = pieces[B_KNIGHT];
        while (bKn) {
            int sq = lsb(bKn);
            int mob = popcount(getKnightAttacks(sq) & ~occBlack & ~wPawnAttacks);
            mg -= (mob - 4) * 4;
            eg -= (mob - 4) * 2;
            if ((1ULL << sq) & RIM_FILES) {
                mg += 25;
                if ((1ULL << sq) & wPawnAttacks) mg += 75;
            }
            bKn &= (bKn - 1);
        }

        // Alfiles: 4 cp en MG, 3 cp en EG por casilla segura sobre 5
        Bitboard64 wBi = pieces[W_BISHOP];
        while (wBi) {
            int sq = lsb(wBi);
            int mob = popcount(pextEngine.bishop_attacks(sq, occAll) & ~occWhite & ~bPawnAttacks);
            mg += (mob - 5) * 4;
            eg += (mob - 5) * 3;
            wBi &= (wBi - 1);
        }
        Bitboard64 bBi = pieces[B_BISHOP];
        while (bBi) {
            int sq = lsb(bBi);
            int mob = popcount(pextEngine.bishop_attacks(sq, occAll) & ~occBlack & ~wPawnAttacks);
            mg -= (mob - 5) * 4;
            eg -= (mob - 5) * 3;
            bBi &= (bBi - 1);
        }

        // Torres: 2 cp en MG, 4 cp en EG por casilla segura sobre 5 + Columna Abierta / Semiabierta / 7ª Fila unificadas
        Bitboard64 wRoMob = pieces[W_ROOK];
        while (wRoMob) {
            int sq = lsb(wRoMob);
            int r = sq / 8;
            int col = sq % 8;
            int mob = popcount(pextEngine.rook_attacks(sq, occAll) & ~occWhite & ~bPawnAttacks);
            mg += (mob - 5) * 2;
            eg += (mob - 5) * 4;

            Bitboard64 fileM = 0x0101010101010101ULL << col;
            if (!(pieces[W_PAWN] & fileM)) {
                if (!(pieces[B_PAWN] & fileM)) { mg += 25; eg += 25; } // Columna abierta
                else { mg += 15; eg += 15; }                           // Columna semi-abierta
            }
            if (r == 6) { mg += 30; eg += 40; }                        // Torre blanca en 7ª fila
            wRoMob &= (wRoMob - 1);
        }
        Bitboard64 bRoMob = pieces[B_ROOK];
        while (bRoMob) {
            int sq = lsb(bRoMob);
            int r = sq / 8;
            int col = sq % 8;
            int mob = popcount(pextEngine.rook_attacks(sq, occAll) & ~occBlack & ~wPawnAttacks);
            mg -= (mob - 5) * 2;
            eg -= (mob - 5) * 4;

            Bitboard64 fileM = 0x0101010101010101ULL << col;
            if (!(pieces[B_PAWN] & fileM)) {
                if (!(pieces[W_PAWN] & fileM)) { mg -= 25; eg -= 25; } // Columna abierta
                else { mg -= 15; eg -= 15; }                           // Columna semi-abierta
            }
            if (r == 1) { mg -= 30; eg -= 40; }                        // Torre negra en 2ª fila (7ª de negras)
            bRoMob &= (bRoMob - 1);
        }

        // 7b. Pareja de Alfiles (Bishop Pair Bonus)
        if (popcount(pieces[W_BISHOP]) >= 2) { mg += 45; eg += 60; }
        if (popcount(pieces[B_BISHOP]) >= 2) { mg -= 45; eg -= 60; }

        // 7c. Alfil Malo (Bad Bishop Penalty: Peones propios bloqueando casillas del mismo color)
        constexpr uint64_t LIGHT_SQUARES = 0x55AA55AA55AA55AAULL;
        constexpr uint64_t DARK_SQUARES  = 0xAA55AA55AA55AA55ULL;

        Bitboard64 wBish = pieces[W_BISHOP];
        while (wBish) {
            int sq = lsb(wBish);
            uint64_t colorMask = (1ULL << sq) & LIGHT_SQUARES ? LIGHT_SQUARES : DARK_SQUARES;
            int sameColorPawns = popcount(pieces[W_PAWN] & colorMask);
            mg -= sameColorPawns * 3;
            eg -= sameColorPawns * 4;
            wBish &= (wBish - 1);
        }
        Bitboard64 bBish = pieces[B_BISHOP];
        while (bBish) {
            int sq = lsb(bBish);
            uint64_t colorMask = (1ULL << sq) & LIGHT_SQUARES ? LIGHT_SQUARES : DARK_SQUARES;
            int sameColorPawns = popcount(pieces[B_PAWN] & colorMask);
            mg += sameColorPawns * 3;
            eg += sameColorPawns * 4;
            bBish &= (bBish - 1);
        }

        // 7g. Tropismo de Ataque al Rey Enemigo (King Tropism)
        if (bKingSq >= 0 && pieces[W_QUEEN]) {
            int bKR = bKingSq / 8, bKC = bKingSq % 8;
            Bitboard64 wQ = pieces[W_QUEEN];
            while (wQ) {
                int sq = lsb(wQ);
                int dist = std::abs(sq / 8 - bKR) + std::abs(sq % 8 - bKC);
                mg += (14 - dist) * 2;
                wQ &= (wQ - 1);
            }
        }
        if (wKingSq >= 0 && pieces[B_QUEEN]) {
            int wKR = wKingSq / 8, wKC = wKingSq % 8;
            Bitboard64 bQ = pieces[B_QUEEN];
            while (bQ) {
                int sq = lsb(bQ);
                int dist = std::abs(sq / 8 - wKR) + std::abs(sq % 8 - wKC);
                mg -= (14 - dist) * 2;
                bQ &= (bQ - 1);
            }
        }

        // 7d. Puestos de Avanzada de Caballo (Knight Outposts)
        Bitboard64 wKnOut = pieces[W_KNIGHT];
        while (wKnOut) {
            int sq = lsb(wKnOut);
            int rank = sq / 8;
            if (rank >= 3 && rank <= 5) {
                Bitboard64 wDef = ((pieces[W_PAWN] << 7) & 0xFEFEFEFEFEFEFEFEULL) | ((pieces[W_PAWN] << 9) & 0x7F7F7F7F7F7F7F7FULL);
                if (wDef & (1ULL << sq)) { mg += 22; eg += 15; }
            }
            wKnOut &= (wKnOut - 1);
        }
        Bitboard64 bKnOut = pieces[B_KNIGHT];
        while (bKnOut) {
            int sq = lsb(bKnOut);
            int rank = sq / 8;
            if (rank >= 2 && rank <= 4) {
                Bitboard64 bDef = ((pieces[B_PAWN] >> 7) & 0x7F7F7F7F7F7F7F7FULL) | ((pieces[B_PAWN] >> 9) & 0xFEFEFEFEFEFEFEFEULL);
                if (bDef & (1ULL << sq)) { mg -= 22; eg -= 15; }
            }
            bKnOut &= (bKnOut - 1);
        }

        // 7e. Peones Pasados Conectados (Connected Passed Pawns)
        Bitboard64 wPassMask = 0ULL;
        {
            Bitboard64 wPcopy = pieces[W_PAWN];
            while (wPcopy) {
                int sq = lsb(wPcopy);
                int r = sq / 8; int c = sq % 8;
                Bitboard64 fM = 0x0101010101010101ULL << c;
                if (c > 0) fM |= (0x0101010101010101ULL << (c - 1));
                if (c < 7) fM |= (0x0101010101010101ULL << (c + 1));
                Bitboard64 ahead = ~((1ULL << ((r + 1) * 8)) - 1);
                if (!(pieces[B_PAWN] & fM & ahead)) wPassMask |= (1ULL << sq);
                wPcopy &= (wPcopy - 1);
            }
        }
        Bitboard64 bPassMask = 0ULL;
        {
            Bitboard64 bPcopy = pieces[B_PAWN];
            while (bPcopy) {
                int sq = lsb(bPcopy);
                int r = sq / 8; int c = sq % 8;
                Bitboard64 fM = 0x0101010101010101ULL << c;
                if (c > 0) fM |= (0x0101010101010101ULL << (c - 1));
                if (c < 7) fM |= (0x0101010101010101ULL << (c + 1));
                Bitboard64 behind = (1ULL << (r * 8)) - 1;
                if (!(pieces[W_PAWN] & fM & behind)) bPassMask |= (1ULL << sq);
                bPcopy &= (bPcopy - 1);
            }
        }
        {
            Bitboard64 wpTemp = wPassMask;
            while (wpTemp) {
                int sq = lsb(wpTemp);
                int c = sq % 8;
                Bitboard64 adj = 0ULL;
                if (c > 0) adj |= (0x0101010101010101ULL << (c - 1));
                if (c < 7) adj |= (0x0101010101010101ULL << (c + 1));
                if (wPassMask & adj) { mg += 25; eg += 50; }
                wpTemp &= (wpTemp - 1);
            }
            Bitboard64 bpTemp = bPassMask;
            while (bpTemp) {
                int sq = lsb(bpTemp);
                int c = sq % 8;
                Bitboard64 adj = 0ULL;
                if (c > 0) adj |= (0x0101010101010101ULL << (c - 1));
                if (c < 7) adj |= (0x0101010101010101ULL << (c + 1));
                if (bPassMask & adj) { mg -= 25; eg -= 50; }
                bpTemp &= (bpTemp - 1);
            }
        }

        // 7f. Regla de Tarrasch: Torre detrás de peón pasado apoyando su avance
        {
            Bitboard64 wpTemp = wPassMask;
            while (wpTemp) {
                int sq = lsb(wpTemp);
                int r = sq / 8; int c = sq % 8;
                Bitboard64 behindMask = ((1ULL << (r * 8)) - 1) & (0x0101010101010101ULL << c);
                if (pieces[W_ROOK] & behindMask) { mg += 22; eg += 40; }
                wpTemp &= (wpTemp - 1);
            }
            Bitboard64 bpTemp = bPassMask;
            while (bpTemp) {
                int sq = lsb(bpTemp);
                int r = sq / 8; int c = sq % 8;
                Bitboard64 aheadMask = (~((1ULL << ((r + 1) * 8)) - 1)) & (0x0101010101010101ULL << c);
                if (pieces[B_ROOK] & aheadMask) { mg -= 22; eg -= 40; }
                bpTemp &= (bpTemp - 1);
            }
        }

        // 8. Regla del Cuadrado del Peón Pasado en Finales (Rule of the Square)
        int nonPawnBlackPieces = popcount(pieces[B_KNIGHT] | pieces[B_BISHOP] | pieces[B_ROOK] | pieces[B_QUEEN]);
        if (nonPawnBlackPieces == 0 && bKingSq >= 0) {
            Bitboard64 wPassed = pieces[W_PAWN];
            while (wPassed) {
                int sq = lsb(wPassed);
                int rank = sq / 8;
                int col = sq % 8;
                Bitboard64 fileMask = 0x0101010101010101ULL << col;
                if (col > 0) fileMask |= (0x0101010101010101ULL << (col - 1));
                if (col < 7) fileMask |= (0x0101010101010101ULL << (col + 1));
                Bitboard64 ahead = ~((1ULL << ((rank + 1) * 8)) - 1);
                if (!(pieces[B_PAWN] & fileMask & ahead)) {
                    int pawnDist = 7 - rank;
                    if (rank == 1) pawnDist = 5;
                    int bKingDist = std::max(std::abs(bKingSq / 8 - 7), std::abs(bKingSq % 8 - col));
                    int effectiveDist = turnWhite ? (pawnDist - 1) : pawnDist;
                    if (bKingDist > effectiveDist) {
                        eg += 650; // Peón pasado imparable
                    }
                }
                wPassed &= (wPassed - 1);
            }
        }

        int nonPawnWhitePieces = popcount(pieces[W_KNIGHT] | pieces[W_BISHOP] | pieces[W_ROOK] | pieces[W_QUEEN]);
        if (nonPawnWhitePieces == 0 && wKingSq >= 0) {
            Bitboard64 bPassed = pieces[B_PAWN];
            while (bPassed) {
                int sq = lsb(bPassed);
                int rank = sq / 8;
                int col = sq % 8;
                Bitboard64 fileMask = 0x0101010101010101ULL << col;
                if (col > 0) fileMask |= (0x0101010101010101ULL << (col - 1));
                if (col < 7) fileMask |= (0x0101010101010101ULL << (col + 1));
                Bitboard64 behind = (1ULL << (rank * 8)) - 1;
                if (!(pieces[W_PAWN] & fileMask & behind)) {
                    int pawnDist = rank;
                    if (rank == 6) pawnDist = 5;
                    int wKingDist = std::max(std::abs(wKingSq / 8 - 0), std::abs(wKingSq % 8 - col));
                    int effectiveDist = (!turnWhite) ? (pawnDist - 1) : pawnDist;
                    if (wKingDist > effectiveDist) {
                        eg -= 650; // Peón pasado negro imparable
                    }
                }
                bPassed &= (bPassed - 1);
            }
        }

        // 9. Penalización Severa y Proporcional de Piezas Colgadas (Hanging Pieces Penalty)
        // Dama blanca colgada
        if (pieces[W_QUEEN]) {
            int sq = lsb(pieces[W_QUEEN]);
            if (isSquareAttacked(sq, false) && !isSquareAttacked(sq, true)) {
                mg -= 750; eg -= 850;
            }
        }
        // Dama negra colgada
        if (pieces[B_QUEEN]) {
            int sq = lsb(pieces[B_QUEEN]);
            if (isSquareAttacked(sq, true) && !isSquareAttacked(sq, false)) {
                mg += 750; eg += 850;
            }
        }
        // Torres blancas colgadas
        Bitboard64 wR = pieces[W_ROOK];
        while (wR) {
            int sq = lsb(wR);
            if (isSquareAttacked(sq, false) && !isSquareAttacked(sq, true)) {
                mg -= 420; eg -= 480;
            }
            wR &= (wR - 1);
        }
        // Torres negras colgadas
        Bitboard64 bR = pieces[B_ROOK];
        while (bR) {
            int sq = lsb(bR);
            if (isSquareAttacked(sq, true) && !isSquareAttacked(sq, false)) {
                mg += 420; eg += 480;
            }
            bR &= (bR - 1);
        }
        // Piezas menores blancas colgadas (Caballo/Alfil)
        Bitboard64 wMin = pieces[W_KNIGHT] | pieces[W_BISHOP];
        while (wMin) {
            int sq = lsb(wMin);
            if (isSquareAttacked(sq, false) && !isSquareAttacked(sq, true)) {
                mg -= 240; eg -= 280;
            }
            wMin &= (wMin - 1);
        }
        // Piezas menores negras colgadas (Caballo/Alfil)
        Bitboard64 bMin = pieces[B_KNIGHT] | pieces[B_BISHOP];
        while (bMin) {
            int sq = lsb(bMin);
            if (isSquareAttacked(sq, true) && !isSquareAttacked(sq, false)) {
                mg += 240; eg += 280;
            }
            bMin &= (bMin - 1);
        }

        // Peones colgados atacados por piezas enemigas en casillas críticas (b2, c2, b7, c7)
        constexpr Bitboard64 CRITICAL_PAWNS_W = (1ULL << 9) | (1ULL << 10) | (1ULL << 11) | (1ULL << 12);
        constexpr Bitboard64 CRITICAL_PAWNS_B = (1ULL << 49) | (1ULL << 50) | (1ULL << 51) | (1ULL << 52);
        Bitboard64 wCritPawns = pieces[W_PAWN] & CRITICAL_PAWNS_W;
        while (wCritPawns) {
            int sq = lsb(wCritPawns);
            if (isSquareAttacked(sq, false) && !isSquareAttacked(sq, true)) {
                mg -= 80; eg -= 60;
            }
            wCritPawns &= (wCritPawns - 1);
        }
        Bitboard64 bCritPawns = pieces[B_PAWN] & CRITICAL_PAWNS_B;
        while (bCritPawns) {
            int sq = lsb(bCritPawns);
            if (isSquareAttacked(sq, true) && !isSquareAttacked(sq, false)) {
                mg += 80; eg += 60;
            }
            bCritPawns &= (bCritPawns - 1);
        }

        // 9b. Penalización por Salida Prematura y Dama Bajo Ataque
        if (pieces[W_QUEEN]) {
            int wQSq = lsb(pieces[W_QUEEN]);
            if (wQSq != 3) {
                int undevelopedMinors = 0;
                if (pieces[W_KNIGHT] & (1ULL << 1)) undevelopedMinors++; // Nb1
                if (pieces[W_KNIGHT] & (1ULL << 6)) undevelopedMinors++; // Ng1
                if (pieces[W_BISHOP] & (1ULL << 2)) undevelopedMinors++; // Bc1
                if (pieces[W_BISHOP] & (1ULL << 5)) undevelopedMinors++; // Bf1
                if (undevelopedMinors >= 3) {
                    mg -= 80;
                } else if (undevelopedMinors >= 2) {
                    mg -= 45;
                }
            }
            // Dama blanca amenazada por peón o pieza menor
            Bitboard64 bPawnAtt = ((pieces[B_PAWN] >> 7) & 0x7F7F7F7F7F7F7F7FULL) | ((pieces[B_PAWN] >> 9) & 0xFEFEFEFEFEFEFEFEULL);
            if (bPawnAtt & (1ULL << wQSq)) {
                mg -= 180; eg -= 120; // Dama bajo ataque de peón
            } else if (isSquareAttacked(wQSq, false)) {
                mg -= 90; eg -= 60;  // Dama bajo ataque enemigo
            }
        }

        if (pieces[B_QUEEN]) {
            int bQSq = lsb(pieces[B_QUEEN]);
            if (bQSq != 59) {
                int undevelopedMinors = 0;
                if (pieces[B_KNIGHT] & (1ULL << 57)) undevelopedMinors++; // Nb8
                if (pieces[B_KNIGHT] & (1ULL << 62)) undevelopedMinors++; // Ng8
                if (pieces[B_BISHOP] & (1ULL << 58)) undevelopedMinors++; // Bc8
                if (pieces[B_BISHOP] & (1ULL << 61)) undevelopedMinors++; // Bf8
                if (undevelopedMinors >= 3) {
                    mg += 80;
                } else if (undevelopedMinors >= 2) {
                    mg += 45;
                }
            }
            // Dama negra amenazada por peón o pieza menor
            Bitboard64 wPawnAtt = ((pieces[W_PAWN] << 7) & 0xFEFEFEFEFEFEFEFEULL) | ((pieces[W_PAWN] << 9) & 0x7F7F7F7F7F7F7F7FULL);
            if (wPawnAtt & (1ULL << bQSq)) {
                mg += 180; eg += 120;
            } else if (isSquareAttacked(bQSq, true)) {
                mg += 90; eg += 60;
            }
        }

        // 9c. Dinámica Activa de Finales: Centralización del Rey & Proximidad a Peones
        if (wKingSq >= 0 && bKingSq >= 0) {
            int wKR = wKingSq / 8, wKC = wKingSq % 8;
            int bKR = bKingSq / 8, bKC = bKingSq % 8;

            // 1. Centralización Activa del Rey en Finales (Endgame King Centralization)
            int wCenterDist = std::abs(wKR * 2 - 7) + std::abs(wKC * 2 - 7); // 0 (centro) a 14 (esquinas)
            int bCenterDist = std::abs(bKR * 2 - 7) + std::abs(bKC * 2 - 7);
            eg += (14 - wCenterDist) * 4;
            eg -= (14 - bCenterDist) * 4;

            // 2. Proximidad del Rey a los Peones (King Proximity to Pawns)
            if (pieces[W_PAWN]) {
                int wKingMinPawnDist = 8;
                Bitboard64 wp = pieces[W_PAWN];
                while (wp) {
                    int sq = lsb(wp);
                    int d = std::max(std::abs(wKR - sq / 8), std::abs(wKC - sq % 8));
                    if (d < wKingMinPawnDist) wKingMinPawnDist = d;
                    wp &= (wp - 1);
                }
                eg += (7 - wKingMinPawnDist) * 6;
            }

            if (pieces[B_PAWN]) {
                int bKingMinPawnDist = 8;
                Bitboard64 bp = pieces[B_PAWN];
                while (bp) {
                    int sq = lsb(bp);
                    int d = std::max(std::abs(bKR - sq / 8), std::abs(bKC - sq % 8));
                    if (d < bKingMinPawnDist) bKingMinPawnDist = d;
                    bp &= (bp - 1);
                }
                eg -= (7 - bKingMinPawnDist) * 6;
            }

            // 3. Acorralamiento del Rey Débil en Finales Ganados (Cornering the Losing King)
            if (eg > 180 && pieces[W_PAWN]) {
                int bEdgeDist = std::min({ bKR, 7 - bKR, bKC, 7 - bKC });
                int kingsDist = std::max(std::abs(wKR - bKR), std::abs(wKC - bKC));
                eg += (3 - bEdgeDist) * 15 + (7 - kingsDist) * 10;
            } else if (eg < -180 && pieces[B_PAWN]) {
                int wEdgeDist = std::min({ wKR, 7 - wKR, wKC, 7 - wKC });
                int kingsDist = std::max(std::abs(wKR - bKR), std::abs(wKC - bKC));
                eg -= (3 - wEdgeDist) * 15 + (7 - kingsDist) * 10;
            }
        }

        // 10. Tapered Evaluation Interpolation
        // Fase de juego: 24 (Apertura completa) -> 0 (Final puro)
        int phase = popcount(pieces[W_KNIGHT] | pieces[B_KNIGHT]) * 1
                  + popcount(pieces[W_BISHOP] | pieces[B_BISHOP]) * 1
                  + popcount(pieces[W_ROOK]   | pieces[B_ROOK])   * 2
                  + popcount(pieces[W_QUEEN]  | pieces[B_QUEEN])  * 4;
        phase = std::clamp(phase, 0, 24);

        int score = (mg * phase + eg * (24 - phase)) / 24;
        return turnWhite ? score : -score;
    }

        void toFEN(std::string& fen) const noexcept {
        fen.clear();
        for (int rank = 7; rank >= 0; --rank) {
            int emptyCount = 0;
            for (int col = 0; col < 8; ++col) {
                int sq = rank * 8 + col;
                char piece = '.';
                for (int p = 0; p < 12; ++p) {
                    if (pieces[p] & (1ULL << sq)) {
                        constexpr char SYMBOLS[12] = {'P','N','B','R','Q','K','p','n','b','r','q','k'};
                        piece = SYMBOLS[p];
                        break;
                    }
                }
                if (piece == '.') {
                    emptyCount++;
                } else {
                    if (emptyCount > 0) {
                        fen += static_cast<char>('0' + emptyCount);
                        emptyCount = 0;
                    }
                    fen += piece;
                }
            }
            if (emptyCount > 0) fen += static_cast<char>('0' + emptyCount);
            if (rank > 0) fen += '/';
        }
        fen += turnWhite ? " w " : " b ";
        std::string castlingStr = "";
        if (castling & 1) castlingStr += 'K';
        if (castling & 2) castlingStr += 'Q';
        if (castling & 4) castlingStr += 'k';
        if (castling & 8) castlingStr += 'q';
        if (castlingStr.empty()) castlingStr = "-";
        fen += castlingStr;
        fen += " ";
        bool epLegal = false;
        if (epSquare >= 0 && epSquare < 64) {
            int epCol = epSquare % 8;
            int epRank = epSquare / 8;
            if (turnWhite && epRank == 5) {
                int vSq = epSquare - 8;
                if (epCol > 0 && (pieces[W_PAWN] & (1ULL << (vSq - 1)))) epLegal = true;
                if (epCol < 7 && (pieces[W_PAWN] & (1ULL << (vSq + 1)))) epLegal = true;
            } else if (!turnWhite && epRank == 2) {
                int vSq = epSquare + 8;
                if (epCol > 0 && (pieces[B_PAWN] & (1ULL << (vSq - 1)))) epLegal = true;
                if (epCol < 7 && (pieces[B_PAWN] & (1ULL << (vSq + 1)))) epLegal = true;
            }
        }
        if (epLegal) {
            fen += static_cast<char>('a' + (epSquare % 8));
            fen += static_cast<char>('1' + (epSquare / 8));
        } else {
            fen += "-";
        }
        fen += " " + std::to_string(halfmove) + " 1";
    }

    [[nodiscard]] std::string toFEN() const noexcept {
        std::string fen;
        fen.reserve(96);
        toFEN(fen);
        return fen;
    }

    [[nodiscard]] std::string toFEN_legacy() const noexcept {
        std::string fen = "";
        for (int rank = 7; rank >= 0; --rank) {
            int emptyCount = 0;
            for (int col = 0; col < 8; ++col) {
                int sq = rank * 8 + col;
                char piece = '.';
                for (int p = 0; p < 12; ++p) {
                    if (pieces[p] & (1ULL << sq)) {
                        constexpr char SYMBOLS[12] = {'P','N','B','R','Q','K','p','n','b','r','q','k'};
                        piece = SYMBOLS[p];
                        break;
                    }
                }
                if (piece == '.') {
                    emptyCount++;
                } else {
                    if (emptyCount > 0) {
                        fen += std::to_string(emptyCount);
                        emptyCount = 0;
                    }
                    fen += piece;
                }
            }
            if (emptyCount > 0) fen += std::to_string(emptyCount);
            if (rank > 0) fen += '/';
        }
        fen += turnWhite ? " w " : " b ";
        std::string castlingStr = "";
        if (castling & 1) castlingStr += 'K';
        if (castling & 2) castlingStr += 'Q';
        if (castling & 4) castlingStr += 'k';
        if (castling & 8) castlingStr += 'q';
        if (castlingStr.empty()) castlingStr = "-";
        fen += castlingStr;
        fen += " ";
        bool epLegal = false;
        if (epSquare >= 0 && epSquare < 64) {
            int epCol = epSquare % 8;
            int epRank = epSquare / 8;
            if (turnWhite && epRank == 5) {
                int vSq = epSquare - 8;
                if (epCol > 0 && (pieces[W_PAWN] & (1ULL << (vSq - 1)))) epLegal = true;
                if (epCol < 7 && (pieces[W_PAWN] & (1ULL << (vSq + 1)))) epLegal = true;
            } else if (!turnWhite && epRank == 2) {
                int vSq = epSquare + 8;
                if (epCol > 0 && (pieces[B_PAWN] & (1ULL << (vSq - 1)))) epLegal = true;
                if (epCol < 7 && (pieces[B_PAWN] & (1ULL << (vSq + 1)))) epLegal = true;
            }
        }
        if (epLegal) {
            fen += static_cast<char>('a' + (epSquare % 8));
            fen += static_cast<char>('1' + (epSquare / 8));
        } else {
            fen += "-";
        }
        fen += " " + std::to_string(halfmove) + " 1";
        return fen;
    }

    [[nodiscard]] bool isSquareAttacked(int sq, bool byWhite) const noexcept {
        if (sq < 0 || sq >= 64) return false;
        Bitboard64 rooks = byWhite ? (pieces[W_ROOK] | pieces[W_QUEEN]) : (pieces[B_ROOK] | pieces[B_QUEEN]);
        if (pextEngine.rook_attacks(sq, occAll) & rooks) return true;

        Bitboard64 bishops = byWhite ? (pieces[W_BISHOP] | pieces[W_QUEEN]) : (pieces[B_BISHOP] | pieces[B_QUEEN]);
        if (pextEngine.bishop_attacks(sq, occAll) & bishops) return true;

        Bitboard64 knights = byWhite ? pieces[W_KNIGHT] : pieces[B_KNIGHT];
        if (getKnightAttacks(sq) & knights) return true;

        if (byWhite) {
            Bitboard64 wPawns = pieces[W_PAWN];
            int r = sq / 8;
            int f = sq % 8;
            if (r > 0) {
                if (f < 7 && (wPawns & (1ULL << (sq - 7)))) return true;
                if (f > 0 && (wPawns & (1ULL << (sq - 9)))) return true;
            }
        } else {
            Bitboard64 bPawns = pieces[B_PAWN];
            int r = sq / 8;
            int f = sq % 8;
            if (r < 7) {
                if (f > 0 && (bPawns & (1ULL << (sq + 7)))) return true;
                if (f < 7 && (bPawns & (1ULL << (sq + 9)))) return true;
            }
        }

        Bitboard64 oppKing = byWhite ? pieces[W_KING] : pieces[B_KING];
        if (getKingAttacks(sq) & oppKing) return true;

        return false;
    }

    [[nodiscard]] bool isSquareAttackedNonKing(int sq, bool byWhite) const noexcept {
        if (sq < 0 || sq >= 64) return false;
        Bitboard64 rooks = byWhite ? (pieces[W_ROOK] | pieces[W_QUEEN]) : (pieces[B_ROOK] | pieces[B_QUEEN]);
        if (pextEngine.rook_attacks(sq, occAll) & rooks) return true;

        Bitboard64 bishops = byWhite ? (pieces[W_BISHOP] | pieces[W_QUEEN]) : (pieces[B_BISHOP] | pieces[B_QUEEN]);
        if (pextEngine.bishop_attacks(sq, occAll) & bishops) return true;

        Bitboard64 knights = byWhite ? pieces[W_KNIGHT] : pieces[B_KNIGHT];
        if (getKnightAttacks(sq) & knights) return true;

        if (byWhite) {
            Bitboard64 wPawns = pieces[W_PAWN];
            int r = sq / 8;
            int f = sq % 8;
            if (r > 0) {
                if (f < 7 && (wPawns & (1ULL << (sq - 7)))) return true;
                if (f > 0 && (wPawns & (1ULL << (sq - 9)))) return true;
            }
        } else {
            Bitboard64 bPawns = pieces[B_PAWN];
            int r = sq / 8;
            int f = sq % 8;
            if (r < 7) {
                if (f > 0 && (bPawns & (1ULL << (sq + 7)))) return true;
                if (f < 7 && (bPawns & (1ULL << (sq + 9)))) return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool isInCheck() const noexcept {
        int kingSq = turnWhite ? lsb(pieces[W_KING]) : lsb(pieces[B_KING]);
        if (kingSq < 0 || kingSq >= 64) return false;
        return isSquareAttacked(kingSq, !turnWhite);
    }

    [[nodiscard]] bool hasInsufficientMaterial() const noexcept {
        // FIDE Leyes del Ajedrez Art. 1.3 / 5.2.2 (Posicion Muerta)
        // Si existen peones, torres o damas, siempre es teoricamente posible forzar o dar mate
        if ((pieces[W_PAWN] | pieces[B_PAWN] | pieces[W_ROOK] | pieces[B_ROOK] | pieces[W_QUEEN] | pieces[B_QUEEN]) != 0ULL) {
            return false;
        }

        int wKnights = popcount(pieces[W_KNIGHT]);
        int wBishops = popcount(pieces[W_BISHOP]);
        int bKnights = popcount(pieces[B_KNIGHT]);
        int bBishops = popcount(pieces[B_BISHOP]);

        int wMinors = wKnights + wBishops;
        int bMinors = bKnights + bBishops;

        // Caso 1: K vs K (Rey solitario contra Rey solitario)
        if (wMinors == 0 && bMinors == 0) return true;

        // Caso 2: KB vs K o KN vs K (Un solo caballo o alfil contra rey solitario)
        if ((wMinors == 1 && bMinors == 0) || (wMinors == 0 && bMinors == 1)) return true;

        // Caso 3: KB vs KB donde ambos alfiles viajan en casillas del MISMO color
        if (wKnights == 0 && bKnights == 0 && wBishops == 1 && bBishops == 1) {
            int wSq = lsb(pieces[W_BISHOP]);
            int bSq = lsb(pieces[B_BISHOP]);
            if (wSq >= 0 && bSq >= 0) {
                bool wLight = (((wSq / 8) + (wSq % 8)) % 2) != 0;
                bool bLight = (((bSq / 8) + (bSq % 8)) % 2) != 0;
                if (wLight == bLight) return true; // Mismo color de casillas = mate matematicamente imposible
            }
        }

        return false;
    }

    [[nodiscard]] int see(uint32_t move) const noexcept {
        int from = move & 0x3F;
        int to = (move >> 6) & 0x3F;
        int attackerPiece = getPieceAt(from);
        if (attackerPiece == NO_PIECE) return 0;
        int capCode = (move >> 12) & 0x7;
        int promo = (move >> 16) & 0x7;

        constexpr int PIECE_VALS[6] = { 100, 320, 330, 500, 900, 20000 };
        int victimVal = (capCode >= 1 && capCode <= 6) ? PIECE_VALS[capCode - 1] : 0;
        if (promo > 0) victimVal += 800;

        bool oppColor = !turnWhite;
        if (!isSquareAttacked(to, oppColor)) {
            return victimVal;
        }

        // Si la casilla destino queda defendida por nosotros y el rival sólo tiene su Rey:
        // El Rey rival NO puede capturar legalmente piezas protegidas (jaque ilegal).
        if (isSquareAttacked(to, turnWhite) && !isSquareAttackedNonKing(to, oppColor)) {
            return victimVal;
        }

        int attackerVal = PIECE_VALS[attackerPiece % 6];
        return victimVal - attackerVal;
    }

    void generateLegalMoves(std::vector<uint32_t>& moves) {
        moves.clear();
        // Generador de jugadas pseudo-legales y filtrado por jaque
        generatePseudoMoves(moves, false);

        std::vector<uint32_t> legal;
        legal.reserve(moves.size());
        for (uint32_t m : moves) {
            FastBoard copy = *this;
            if (copy.makeMove(m)) {
                legal.push_back(m);
            }
        }
        moves = std::move(legal);
    }

    void generateCaptures(std::vector<uint32_t>& captures) {
        captures.clear();
        generatePseudoMoves(captures, true);
    }

    void generatePseudoMoves(std::vector<uint32_t>& list, bool onlyCaptures) const {
        Bitboard64 myPieces = turnWhite ? occWhite : occBlack;
        Bitboard64 oppPieces = turnWhite ? occBlack : occWhite;
        Bitboard64 empty = ~occAll;
        int pOffset = turnWhite ? 0 : 6;

        // 1. Caballos
        Bitboard64 knights = pieces[pOffset + 1];
        while (knights) {
            int sq = lsb(knights);
            Bitboard64 att = getKnightAttacks(sq) & ~myPieces;
            if (onlyCaptures) att &= oppPieces;
            while (att) {
                int to = lsb(att);
                int captured = getPieceAt(to);
                list.push_back(encodeMove(sq, to, captured));
                att &= (att - 1);
            }
            knights &= (knights - 1);
        }

        // 2. Alfiles & Damas
        Bitboard64 diag = pieces[pOffset + 2] | pieces[pOffset + 4];
        while (diag) {
            int sq = lsb(diag);
            Bitboard64 att = pextEngine.bishop_attacks(sq, occAll) & ~myPieces;
            if (onlyCaptures) att &= oppPieces;
            while (att) {
                int to = lsb(att);
                int captured = getPieceAt(to);
                list.push_back(encodeMove(sq, to, captured));
                att &= (att - 1);
            }
            diag &= (diag - 1);
        }

        // 3. Torres & Damas
        Bitboard64 orth = pieces[pOffset + 3] | pieces[pOffset + 4];
        while (orth) {
            int sq = lsb(orth);
            Bitboard64 att = pextEngine.rook_attacks(sq, occAll) & ~myPieces;
            if (onlyCaptures) att &= oppPieces;
            while (att) {
                int to = lsb(att);
                int captured = getPieceAt(to);
                list.push_back(encodeMove(sq, to, captured));
                att &= (att - 1);
            }
            orth &= (orth - 1);
        }

        // 4. Reyes & Enroque
        Bitboard64 king = pieces[pOffset + 5];
        if (king) {
            int sq = lsb(king);
            Bitboard64 att = getKingAttacks(sq) & ~myPieces;
            if (onlyCaptures) att &= oppPieces;
            while (att) {
                int to = lsb(att);
                int captured = getPieceAt(to);
                list.push_back(encodeMove(sq, to, captured));
                att &= (att - 1);
            }

            // Enroque (FIDE rules: no en jaque, casillas intermedias vacías y no atacadas)
            if (!onlyCaptures && !isInCheck()) {
                if (turnWhite && sq == 4) {
                    // Enroque corto blancas: e1->g1 (4->6), torre h1 (7)
                    if ((castling & 1) && (pieces[W_ROOK] & (1ULL << 7))) {
                        if (!(occAll & ((1ULL << 5) | (1ULL << 6)))) {
                            if (!isSquareAttacked(5, false) && !isSquareAttacked(6, false)) {
                                list.push_back(encodeMove(4, 6, NO_PIECE));
                            }
                        }
                    }
                    // Enroque largo blancas: e1->c1 (4->2), torre a1 (0)
                    if ((castling & 2) && (pieces[W_ROOK] & (1ULL << 0))) {
                        if (!(occAll & ((1ULL << 1) | (1ULL << 2) | (1ULL << 3)))) {
                            if (!isSquareAttacked(3, false) && !isSquareAttacked(2, false)) {
                                list.push_back(encodeMove(4, 2, NO_PIECE));
                            }
                        }
                    }
                } else if (!turnWhite && sq == 60) {
                    // Enroque corto negras: e8->g8 (60->62), torre h8 (63)
                    if ((castling & 4) && (pieces[B_ROOK] & (1ULL << 63))) {
                        if (!(occAll & ((1ULL << 61) | (1ULL << 62)))) {
                            if (!isSquareAttacked(61, true) && !isSquareAttacked(62, true)) {
                                list.push_back(encodeMove(60, 62, NO_PIECE));
                            }
                        }
                    }
                    // Enroque largo negras: e8->c8 (60->58), torre a8 (56)
                    if ((castling & 8) && (pieces[B_ROOK] & (1ULL << 56))) {
                        if (!(occAll & ((1ULL << 57) | (1ULL << 58) | (1ULL << 59)))) {
                            if (!isSquareAttacked(59, true) && !isSquareAttacked(58, true)) {
                                list.push_back(encodeMove(60, 58, NO_PIECE));
                            }
                        }
                    }
                }
            }
        }

        // 5. Peones (avance, doble avance, capturas y En Passant)
        Bitboard64 pawns = pieces[pOffset + 0];
        while (pawns) {
            int sq = lsb(pawns);
            if (turnWhite) {
                int to = sq + 8;
                if (to < 64 && ((1ULL << to) & empty)) {
                    if (to >= 56) {
                        list.push_back(encodeMove(sq, to, NO_PIECE, 4));
                        list.push_back(encodeMove(sq, to, NO_PIECE, 1));
                        list.push_back(encodeMove(sq, to, NO_PIECE, 3));
                        list.push_back(encodeMove(sq, to, NO_PIECE, 2));
                    } else if (!onlyCaptures) {
                        list.push_back(encodeMove(sq, to, NO_PIECE));
                        if (sq >= 8 && sq <= 15 && ((1ULL << (sq + 16)) & empty)) {
                            list.push_back(encodeMove(sq, sq + 16, NO_PIECE));
                        }
                    }
                }
                // Capturas normales
                if ((sq % 8) > 0) {
                    int capLeft = sq + 7;
                    if ((1ULL << capLeft) & oppPieces) {
                        int capPiece = getPieceAt(capLeft);
                        if (capLeft >= 56) {
                            list.push_back(encodeMove(sq, capLeft, capPiece, 4));
                            list.push_back(encodeMove(sq, capLeft, capPiece, 1));
                            list.push_back(encodeMove(sq, capLeft, capPiece, 3));
                            list.push_back(encodeMove(sq, capLeft, capPiece, 2));
                        } else {
                            list.push_back(encodeMove(sq, capLeft, capPiece));
                        }
                    } else if (epSquare >= 0 && capLeft == epSquare) {
                        list.push_back(encodeMove(sq, capLeft, B_PAWN)); // En Passant
                    }
                }
                if ((sq % 8) < 7) {
                    int capRight = sq + 9;
                    if ((1ULL << capRight) & oppPieces) {
                        int capPiece = getPieceAt(capRight);
                        if (capRight >= 56) {
                            list.push_back(encodeMove(sq, capRight, capPiece, 4));
                            list.push_back(encodeMove(sq, capRight, capPiece, 1));
                            list.push_back(encodeMove(sq, capRight, capPiece, 3));
                            list.push_back(encodeMove(sq, capRight, capPiece, 2));
                        } else {
                            list.push_back(encodeMove(sq, capRight, capPiece));
                        }
                    } else if (epSquare >= 0 && capRight == epSquare) {
                        list.push_back(encodeMove(sq, capRight, B_PAWN)); // En Passant
                    }
                }
            } else {
                int to = sq - 8;
                if (to >= 0 && ((1ULL << to) & empty)) {
                    if (to <= 7) {
                        list.push_back(encodeMove(sq, to, NO_PIECE, 4));
                        list.push_back(encodeMove(sq, to, NO_PIECE, 1));
                        list.push_back(encodeMove(sq, to, NO_PIECE, 3));
                        list.push_back(encodeMove(sq, to, NO_PIECE, 2));
                    } else if (!onlyCaptures) {
                        list.push_back(encodeMove(sq, to, NO_PIECE));
                        if (sq >= 48 && sq <= 55 && ((1ULL << (sq - 16)) & empty)) {
                            list.push_back(encodeMove(sq, sq - 16, NO_PIECE));
                        }
                    }
                }
                if ((sq % 8) > 0) {
                    int capLeft = sq - 9;
                    if ((1ULL << capLeft) & oppPieces) {
                        int capPiece = getPieceAt(capLeft);
                        if (capLeft <= 7) {
                            list.push_back(encodeMove(sq, capLeft, capPiece, 4));
                            list.push_back(encodeMove(sq, capLeft, capPiece, 1));
                            list.push_back(encodeMove(sq, capLeft, capPiece, 3));
                            list.push_back(encodeMove(sq, capLeft, capPiece, 2));
                        } else {
                            list.push_back(encodeMove(sq, capLeft, capPiece));
                        }
                    } else if (epSquare >= 0 && capLeft == epSquare) {
                        list.push_back(encodeMove(sq, capLeft, W_PAWN)); // En Passant
                    }
                }
                if ((sq % 8) < 7) {
                    int capRight = sq - 7;
                    if ((1ULL << capRight) & oppPieces) {
                        int capPiece = getPieceAt(capRight);
                        if (capRight <= 7) {
                            list.push_back(encodeMove(sq, capRight, capPiece, 4));
                            list.push_back(encodeMove(sq, capRight, capPiece, 1));
                            list.push_back(encodeMove(sq, capRight, capPiece, 3));
                            list.push_back(encodeMove(sq, capRight, capPiece, 2));
                        } else {
                            list.push_back(encodeMove(sq, capRight, capPiece));
                        }
                    } else if (epSquare >= 0 && capRight == epSquare) {
                        list.push_back(encodeMove(sq, capRight, W_PAWN)); // En Passant
                    }
                }
            }
            pawns &= (pawns - 1);
        }
    }

    bool makeMove(uint32_t move) {
        int from = move & 0x3F;
        int to = (move >> 6) & 0x3F;
        int promo = (move >> 16) & 0x7;

        int piece = getPieceAt(from);
        if (piece == NO_PIECE) return false;

        // No capturar piezas aliadas
        Bitboard64 friendly = turnWhite ? occWhite : occBlack;
        if ((1ULL << to) & friendly) return false;

        // Detectar si es captura al paso
        bool isEpCapture = false;
        if ((piece == W_PAWN || piece == B_PAWN) && to == epSquare && getPieceAt(to) == NO_PIECE) {
            isEpCapture = true;
        }

        // Quitar de origen
        pieces[piece] &= ~(1ULL << from);

        // Captura normal
        int captured = getPieceAt(to);
        if (captured != NO_PIECE) {
            pieces[captured] &= ~(1ULL << to);
        } else if (isEpCapture) {
            // Eliminar peón rival al paso
            int victimSq = turnWhite ? (to - 8) : (to + 8);
            int victimPiece = turnWhite ? B_PAWN : W_PAWN;
            pieces[victimPiece] &= ~(1ULL << victimSq);
        }

        // Enroque: si el rey se desplaza 2 columnas, mover también la torre
        if (piece == W_KING && from == 4) {
            if (to == 6) { // O-O
                pieces[W_ROOK] &= ~(1ULL << 7);
                pieces[W_ROOK] |= (1ULL << 5);
            } else if (to == 2) { // O-O-O
                pieces[W_ROOK] &= ~(1ULL << 0);
                pieces[W_ROOK] |= (1ULL << 3);
            }
        } else if (piece == B_KING && from == 60) {
            if (to == 62) { // O-O
                pieces[B_ROOK] &= ~(1ULL << 63);
                pieces[B_ROOK] |= (1ULL << 61);
            } else if (to == 58) { // O-O-O
                pieces[B_ROOK] &= ~(1ULL << 56);
                pieces[B_ROOK] |= (1ULL << 59);
            }
        }

        // Poner en destino (con promoción legal FIDE)
        if (piece == W_PAWN && (to >= 56 && to <= 63)) {
            int promoPiece = (promo == 1 ? W_KNIGHT : (promo == 2 ? W_BISHOP : (promo == 3 ? W_ROOK : W_QUEEN)));
            pieces[promoPiece] |= (1ULL << to);
        } else if (piece == B_PAWN && (to >= 0 && to <= 7)) {
            int promoPiece = (promo == 1 ? B_KNIGHT : (promo == 2 ? B_BISHOP : (promo == 3 ? B_ROOK : B_QUEEN)));
            pieces[promoPiece] |= (1ULL << to);
        } else {
            pieces[piece] |= (1ULL << to);
        }

        // Actualizar derechos de enroque
        if (piece == W_KING) {
            castling &= ~3; // Pierde WK (1) y WQ (2)
        } else if (piece == B_KING) {
            castling &= ~12; // Pierde BK (4) y BQ (8)
        }
        if (from == 0 || to == 0) castling &= ~2; // Torre a1
        if (from == 7 || to == 7) castling &= ~1; // Torre h1
        if (from == 56 || to == 56) castling &= ~8; // Torre a8
        if (from == 63 || to == 63) castling &= ~4; // Torre h8

        // Actualizar casilla En Passant
        if ((piece == W_PAWN || piece == B_PAWN) && std::abs(from - to) == 16) {
            epSquare = static_cast<int8_t>((from + to) / 2);
        } else {
            epSquare = -1;
        }

        // Halfmove clock
        if (piece == W_PAWN || piece == B_PAWN || captured != NO_PIECE || isEpCapture) {
            halfmove = 0;
        } else {
            halfmove++;
        }

        updateOccupancies();

        // Si el propio rey quedó en jaque, jugada ilegal
        if (isInCheck()) return false;

        turnWhite = !turnWhite;
        computeZobrist();
        return true;
    }

    [[nodiscard]] int getPieceAt(int sq) const noexcept {
        Bitboard64 mask = (1ULL << sq);
        for (int p = 0; p < 12; ++p) {
            if (pieces[p] & mask) return p;
        }
        return NO_PIECE;
    }

    static uint32_t encodeMove(int from, int to, int captured = NO_PIECE, int promo = 0) noexcept {
        int capCode = 0;
        if (captured >= 0 && captured < 12) {
            capCode = (captured % 6) + 1;
        }
        return static_cast<uint32_t>(from | (to << 6) | ((capCode & 0x7) << 12) | ((promo & 0x7) << 16));
    }

    static std::vector<int> getSquares(Bitboard64 b) {
        std::vector<int> sqs;
        while (b) {
            sqs.push_back(lsb(b));
            b &= (b - 1);
        }
        return sqs;
    }

    static Bitboard64 getKnightAttacks(int sq) noexcept {
        Bitboard64 b = 1ULL << sq;
        Bitboard64 l1 = (b >> 1) & 0x7F7F7F7F7F7F7F7FULL;
        Bitboard64 l2 = (b >> 2) & 0x3F3F3F3F3F3F3F3FULL;
        Bitboard64 r1 = (b << 1) & 0xFEFEFEFEFEFEFEFEULL;
        Bitboard64 r2 = (b << 2) & 0xFCFCFCFCFCFCFCFCULL;
        Bitboard64 h1 = l1 | r1;
        Bitboard64 h2 = l2 | r2;
        return (h1 << 16) | (h1 >> 16) | (h2 << 8) | (h2 >> 8);
    }

    static Bitboard64 getKingAttacks(int sq) noexcept {
        Bitboard64 b = 1ULL << sq;
        Bitboard64 att = ((b << 1) & 0xFEFEFEFEFEFEFEFEULL) | ((b >> 1) & 0x7F7F7F7F7F7F7F7FULL);
        Bitboard64 all = b | att;
        return att | (all << 8) | (all >> 8);
    }
};

inline SovereignPextEngine FastBoard::pextEngine;

} // namespace Raven::Core::Bitboard
