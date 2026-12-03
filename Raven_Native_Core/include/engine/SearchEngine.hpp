// NIRVEN_SOVEREIGN_GENESIS_CORE﻿​‌​​‌‌‌​‍​‌​​‌​​‌‍​‌​‌​​‌​‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​‌‌​​‍​‌​​​​​‌‍​‌​​​​‌​‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​‌​‌​​‌‌‍​‌​​‌‌‌‌‍​‌​‌​‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌​‍​‌​​​‌​‌‍​‌​​‌​​‌‍​‌​​​‌‌‌‍​‌​​‌‌‌​‍​​‌​‌‌​‌‍​‌​​​‌‌‌‍​‌​​​‌​‌‍​‌​​‌‌‌​‍​‌​​​‌​‌‍​‌​‌​​‌‌‍​‌​​‌​​‌‍​‌​‌​​‌‌‍​​‌​‌‌​‌‍​​‌‌​​​​‍​‌‌‌‌​​​‍​​‌‌​‌​​‍​‌​​​‌​‌‍​​‌‌​‌​​‍​​‌‌‌​​‌‍​​‌‌​‌​‌‍​​‌‌​​‌​‍​​‌‌​‌​‌‍​​‌‌​‌‌​‍​​‌‌​‌​​‍​​‌‌​‌​‌‍​​‌‌​‌​​‍​‌​​​‌​‌‍﻿
// ============================================================================
// Module: SearchEngine.hpp (Raven Native Core C++20)
// Specification: Negamax Alpha-Beta con Poda Táctica, Quiescence & MVV-LVA
// Architecture: C++20 | Intrínsecos BMI2 | Transposition Table Lock-Free | AVX2
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan (Alpha/Beta) + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include <cstdint>
#include <cstring>
#include <array>
#include <vector>
#include <atomic>
#include <thread>
#include <chrono>
#include <algorithm>
#include <bit>
#include "../bitboard/BitboardBMI2.hpp"
#include "../contracts/CompileTimeContracts.hpp"
#include "../ethics/CosmicEthics.hpp"
#include "AffectiveHeuristics.hpp"
#include "SovereignNNUE.hpp"
#include "SovereignMuscleMemory.hpp"
#include "SovereignDualNNUE.hpp"
#include <cmath>

namespace Raven::Core::Engine {

// Tabla LMR Precalculada para Reducción Logarítmica de Movimientos Tardíos
inline const std::array<std::array<int, 64>, 64> LMR_TABLE = []() {
    std::array<std::array<int, 64>, 64> table{};
    for (int d = 1; d < 64; ++d) {
        for (int m = 1; m < 64; ++m) {
            table[d][m] = static_cast<int>(0.75 + std::log(d) * std::log(m) / 2.25);
        }
    }
    return table;
}();

constexpr int INF = 32000;
constexpr int MATE_SCORE = 30000;
constexpr int MAX_PLY = 256;

// Transposition Table Entry
enum class TTFlag : uint8_t { EXACT, LOWERBOUND, UPPERBOUND };

struct alignas(16) TTEntry {
    uint64_t hash{0};
    uint32_t move{0};
    int16_t score{0};
    uint8_t depth{0};
    TTFlag flag{TTFlag::EXACT};
};
static_assert(sizeof(TTEntry) == 16, "TTEntry must be 16 bytes for atomic 128-bit operations");

inline void storeAtomicTT(TTEntry* dst, const TTEntry& src) noexcept {
    unsigned __int128 raw;
    std::memcpy(&raw, &src, 16);
    __atomic_store_n(reinterpret_cast<unsigned __int128*>(dst), raw, __ATOMIC_RELEASE);
}

inline TTEntry loadAtomicTT(const TTEntry* src) noexcept {
    unsigned __int128 raw = __atomic_load_n(reinterpret_cast<const unsigned __int128*>(src), __ATOMIC_ACQUIRE);
    TTEntry dst;
    std::memcpy(&dst, &raw, 16);
    return dst;
}

class TranspositionTable {
public:
    static constexpr size_t SIZE = 16777216; // 16M slots (~256 MB)
    static constexpr size_t MASK = SIZE - 1;

    std::vector<TTEntry> table;
    std::atomic<uint16_t> currentEpoch{1};

    TranspositionTable() : table(SIZE) {}

    void clear() {
        TTEntry zeroEntry{};
        for (auto& e : table) {
            storeAtomicTT(&e, zeroEntry);
        }
        currentEpoch.store(1, std::memory_order_release);
    }

    void store(uint64_t hash, uint32_t move, int16_t score, uint8_t depth, TTFlag flag) {
        size_t idx = hash & MASK;
        TTEntry nextEntry{};
        nextEntry.hash = hash;
        nextEntry.move = move;
        nextEntry.score = score;
        nextEntry.depth = depth;
        nextEntry.flag = flag;

        unsigned __int128 desired = 0;
        std::memcpy(&desired, &nextEntry, 16);

        unsigned __int128 expected = __atomic_load_n(reinterpret_cast<const unsigned __int128*>(&table[idx]), __ATOMIC_RELAXED);
        while (true) {
            TTEntry curr{};
            std::memcpy(&curr, &expected, 16);

            // Politica de reemplazo atomico CAS: priorizar mayor profundidad
            if (curr.hash != 0 && curr.hash != hash && depth < curr.depth) {
                break;
            }
            if (curr.hash == hash && depth < curr.depth) {
                break;
            }

            if (__atomic_compare_exchange_n(reinterpret_cast<unsigned __int128*>(&table[idx]),
                                            &expected, desired, false,
                                            __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
                break;
            }
        }
    }

    bool probe(uint64_t hash, uint8_t depth, int alpha, int beta, int& outScore, uint32_t& outMove) {
        size_t idx = hash & MASK;
        TTEntry entry = loadAtomicTT(&table[idx]);
        if (entry.hash == hash) {
            outMove = entry.move;
            if (entry.depth >= depth) {
                if (entry.flag == TTFlag::EXACT) {
                    outScore = entry.score;
                    return true;
                }
                if (entry.flag == TTFlag::LOWERBOUND && entry.score >= beta) {
                    outScore = entry.score;
                    return true;
                }
                if (entry.flag == TTFlag::UPPERBOUND && entry.score <= alpha) {
                    outScore = entry.score;
                    return true;
                }
            }
        }
        return false;
    }

    bool getEntry(uint64_t hash, TTEntry& outEntry) const {
        size_t idx = hash & MASK;
        TTEntry entry = loadAtomicTT(&table[idx]);
        if (entry.hash == hash) {
            outEntry = entry;
            return true;
        }
        return false;
    }
};

// PeSTO Evaluation Values (Centipawns)
constexpr int PIECE_VALUES[6] = { 100, 320, 330, 500, 900, 20000 };

// Search Statistics
struct SearchStats {
    std::atomic<uint64_t> nodes{0};
    std::atomic<uint64_t> qnodes{0};
    std::atomic<uint64_t> ttHits{0};
    std::atomic<uint64_t> betaCutoffs{0};

    uint64_t totalNodes() const {
        return nodes.load(std::memory_order_relaxed) + qnodes.load(std::memory_order_relaxed);
    }

    void reset() {
        nodes.store(0, std::memory_order_relaxed);
        qnodes.store(0, std::memory_order_relaxed);
        ttHits.store(0, std::memory_order_relaxed);
        betaCutoffs.store(0, std::memory_order_relaxed);
    }
};

class Searcher {
private:
    TranspositionTable& tt;
    const SovereignNNUE* nnue{nullptr};
    const SovereignMuscleMemory* muscleMemory{nullptr};
    const SovereignDualNNUE* dualNNUE{nullptr};
    SearchStats stats;
    std::array<std::array<uint32_t, 2>, MAX_PLY> killerMoves{};
    std::array<std::array<uint32_t, 64>, 64> counterMoves{};
    std::array<std::array<int32_t, 64>, 64> historyScores{};
    std::array<std::array<std::array<int16_t, 64>, 12>, 64> continuationHistory{};
    std::array<uint64_t, MAX_PLY> searchPath{};
    AffectiveTracker affectiveTracker{};
    const std::vector<uint64_t>* gameHistory{nullptr};
    std::array<NNUEAccumulator, MAX_PLY> accumulators{};
    bool hasAccumulator{false};
    std::array<std::array<int32_t, 64>, 12> captureHistory{};
    std::array<std::atomic<int16_t>, 16384> pawnCorrHistory{};

public:
    explicit Searcher(TranspositionTable& sharedTT, const SovereignNNUE* n = nullptr, const SovereignMuscleMemory* m = nullptr, const SovereignDualNNUE* d = nullptr)
        : tt(sharedTT), nnue(n), muscleMemory(m), dualNNUE(d) {
        clearHeuristics();
        stats.reset();
        affectiveTracker.resetRoot();
    }

    void setNNUE(const SovereignNNUE* n) noexcept { nnue = n; }
    void setMuscleMemory(const SovereignMuscleMemory* m) noexcept { muscleMemory = m; }
    void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }
    void setGameHistory(const std::vector<uint64_t>* hist) noexcept { gameHistory = hist; }

    [[nodiscard]] int evaluatePosition(const Bitboard::FastBoard& board, int ply = -1) const noexcept {
        int eval = 0;
        if (dualNNUE && dualNNUE->isLoaded()) {
            eval = dualNNUE->evaluate(board);
        } else if (nnue && nnue->isLoaded()) {
            int pesto = board.evaluate();
            if (hasAccumulator && ply >= 0 && ply < MAX_PLY) {
                eval = nnue->evaluateAccumulator(accumulators[ply], board.turnWhite, pesto);
            } else {
                eval = nnue->evaluate(board, pesto);
            }
        } else {
            eval = board.evaluate();
        }
        // Correction History (CorrHist): Ajuste posicional dinámico según estructura de peones
        int corr = pawnCorrHistory[board.pawnZobrist & 16383].load(std::memory_order_relaxed);
        return std::clamp(eval + corr, -MATE_SCORE + 100, MATE_SCORE - 100);
    }

    AffectiveTracker& getAffectiveTracker() noexcept { return affectiveTracker; }
    const AffectiveTracker& getAffectiveTracker() const noexcept { return affectiveTracker; }

    void clearHeuristics() {
        for (auto& k : killerMoves) k.fill(0);
        for (auto& row : counterMoves) row.fill(0);
        for (auto& row : historyScores) row.fill(0);
        for (auto& plane : continuationHistory) { for (auto& row : plane) row.fill(0); }
        for (auto& row : captureHistory) row.fill(0);
        for (auto& slot : pawnCorrHistory) slot.store(0, std::memory_order_relaxed);
        searchPath.fill(0);
    }

    void clearStats() {
        stats.reset();
    }

    SearchStats& getStats() { return stats; }
    const SearchStats& getStats() const { return stats; }

    void updateChildAccumulator(int parentPly, int childPly, uint32_t move, const Bitboard::FastBoard& board) noexcept {
        if (!hasAccumulator || childPly >= MAX_PLY) return;
        accumulators[childPly] = accumulators[parentPly];
        int fromSq = move & 0x3F;
        int toSq = (move >> 6) & 0x3F;
        int pFrom = board.getPieceAt(fromSq);
        int capCode = (move >> 12) & 0x7;
        int promo = (move >> 16) & 0x7;
        if (pFrom != Bitboard::NO_PIECE) {
            nnue->subFeature(accumulators[childPly], pFrom, fromSq);
            if (promo > 0) {
                int promoPiece = (board.turnWhite ? 0 : 6) + promo;
                nnue->addFeature(accumulators[childPly], promoPiece, toSq);
            } else {
                nnue->addFeature(accumulators[childPly], pFrom, toSq);
            }
        }
        if (capCode > 0) {
            if (capCode == 7) { // En-passant
                int epSq = board.turnWhite ? (toSq - 8) : (toSq + 8);
                int victimPiece = board.turnWhite ? Bitboard::B_PAWN : Bitboard::W_PAWN;
                nnue->subFeature(accumulators[childPly], victimPiece, epSq);
            } else {
                int victimPiece = (board.turnWhite ? 6 : 0) + (capCode - 1);
                nnue->subFeature(accumulators[childPly], victimPiece, toSq);
            }
        }
        // Enroques
        if (pFrom == Bitboard::W_KING) {
            if (fromSq == 4 && toSq == 6) {
                nnue->subFeature(accumulators[childPly], Bitboard::W_ROOK, 7);
                nnue->addFeature(accumulators[childPly], Bitboard::W_ROOK, 5);
            } else if (fromSq == 4 && toSq == 2) {
                nnue->subFeature(accumulators[childPly], Bitboard::W_ROOK, 0);
                nnue->addFeature(accumulators[childPly], Bitboard::W_ROOK, 3);
            }
        } else if (pFrom == Bitboard::B_KING) {
            if (fromSq == 60 && toSq == 62) {
                nnue->subFeature(accumulators[childPly], Bitboard::B_ROOK, 63);
                nnue->addFeature(accumulators[childPly], Bitboard::B_ROOK, 61);
            } else if (fromSq == 60 && toSq == 58) {
                nnue->subFeature(accumulators[childPly], Bitboard::B_ROOK, 56);
                nnue->addFeature(accumulators[childPly], Bitboard::B_ROOK, 59);
            }
        }
    }

    // Quiescence Search: Capturas tácticas y evasiones completas de jaque para eliminar el Efecto Horizonte
    int quiescence(Bitboard::FastBoard& board, int alpha, int beta, int ply = 0, int qply = 0,
                   const std::chrono::steady_clock::time_point* deadline = nullptr, bool* aborted = nullptr,
                   const std::atomic<bool>* stopSignal = nullptr) {
        stats.qnodes.fetch_add(1, std::memory_order_relaxed);
        if ((stats.qnodes.load(std::memory_order_relaxed) & 2047) == 0) {
            if (stopSignal && stopSignal->load(std::memory_order_relaxed)) {
                if (aborted) *aborted = true;
                return alpha;
            }
            if (deadline && std::chrono::steady_clock::now() >= *deadline) {
                if (aborted) *aborted = true;
                return alpha;
            }
        }
        if (qply >= 32 || ply >= MAX_PLY - 1) return board.isInCheck() ? 0 : evaluatePosition(board, ply);

        bool inCheck = board.isInCheck();
        int standPat = -INF;
        if (!inCheck) {
            standPat = evaluatePosition(board, ply);
            if (standPat >= beta) return beta;
            if (standPat > alpha) alpha = standPat;
        }

        std::vector<uint32_t> captures;
        if (inCheck) {
            // Bajo jaque se deben generar todas las evasiones (incluyendo movimientos tranquilos del Rey o interposiciones)
            board.generatePseudoMoves(captures, false);
        } else {
            board.generateCaptures(captures);
            if (qply == 0) {
                // A nivel 0 de Quiescence, incluir jaques tranquilos directos para neutralizar el Efecto Horizonte en ataques de mate
                std::vector<uint32_t> allMoves;
                board.generatePseudoMoves(allMoves, false);
                for (uint32_t m : allMoves) {
                    if (((m >> 12) & 0x7) == 0) { // Jugada tranquila
                        Bitboard::FastBoard cb = board;
                        if (cb.makeMove(m) && cb.isInCheck()) {
                            captures.push_back(m);
                        }
                    }
                }
            }
        }

        // MVV-LVA move ordering para capturas/evasiones/jaques con 1-based capCode
        std::sort(captures.begin(), captures.end(), [&](uint32_t a, uint32_t b) {
            int capA = (a >> 12) & 0x7;
            int capB = (b >> 12) & 0x7;
            int victimA = (capA >= 1 && capA <= 6) ? (capA - 1) : 0;
            int victimB = (capB >= 1 && capB <= 6) ? (capB - 1) : 0;
            int promoA = (a >> 16) & 0x7;
            int promoB = (b >> 16) & 0x7;
            if (promoA > 0) victimA += 8;
            if (promoB > 0) victimB += 8;
            if (capA == 0) victimA = 5; // Jaque tranquilo tratado con alta prioridad en qply 0
            if (capB == 0) victimB = 5;
            int fromA = a & 0x3F;
            int fromB = b & 0x3F;
            int pA = board.getPieceAt(fromA);
            int pB = board.getPieceAt(fromB);
            int attackerA = (pA != Bitboard::NO_PIECE) ? (pA % 6) : 0;
            int attackerB = (pB != Bitboard::NO_PIECE) ? (pB % 6) : 0;
            return (victimA * 10 - attackerA) > (victimB * 10 - attackerB);
        });

        int legalMovesTried = 0;
        for (uint32_t move : captures) {
            int capCode = (move >> 12) & 0x7;
            int victimIdx = (capCode >= 1 && capCode <= 6) ? (capCode - 1) : 0;
            int promoIdx = (move >> 16) & 0x7;
            int fromSq = move & 0x3F;
            int toSq = (move >> 6) & 0x3F;
            int pFrom = board.getPieceAt(fromSq);
            int attackerIdx = (pFrom != Bitboard::NO_PIECE) ? (pFrom % 6) : 0;

            int victimVal = (victimIdx >= 0 && victimIdx < 6) ? PIECE_VALUES[victimIdx] : 0;
            int attackerVal = (attackerIdx >= 0 && attackerIdx < 6) ? PIECE_VALUES[attackerIdx] : 100;
            if (promoIdx > 0) victimVal += 800; // Coronación añade valor a la captura

            // 1. Delta Pruning:
            // Solo si NO estamos en jaque y es una captura
            if (!inCheck && capCode > 0 && (standPat + victimVal + 200 < alpha)) {
                continue;
            }

            Bitboard::FastBoard copy = board;
            if (!copy.makeMove(move)) continue;

            // 2. SEE Bad Capture Pruning (Static Exchange Evaluation):
            // Solo si NO estamos en jaque, el movimiento NO da jaque y el balance SEE es negativo
            if (!inCheck && capCode > 0 && !copy.isInCheck() && board.see(move) < 0) {
                continue;
            }

            updateChildAccumulator(ply, ply + 1, move, board);
            legalMovesTried++;
            int score = -quiescence(copy, -beta, -alpha, ply + 1, qply + 1, deadline, aborted, stopSignal);
            if (aborted && *aborted) return alpha;
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }

        if (inCheck && legalMovesTried == 0) {
            return -MATE_SCORE + ply + qply; // Jaque mate legal con distancia exacta desde la raíz
        }

        return alpha;
    }

    // Negamax Principal con Poda Alpha-Beta, PVS, Null Move Pruning, IIR, Check Extensions y Singular Extensions
    int negamax(Bitboard::FastBoard& board, int depth, int alpha, int beta, int ply, uint32_t& bestMoveOut,
                const std::chrono::steady_clock::time_point* deadline = nullptr, bool* aborted = nullptr,
                uint64_t maxNodesBudget = 0, uint64_t startNodes = 0, uint32_t prevMove = 0, uint32_t excludedMove = 0,
                const std::atomic<bool>* stopSignal = nullptr) {
        stats.nodes.fetch_add(1, std::memory_order_relaxed);

        if ((stats.nodes.load(std::memory_order_relaxed) & 2047) == 0) {
            if (stopSignal && stopSignal->load(std::memory_order_relaxed)) {
                if (aborted) *aborted = true;
                return alpha;
            }
            if (deadline && std::chrono::steady_clock::now() >= *deadline) {
                if (aborted) *aborted = true;
                return alpha;
            }
        }

        if (maxNodesBudget > 0 && (stats.nodes.load(std::memory_order_relaxed) & 511) == 0) {
            if (stats.totalNodes() - startNodes >= maxNodesBudget) {
                if (aborted) *aborted = true;
                return alpha;
            }
        }

        if (ply < MAX_PLY) {
            searchPath[ply] = board.zobrist;
        }

        // Detección de repetición en la rama de búsqueda (Regla FIDE de Triple Repetición O(1))
        if (ply >= 4) {
            for (int i = 4; i <= ply; i += 2) {
                if (searchPath[ply - i] == board.zobrist) {
                    return 0; // Tablas reglamentarias por repetición (0 cp)
                }
            }
        }

        // Detección de repetición con el historial de la partida real
        if (gameHistory && ply > 0) {
            for (auto it = gameHistory->rbegin(); it != gameHistory->rend(); ++it) {
                if (*it == board.zobrist) {
                    return 0; // Tablas por repetición de posición en la partida
                }
            }
        }

        if (ply >= MAX_PLY - 1) {
            return board.isInCheck() ? 0 : evaluatePosition(board, ply);
        }

        bool inCheck = board.isInCheck();
        int tacticalTension = AffectiveHeuristics::computeTacticalTension(board);

        // Check Extension: Extender búsqueda en jaque para resolver evasiones tácticas
        if (inCheck && ply < MAX_PLY - 2) {
            depth++;
        }

        if (depth <= 0) {
            return quiescence(board, alpha, beta, ply, 0, deadline, aborted, stopSignal);
        }

        int origAlpha = alpha;
        uint32_t ttMove = 0;
        int ttScore = 0;
        if (tt.probe(board.zobrist, static_cast<uint8_t>(std::min(depth, 255)), alpha, beta, ttScore, ttMove)) {
            stats.ttHits.fetch_add(1, std::memory_order_relaxed);
            bestMoveOut = ttMove;
            return ttScore;
        }

        // IIR (Internal Iterative Reduction):
        // Si no tenemos TT move en profundidad moderada (depth >= 4), reducir profundidad para sembrar la TT
        if (depth >= 4 && ttMove == 0 && !inCheck) {
            depth--;
        }

        int staticEval = 0;
        if (!inCheck) {
            staticEval = evaluatePosition(board, ply);
        }

        // Reverse Futility Pruning (Static Null Move Pruning - RFP)
        if (depth <= 3 && !inCheck && ply > 0) {
            int rfpMargin = 120 * depth;
            if (staticEval - rfpMargin >= beta) {
                stats.betaCutoffs.fetch_add(1, std::memory_order_relaxed);
                return staticEval - rfpMargin;
            }
        }

        // Poda de Movimiento Nulo Adaptativa con Guardia Anti-Zugzwang y Control de Tensión de Picard
        Bitboard::Bitboard64 nonPawnPieces = board.turnWhite
            ? (board.pieces[Bitboard::W_KNIGHT] | board.pieces[Bitboard::W_BISHOP] | board.pieces[Bitboard::W_ROOK] | board.pieces[Bitboard::W_QUEEN])
            : (board.pieces[Bitboard::B_KNIGHT] | board.pieces[Bitboard::B_BISHOP] | board.pieces[Bitboard::B_ROOK] | board.pieces[Bitboard::B_QUEEN]);

        bool hasMajor = board.turnWhite
            ? (board.pieces[Bitboard::W_QUEEN] || board.pieces[Bitboard::W_ROOK])
            : (board.pieces[Bitboard::B_QUEEN] || board.pieces[Bitboard::B_ROOK]);
        int minorCount = Bitboard::popcount(nonPawnPieces);
        bool safeFromZugzwang = hasMajor || (minorCount >= 2);

        if (depth >= 3 && !inCheck && ply > 0 && nonPawnPieces && safeFromZugzwang && tacticalTension < 75 && excludedMove == 0) {
            int R = 3 + depth / 6;
            if (staticEval - beta >= 200) R++;
            Bitboard::FastBoard nullBoard = board;
            nullBoard.turnWhite = !nullBoard.turnWhite;
            nullBoard.epSquare = -1; // Derechos al paso expiran en movimiento nulo
            nullBoard.computeZobrist();
            uint32_t dummy = 0;
            int nullScore = -negamax(nullBoard, depth - 1 - R, -beta, -beta + 1, ply + 1, dummy, deadline, aborted, maxNodesBudget, startNodes, 0, 0, stopSignal);
            if (aborted && *aborted) return alpha;
            if (nullScore >= beta) {
                stats.betaCutoffs.fetch_add(1, std::memory_order_relaxed);
                return beta; // Corte por movimiento nulo exitoso
            }
        }

        // ProbCut: Poda rápida probabilística de capturas
        if (depth >= 5 && !inCheck && ply > 0 && std::abs(beta) < MATE_SCORE - 100 && excludedMove == 0) {
            int probBeta = std::min(INF - 1, beta + 180);
            int probDepth = std::max(1, depth - 4);
            std::vector<uint32_t> probCaptures;
            board.generateCaptures(probCaptures);
            for (uint32_t pm : probCaptures) {
                if (board.see(pm) >= 0) {
                    Bitboard::FastBoard pb = board;
                    if (pb.makeMove(pm)) {
                        updateChildAccumulator(ply, ply + 1, pm, board);
                        uint32_t dummy = 0;
                        int pScore = -negamax(pb, probDepth, -probBeta, -probBeta + 1, ply + 1, dummy, deadline, aborted, maxNodesBudget, startNodes, pm, 0, stopSignal);
                        if (aborted && *aborted) return alpha;
                        if (pScore >= probBeta) {
                            stats.betaCutoffs.fetch_add(1, std::memory_order_relaxed);
                            return beta; // Corte ProbCut exitoso
                        }
                    }
                }
            }
        }

        // Singular Extension (SE) Avanzada con Multi-Cut y Extensiones Dobles/Triples
        int singularExtension = 0;
        TTEntry ttEntry{};
        if (depth >= 6 && !inCheck && ttMove != 0 && excludedMove == 0) {
            if (tt.getEntry(board.zobrist, ttEntry) && ttEntry.move == ttMove && ttEntry.flag != TTFlag::UPPERBOUND && ttEntry.depth >= depth - 3 && std::abs(ttEntry.score) < MATE_SCORE - 100) {
                int singularMargin = (depth >= 10) ? (3 * depth) : (2 * depth + 25);
                int singularBeta = ttEntry.score - singularMargin;
                int sDepth = (depth - 1) / 2;
                uint32_t dummy = 0;
                int sScore = negamax(board, sDepth, singularBeta - 1, singularBeta, ply, dummy, deadline, aborted, maxNodesBudget, startNodes, prevMove, ttMove, stopSignal);
                if (aborted && *aborted) return alpha;
                if (sScore >= singularBeta) {
                    if (singularBeta >= beta && ply > 0) {
                        stats.betaCutoffs.fetch_add(1, std::memory_order_relaxed);
                        return singularBeta; // Multi-Cut cutoff
                    }
                } else {
                    singularExtension = 1; // Singular move confirmado (+1)
                    if (sScore < singularBeta - 45) {
                        singularExtension = 2; // Double singular extension (+2)
                        if (sScore < singularBeta - 90 && depth >= 9) {
                            singularExtension = 3; // Triple singular extension (+3)
                        }
                    }
                }
            }
        }

        std::vector<uint32_t> moves;
        board.generatePseudoMoves(moves, false);

        if (moves.empty()) {
            if (inCheck) {
                return -MATE_SCORE + ply; // Jaque mate
            }
            return 0; // Tablas por rey ahogado
        }

        uint32_t counterMove = 0;
        if (prevMove != 0) {
            int pFrom = prevMove & 0x3F;
            int pTo = (prevMove >> 6) & 0x3F;
            counterMove = counterMoves[pFrom][pTo];
        }

        // Move Ordering Tiers con Memoria Muscular, TT, SEE y MVV-LVA:
        // Tier 0: Muscle Memory Move (10M - Prioridad Máxima Aprendida)
        // Tier 1: TT Move (2M)
        // Tier 2: Good Captures (SEE >= 0: 1M + seeVal*10 + MVV-LVA)
        // Tier 3: Killer 1 (900k)
        // Tier 4: Counter-Move (850k)
        // Tier 5: Killer 2 (800k)
        // Tier 6: Quiet Moves (History Heuristic + Continuation History)
        // Tier 7: Bad Captures (SEE < 0: -50k + seeVal)
        uint32_t muscleMove = 0;
        int16_t muscleScore = 0;
        bool hasMuscleMove = false;
        if (muscleMemory && muscleMemory->isLoaded()) {
            hasMuscleMove = muscleMemory->probe(board.zobrist, muscleMove, muscleScore);
        }

        struct ScoredMove {
            uint32_t move;
            int score;
        };
        std::vector<ScoredMove> scoredMoves;
        scoredMoves.reserve(moves.size());

        for (uint32_t m : moves) {
            int score = 0;
            bool isMuscleMatch = false;
            if (hasMuscleMove) {
                int mFrom = m & 0x3F;
                int mTo = (m >> 6) & 0x3F;
                int musFrom = muscleMove & 0x3F;
                int musTo = (muscleMove >> 6) & 0x3F;
                if (mFrom == musFrom && mTo == musTo) {
                    int mPromo = (m >> 16) & 0x7;
                    int musPromo = (muscleMove >> 16) & 0x7;
                    if (musPromo == 0 || musPromo == mPromo) {
                        isMuscleMatch = true;
                    }
                }
            }

            if (m == ttMove) {
                score = 2000000;
            } else if (isMuscleMatch) {
                // Prior posicional de memoria muscular: superior a capturas normales pero subordinado a la TT
                score = 1500000 + std::clamp(static_cast<int>(muscleScore), -1000, 1000);
            } else {
                int capCode = (m >> 12) & 0x7;
                int from = m & 0x3F;
                int to = (m >> 6) & 0x3F;
                if (capCode > 0) {
                    int seeVal = board.see(m);
                    int victimIdx = capCode - 1;
                    int pAt = board.getPieceAt(from);
                    int attackerIdx = (pAt != Bitboard::NO_PIECE) ? (pAt % 6) : 0;
                    if (seeVal >= 0) {
                        score = 1000000 + seeVal * 10 + (victimIdx * 10 - attackerIdx);
                        int pAt = board.getPieceAt(from);
                        if (pAt >= 0 && pAt < 12) {
                            score += captureHistory[pAt][to];
                        }
                    } else {
                        score = -50000 + seeVal; // Mala captura: explorar tras las jugadas tranquilas
                    }
                } else {
                    if (ply < MAX_PLY) {
                        if (m == killerMoves[ply][0]) score = 900000;
                        else if (m == counterMove) score = 850000;
                        else if (m == killerMoves[ply][1]) score = 800000;
                    }
                                        score += historyScores[from][to];
                    int piece = board.getPieceAt(from);
                    if (piece >= 0 && piece < 12) {
                        if (prevMove != 0) {
                            int prevTo = (prevMove >> 6) & 0x3F;
                            score += continuationHistory[prevTo][piece][to];
                        }
                    }
                }
            }
            scoredMoves.push_back({m, score});
        }

        std::sort(scoredMoves.begin(), scoredMoves.end(), [](const ScoredMove& a, const ScoredMove& b) {
            return a.score > b.score;
        });

        // Multi-Cut Pruning: Poda en Cut-nodes si múltiples jugadas a profundidad reducida causan corte beta
        if (depth >= 6 && !inCheck && ply > 0 && std::abs(beta) < MATE_SCORE - 100 && excludedMove == 0 && beta == alpha + 1) {
            int mcDepth = depth - 4;
            int cutCount = 0;
            int movesTested = 0;
            for (const auto& sm : scoredMoves) {
                if (sm.move == ttMove) continue;
                movesTested++;
                if (movesTested > 8) break;
                Bitboard::FastBoard mcb = board;
                if (mcb.makeMove(sm.move)) {
                    updateChildAccumulator(ply, ply + 1, sm.move, board);
                    uint32_t dummy = 0;
                    int mcScore = -negamax(mcb, mcDepth, -beta, -beta + 1, ply + 1, dummy, deadline, aborted, maxNodesBudget, startNodes, sm.move, 0, stopSignal);
                    if (aborted && *aborted) return alpha;
                    if (mcScore >= beta) {
                        cutCount++;
                        if (cutCount >= 3) {
                            stats.betaCutoffs.fetch_add(1, std::memory_order_relaxed);
                            return beta; // Corte Multi-Cut confirmado
                        }
                    }
                }
            }
        }

        uint32_t bestLocalMove = 0;
        int maxScore = -INF;
        int quietCount = 0;
        int legalMovesTried = 0;
        std::vector<uint32_t> quietsTried;
        quietsTried.reserve(32);

        for (size_t i = 0; i < scoredMoves.size(); ++i) {
            uint32_t move = scoredMoves[i].move;
            if (move == excludedMove) continue;

            int capCode = (move >> 12) & 0x7;
            bool isCap = (capCode > 0);
            bool isPromo = (move >> 16) & 0x7;

            // SEE Pruning en profundidades bajas (depth <= 4) - Solo en nodos internos (ply > 0)
            if (!inCheck && ply > 0 && depth <= 4 && i >= 1 && !isPromo) {
                if (isCap) {
                    if (board.see(move) < -40 * depth) {
                        continue; // Poda SEE de capturas gravemente perdedoras
                    }
                }
            }

            // Late Move Pruning (LMP) en profundidades moderadas (depth <= 4)
            // Si ya exploramos suficientes jugadas tranquilas sin corte beta, podar el resto de jugadas tranquilas
            if (!inCheck && depth <= 4 && !isCap && !isPromo && ply > 0) {
                int lmpThreshold = 3 + 2 * depth * depth;
                if (quietCount >= lmpThreshold) {
                    continue; // Poda segura de jugadas tardías fútiles
                }
            }

            Bitboard::FastBoard nextBoard = board;
            if (!nextBoard.makeMove(move)) continue;

            updateChildAccumulator(ply, ply + 1, move, board);

            legalMovesTried++;
            if (legalMovesTried == 1) {
                bestLocalMove = move;
            }

            if (!isCap && !isPromo) {
                quietCount++;
                quietsTried.push_back(move);
            }

            bool givesCheck = nextBoard.isInCheck();
            bool isKiller = (ply < MAX_PLY && (move == killerMoves[ply][0] || move == killerMoves[ply][1]));
            bool isCounter = (move == counterMove);

            // Negative SEE Pruning: Podar capturas y jugadas tranquilas que regalan piezas limpias
            if (!inCheck && !givesCheck && ply > 0 && depth <= 6 && i >= 1 && !isPromo && !isKiller && !isCounter) {
                int seeThreshold = isCap ? (-35 * depth) : (-20 * depth);
                if (board.see(move) < seeThreshold) {
                    continue; // Poda SEE segura de piezas colgadas
                }
            }

            // Futility Pruning en nodos frontera (depth <= 2)
            if (depth <= 2 && !inCheck && !givesCheck && ply > 0 && i >= 1 && !isCap && !isPromo && !isKiller && !isCounter) {
                int fpMargin = 120 * depth;
                if (staticEval + fpMargin <= alpha) {
                    continue; // Poda por futilidad segura
                }
            }

            // PVS (Principal Variation Search) con Singular Extension y Late Move Reductions (LMR)
            int ext = (i == 0 && move == ttMove) ? singularExtension : 0;
            // Recapture Extension: Preservar profundidad en intercambios tácticos forzados
            if (prevMove != 0 && ((prevMove >> 12) & 0x7) > 0 && isCap) {
                int prevTo = (prevMove >> 6) & 0x3F;
                int currTo = (move >> 6) & 0x3F;
                if (currTo == prevTo && board.see(move) >= 0) {
                    ext = std::max(ext, 1);
                }
            }
            int newDepth = depth - 1 + ext;
            if (!isCap && !isPromo) {
                // Passed Pawn Push Extension: extender si un peón avanza hacia la 7ª/2ª fila
                int fromSq = move & 0x3F;
                int toSq = (move >> 6) & 0x3F;
                int p = board.getPieceAt(fromSq);
                if ((p == 0 && toSq >= 48) || (p == 6 && toSq <= 15)) {
                    newDepth = std::min(newDepth + 1, depth);
                }
            }

            int score = 0;
            uint32_t childMove = 0;

            if (i == 0) {
                // PV Move: Búsqueda completa con ventana [alpha, beta]
                score = -negamax(nextBoard, newDepth, -beta, -alpha, ply + 1, childMove, deadline, aborted, maxNodesBudget, startNodes, move, 0, stopSignal);
                if (aborted && *aborted) return alpha;
            } else {
                // Non-PV Moves: Búsqueda con ventana nula [-alpha - 1, -alpha]
                int searchDepth = newDepth;

                // Late Move Reductions (LMR) logarítmico para movimientos tardíos y tranquilos
                if (i >= 3 && depth >= 3 && !inCheck && !isCap && !isPromo && !givesCheck && !isKiller && !isCounter) {
                    int fromSq = move & 0x3F;
                    int toSq = (move >> 6) & 0x3F;
                    int p = board.getPieceAt(fromSq);
                    // Protección de Finales: Jamás podar avances de peones hacia 5ª, 6ª o 7ª fila
                    bool isAdvancedPawnPush = (p == Bitboard::W_PAWN && toSq >= 32) || (p == Bitboard::B_PAWN && toSq <= 31);
                    if (isAdvancedPawnPush) {
                        searchDepth = newDepth;
                    } else {
                        int dIdx = std::min(depth, 63);
                        int mIdx = std::min(static_cast<int>(i), 63);
                        int reduction = LMR_TABLE[dIdx][mIdx];
                        // Coacción Afectiva de Picard: Amortiguar reducción bajo tensión táctica elevada
                        if (tacticalTension >= 65 && reduction > 1) {
                            reduction--;
                        }
                        searchDepth = std::max(1, newDepth - reduction);
                    }
                }

                score = -negamax(nextBoard, searchDepth, -alpha - 1, -alpha, ply + 1, childMove, deadline, aborted, maxNodesBudget, startNodes, move, 0, stopSignal);
                if (aborted && *aborted) return alpha;

                // Re-búsqueda si la jugada reducida superó alpha
                if (score > alpha && searchDepth < newDepth) {
                    score = -negamax(nextBoard, newDepth, -alpha - 1, -alpha, ply + 1, childMove, deadline, aborted, maxNodesBudget, startNodes, move, 0, stopSignal);
                    if (aborted && *aborted) return alpha;
                }

                // Re-búsqueda con ventana completa si la jugada entra en [alpha, beta]
                if (score > alpha && score < beta) {
                    score = -negamax(nextBoard, newDepth, -beta, -alpha, ply + 1, childMove, deadline, aborted, maxNodesBudget, startNodes, move, 0, stopSignal);
                    if (aborted && *aborted) return alpha;
                }
            }

            if (score > maxScore) {
                maxScore = score;
                bestLocalMove = move;
            }

            if (score > alpha) {
                alpha = score;
            }


            if (alpha >= beta) {
                stats.betaCutoffs.fetch_add(1, std::memory_order_relaxed);
                if (isCap) {
                    uint32_t from = move & 0x3F;
                    uint32_t to = (move >> 6) & 0x3F;
                    int pIdx = board.getPieceAt(from);
                    if (pIdx >= 0 && pIdx < 12) {
                        captureHistory[pIdx][to] += depth * depth;
                        if (captureHistory[pIdx][to] > 16384) {
                            for (auto& row : captureHistory) {
                                for (auto& val : row) val /= 2;
                            }
                        }
                    }
                } else if (ply < MAX_PLY) {
                    killerMoves[ply][1] = killerMoves[ply][0];
                    killerMoves[ply][0] = move;
                    if (prevMove != 0) {
                        int pFrom = prevMove & 0x3F;
                        int pTo = (prevMove >> 6) & 0x3F;
                        counterMoves[pFrom][pTo] = move;
                    }
                    uint32_t from = move & 0x3F;
                    uint32_t to = (move >> 6) & 0x3F;
                    int bonus = depth * depth;
                    historyScores[from][to] += bonus;

                    // History Malus: penalizar jugadas tranquilas previas que fallaron en causar corte
                    for (uint32_t qm : quietsTried) {
                        if (qm == move) continue;
                        int qFrom = qm & 0x3F;
                        int qTo = (qm >> 6) & 0x3F;
                        historyScores[qFrom][qTo] -= bonus;
                        if (historyScores[qFrom][qTo] < -16384) {
                            historyScores[qFrom][qTo] = -16384;
                        }
                    }

                    int pIdx = board.getPieceAt(from);
                    if (pIdx >= 0 && pIdx < 12 && prevMove != 0) {
                        int prevTo = (prevMove >> 6) & 0x3F;
                        int conthistBonus = depth * depth * 2;
                        continuationHistory[prevTo][pIdx][to] += conthistBonus;
                        if (continuationHistory[prevTo][pIdx][to] > 16384) {
                            for (auto& plane : continuationHistory) {
                                for (auto& row : plane) {
                                    for (auto& val : row) val /= 2;
                                }
                            }
                        }
                        // Continuation Malus para jugadas tranquilas fallidas
                        for (uint32_t qm : quietsTried) {
                            if (qm == move) continue;
                            int qFrom = qm & 0x3F;
                            int qTo = (qm >> 6) & 0x3F;
                            int qPiece = board.getPieceAt(qFrom);
                            if (qPiece >= 0 && qPiece < 12) {
                                continuationHistory[prevTo][qPiece][qTo] -= bonus;
                                if (continuationHistory[prevTo][qPiece][qTo] < -16384) {
                                    continuationHistory[prevTo][qPiece][qTo] = -16384;
                                }
                            }
                        }
                    }

                    // History Aging / Normalization
                    if (historyScores[from][to] > 16384) {
                        for (auto& row : historyScores) {
                            for (auto& val : row) val /= 2;
                        }
                    }
                }
                break; // Corte Beta
            }
        }

        if (legalMovesTried == 0) {
            if (inCheck) {
                return -MATE_SCORE + ply; // Jaque mate
            }
            return 0; // Tablas por rey ahogado
        }

        bestMoveOut = bestLocalMove;

        // Guardar en Transposition Table
        TTFlag flag = TTFlag::EXACT;
        if (maxScore <= origAlpha) flag = TTFlag::UPPERBOUND;
        else if (maxScore >= beta) flag = TTFlag::LOWERBOUND;

        tt.store(board.zobrist, bestLocalMove, static_cast<int16_t>(maxScore), static_cast<uint8_t>(std::min(depth, 255)), flag);

        // Actualización de Correction History para posiciones no de mate
        // Actualizacion atomica CAS de Correction History sin perdida de deltas entre hilos
        if (std::abs(maxScore) < MATE_SCORE - 100 && !inCheck && depth >= 2) {
            int diff = maxScore - staticEval;
            size_t pIdx = board.pawnZobrist & 16383;
            int16_t oldVal = pawnCorrHistory[pIdx].load(std::memory_order_relaxed);
            while (true) {
                int delta = std::clamp((diff - oldVal) * depth / 64, -64, 64);
                int16_t newVal = static_cast<int16_t>(std::clamp(oldVal + delta, -256, 256));
                if (pawnCorrHistory[pIdx].compare_exchange_weak(oldVal, newVal,
                                                                 std::memory_order_release,
                                                                 std::memory_order_relaxed)) {
                    break;
                }
            }
        }

        return maxScore;
    }

    uint32_t findBestMove(Bitboard::FastBoard& board, int targetDepth = 100, uint64_t* outNodesSearched = nullptr,
                          int timeLimitMs = 0, int* outDepthReached = nullptr, uint64_t nodeBudget = 0,
                          const std::atomic<bool>* stopSignal = nullptr) {
        clearHeuristics();
        affectiveTracker.resetRoot();
        uint64_t startNodes = stats.totalNodes();
        if (nnue && nnue->isLoaded()) {
            nnue->computeFullAccumulator(board, accumulators[0]);
            hasAccumulator = true;
        } else {
            hasAccumulator = false;
        }
        uint32_t bestMove = 0;
        int deepestCompleted = 1;

        auto startTime = std::chrono::steady_clock::now();
        auto deadline = (timeLimitMs > 0) ? (startTime + std::chrono::milliseconds(timeLimitMs)) : std::chrono::steady_clock::time_point::max();
        const auto* pDeadline = (timeLimitMs > 0) ? &deadline : nullptr;

        // Iterative Deepening con Ventanas de Aspiración Progresivas desde d=1 hasta targetDepth (hasta d=100)
        int prevScore = 0;

        for (int d = 1; d <= targetDepth && d < MAX_PLY; ++d) {
            if (stopSignal && stopSignal->load(std::memory_order_relaxed)) break;
            uint32_t move = 0;
            bool aborted = false;
            int score = 0;

            if (d == 1 || std::abs(prevScore) >= MATE_SCORE - 100) {
                // Primera iteración o en posición de mate: ventana completa abierta
                score = negamax(board, d, -INF, INF, 0, move, pDeadline, &aborted, nodeBudget, startNodes, 0, 0, stopSignal);
            } else {
                // Ventana de Aspiración desde d >= 2 con delta = 25 cp (Fórmula de Grok)
                int delta = 25;
                int alpha = std::max(-INF, prevScore - delta);
                int beta = std::min(INF, prevScore + delta);

                score = negamax(board, d, alpha, beta, 0, move, pDeadline, &aborted, nodeBudget, startNodes, 0, 0, stopSignal);

                // Fail-High: score superó beta -> reabrir beta a +INF
                if (!aborted && score >= beta) {
                    score = negamax(board, d, alpha, INF, 0, move, pDeadline, &aborted, nodeBudget, startNodes, 0, 0, stopSignal);
                }
                // Fail-Low: score cayó por debajo de alpha -> reabrir alpha a -INF
                else if (!aborted && score <= alpha) {
                    score = negamax(board, d, -INF, beta, 0, move, pDeadline, &aborted, nodeBudget, startNodes, 0, 0, stopSignal);
                    // Si tras reabrir alpha también supera beta (inestabilidad) -> reabrir a ventana completa
                    if (!aborted && score >= beta) {
                        score = negamax(board, d, -INF, INF, 0, move, pDeadline, &aborted, nodeBudget, startNodes, 0, 0, stopSignal);
                    }
                }
            }

            if (aborted) {
                break;
            }

            // Solo actualizar la mejor jugada si la iteración terminó con éxito dentro de la ventana
            if (move != 0) {
                bestMove = move;
                deepestCompleted = d;
                prevScore = score;
                affectiveTracker.updateRootIteration(d, move, score, board);
            }

            if (std::abs(score) >= MATE_SCORE - 100) {
                break;
            }

            if (timeLimitMs > 0) {
                auto now = std::chrono::steady_clock::now();
                if (now >= deadline) {
                    break;
                }
                int elapsedMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count());
                // Corte anticipado por alta convicción metacognitiva (Picard Heuristics)
                if (affectiveTracker.canEarlyTerminate(elapsedMs, timeLimitMs)) {
                    break;
                }
            }

            if (nodeBudget > 0 && (stats.totalNodes() - startNodes) >= nodeBudget) {
                break;
            }
        }

        if (outNodesSearched) {
            *outNodesSearched = stats.totalNodes() - startNodes;
        }
        if (outDepthReached) {
            *outDepthReached = deepestCompleted;
        }

        return bestMove;
    }
};

// ============================================================================
// Lazy SMP: Búsqueda Paralela Multi-Hilo C++20 Nativa (Shared TT Lock-Free)
// ============================================================================
class LazySMP {
private:
    TranspositionTable& sharedTT;
    const SovereignNNUE* nnue{nullptr};
    const SovereignMuscleMemory* muscle{nullptr};
    const SovereignDualNNUE* dualNNUE{nullptr};
    const std::vector<uint64_t>* gameHistory{nullptr};
    int numThreads{1};

public:
    explicit LazySMP(TranspositionTable& tt, const SovereignNNUE* n = nullptr, const SovereignMuscleMemory* m = nullptr, int threads = 0, const SovereignDualNNUE* d = nullptr)
        : sharedTT(tt), nnue(n), muscle(m), dualNNUE(d) {
        if (threads <= 0) {
            unsigned int hw = std::thread::hardware_concurrency();
            numThreads = std::clamp(static_cast<int>(hw), 1, 12);
        } else {
            numThreads = std::clamp(threads, 1, 64);
        }
    }

    void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }
    void setGameHistory(const std::vector<uint64_t>* hist) noexcept { gameHistory = hist; }

    void setThreads(int t) {
        numThreads = std::clamp(t, 1, 64);
    }

    [[nodiscard]] int getThreads() const noexcept {
        return numThreads;
    }

    uint32_t findBestMove(Bitboard::FastBoard& board, int targetDepth = 100, uint64_t* outNodesSearched = nullptr,
                          int timeLimitMs = 0, int* outDepthReached = nullptr, uint64_t nodeBudget = 0) {
        if (numThreads <= 1) {
            Searcher master(sharedTT, nnue, muscle, dualNNUE);
            master.setGameHistory(gameHistory);
            return master.findBestMove(board, targetDepth, outNodesSearched, timeLimitMs, outDepthReached, nodeBudget);
        }

        std::atomic<bool> stopSearch{false};
        std::atomic<uint64_t> totalNodesAccum{0};
        uint32_t masterBestMove = 0;
        int masterDepth = 1;

        std::vector<std::jthread> helpers;
        helpers.reserve(numThreads - 1);

        auto helperDeadline = (timeLimitMs > 0)
            ? (std::chrono::steady_clock::now() + std::chrono::milliseconds(timeLimitMs))
            : std::chrono::steady_clock::time_point::max();

        for (int t = 1; t < numThreads; ++t) {
            helpers.emplace_back([this, board, targetDepth, helperDeadline, &stopSearch, &totalNodesAccum, t]() mutable {
                Searcher helper(sharedTT, nnue, muscle, dualNNUE);
                helper.setGameHistory(gameHistory);
                int startD = (t % 2 == 0) ? 1 : 2;
                for (int d = startD; d <= targetDepth && !stopSearch.load(std::memory_order_acquire); ++d) {
                    uint32_t dummy = 0;
                    bool aborted = false;
                    int score = helper.negamax(board, d, -INF, INF, 0, dummy, &helperDeadline, &aborted, 0, 0, 0, 0, &stopSearch);
                    if (aborted || stopSearch.load(std::memory_order_acquire)) break;
                    if (std::abs(score) >= MATE_SCORE - 100) break;
                }
                totalNodesAccum.fetch_add(helper.getStats().totalNodes(), std::memory_order_relaxed);
            });
        }

        // Thread 0: Master Searcher
        Searcher master(sharedTT, nnue, muscle, dualNNUE);
        master.setGameHistory(gameHistory);
        uint64_t masterNodes = 0;
        masterBestMove = master.findBestMove(board, targetDepth, &masterNodes, timeLimitMs, &masterDepth, nodeBudget, &stopSearch);

        stopSearch.store(true, std::memory_order_release);
        helpers.clear(); // std::jthread auto-joins cleanly

        totalNodesAccum.fetch_add(masterNodes, std::memory_order_relaxed);

        if (outNodesSearched) *outNodesSearched = totalNodesAccum.load(std::memory_order_relaxed);
        if (outDepthReached) *outDepthReached = masterDepth;

        return masterBestMove;
    }
};

} // namespace Raven::Core::Engine
