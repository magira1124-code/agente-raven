// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: AffectiveHeuristics.hpp (Raven Native Core C++20)
// Specification: Marco de Computación Afectiva de Picard (MIT) & Criterio Sintético
// Architecture: Variables Continuas de Estado: Tensión (Arousal), Valencia (Valence), Convicción (Dominance)
// Autor Principal: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan + Antigravity (DeepMind)
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <cmath>
#include <algorithm>
#include "../bitboard/FastBoard.hpp"

namespace Raven::Core::Engine {

struct AffectiveState {
    int tension{0};     // [0, 100] Tensión Táctica / Urgencia (Arousal)
    int valence{0};     // [-100, 100] Gradiente Hedónico de Evaluación (Valence)
    int conviction{50}; // [0, 100] Convicción Metacognitiva / Invarianza de PV (Dominance)
};

class AffectiveHeuristics {
public:
    // 1. Tensión Táctica O(1): Mide el nivel de coacción táctica y peligro en el tablero
    static int computeTacticalTension(const Bitboard::FastBoard& board) noexcept {
        int tension = 0;

        // Jaque directo genera máxima urgencia táctica (+35)
        if (board.isInCheck()) {
            tension += 35;
        }

        // Material mayor y menor en combate
        int wQueens = Bitboard::popcount(board.pieces[Bitboard::W_QUEEN]);
        int bQueens = Bitboard::popcount(board.pieces[Bitboard::B_QUEEN]);
        int wMinors = Bitboard::popcount(board.pieces[Bitboard::W_KNIGHT] | board.pieces[Bitboard::W_BISHOP]);
        int bMinors = Bitboard::popcount(board.pieces[Bitboard::B_KNIGHT] | board.pieces[Bitboard::B_BISHOP]);

        // Presencia de damas y piezas menores en medio juego activo (+15 a +30)
        tension += (wQueens + bQueens) * 12;
        tension += std::min(16, (wMinors + bMinors) * 2);

        // Peligro al Rey propio: casillas alrededor del rey atacadas
        int kingSq = board.turnWhite ? Bitboard::lsb(board.pieces[Bitboard::W_KING]) : Bitboard::lsb(board.pieces[Bitboard::B_KING]);
        if (kingSq >= 0 && kingSq < 64) {
            Bitboard::Bitboard64 kingZone = board.turnWhite ? Bitboard::KING_ZONE_WHITE[kingSq] : Bitboard::KING_ZONE_BLACK[kingSq];
            Bitboard::Bitboard64 oppPieces = board.turnWhite ? board.occBlack : board.occWhite;
            int attackersInZone = Bitboard::popcount(kingZone & oppPieces);
            tension += std::min(25, attackersInZone * 8);
        }

        return std::clamp(tension, 0, 100);
    }
};

class AffectiveTracker {
private:
    uint32_t lastBestMove{0};
    int lastScore{0};
    int moveStabilityCount{0};
    int conviction{50};
    int valence{0};
    int currentTension{0};

public:
    void resetRoot() noexcept {
        lastBestMove = 0;
        lastScore = 0;
        moveStabilityCount = 0;
        conviction = 50;
        valence = 0;
        currentTension = 0;
    }

    void updateRootIteration(int depth, uint32_t bestMove, int score, const Bitboard::FastBoard& rootBoard) noexcept {
        currentTension = AffectiveHeuristics::computeTacticalTension(rootBoard);

        if (depth == 1) {
            lastBestMove = bestMove;
            lastScore = score;
            moveStabilityCount = 1;
            conviction = 50;
            valence = 0;
            return;
        }

        // Valencia: aceleración o degradación de la evaluación
        int rawValenceDelta = score - lastScore;
        valence = std::clamp(rawValenceDelta, -100, 100);

        // Estabilidad de la PV en la raíz
        if (bestMove == lastBestMove) {
            moveStabilityCount++;
        } else {
            moveStabilityCount = 1;
        }

        // Convicción Metacognitiva:
        // Si la jugada es estable y el delta de score es bajo, la convicción sube hacia 100.
        // Si la jugada cambia o el score oscila severamente, la convicción cae (duda epistémica).
        if (moveStabilityCount >= 3 && std::abs(rawValenceDelta) <= 20) {
            conviction = std::min(100, conviction + 18);
        } else if (bestMove != lastBestMove) {
            conviction = std::max(15, conviction - 35);
        } else if (std::abs(rawValenceDelta) >= 50) {
            conviction = std::max(20, conviction - 20);
        } else {
            conviction = std::min(100, conviction + 8);
        }

        lastBestMove = bestMove;
        lastScore = score;
    }

    [[nodiscard]] bool shouldExtendClock() const noexcept {
        // Extender reloj si hay baja convicción (duda) o severa caída de score (alerta táctica)
        return (conviction < 35 || valence <= -40);
    }

    [[nodiscard]] bool canEarlyTerminate(int elapsedMs, int optTimeMs) const noexcept {
        // Corte seguro solo si:
        // 1. Ya consumimos el tiempo óptimo.
        // 2. Convicción es muy alta (>= 80).
        // 3. La jugada raíz lleva al menos 3 iteraciones idéntica.
        // 4. La tensión táctica no está en nivel crítico (< 70).
        return (elapsedMs >= optTimeMs && conviction >= 80 && moveStabilityCount >= 3 && currentTension < 70);
    }

    [[nodiscard]] int getConviction() const noexcept { return conviction; }
    [[nodiscard]] int getValence() const noexcept { return valence; }
    [[nodiscard]] int getTension() const noexcept { return currentTension; }
    [[nodiscard]] int getMoveStability() const noexcept { return moveStabilityCount; }
};

} // namespace Raven::Core::Engine
