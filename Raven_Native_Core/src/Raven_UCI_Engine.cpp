// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Module: Raven_UCI_Engine.cpp (Raven Native Core C++20)
// Specification: Motor de Ajedrez Oficial UCI - Raven Sovereign Titan v3.0
// Architecture: C++20 | Zero-GC | Lazy SMP | NNUE Vectorizado AVX2 | Hash Lock-Free
// Autor Principal & Creador: NirvenLabs
// Co-Diseñado por: Nirven Node Labs + Raven Titan + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <thread>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <memory>

#include "bitboard/FastBoard.hpp"
#include "engine/SearchEngine.hpp"
#include "engine/SovereignNNUE.hpp"
#include "engine/SovereignMuscleMemory.hpp"
#include "engine/SovereignDualNNUE.hpp"

using namespace Raven::Core;

namespace {

std::string moveToStringUci(uint32_t move) {
    int from = move & 0x3F;
    int to = (move >> 6) & 0x3F;
    int promo = (move >> 16) & 0x7;
    std::string s;
    s += static_cast<char>('a' + (from % 8));
    s += static_cast<char>('1' + (from / 8));
    s += static_cast<char>('a' + (to % 8));
    s += static_cast<char>('1' + (to / 8));
    if (promo == 1) s += 'n';
    else if (promo == 2) s += 'b';
    else if (promo == 3) s += 'r';
    else if (promo == 4) s += 'q';
    return s;
}

uint32_t stringUciToMove(const std::string& uci, Bitboard::FastBoard& board) {
    if (uci.size() < 4) return 0;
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

    std::vector<uint32_t> legalMoves;
    board.generateLegalMoves(legalMoves);
    for (uint32_t m : legalMoves) {
        if ((m & 0x3F) == from && ((m >> 6) & 0x3F) == to) {
            if (promo != 0) {
                if (((m >> 16) & 0x7) == promo) return m;
            } else {
                return m;
            }
        }
    }
    return 0;
}

} // anonymous namespace

int main(int argc, char* argv[]) {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    // 1. Inicialización de Capas Soberanas
    Engine::TranspositionTable tt;
    Engine::SovereignNNUE nnue;
    nnue.load();

    Engine::SovereignMuscleMemory muscle;
    muscle.load();
    Engine::SovereignDualNNUE dualNNUE;
    dualNNUE.load();

    unsigned int hwThreads = std::thread::hardware_concurrency();
    int activeThreads = std::clamp(static_cast<int>(hwThreads), 1, 12);
    int moveOverheadMs = 10;

    std::unique_ptr<Engine::LazySMP> smp = std::make_unique<Engine::LazySMP>(tt, &nnue, &muscle, activeThreads, &dualNNUE);

    Bitboard::FastBoard board;
    board.reset();
    std::vector<uint64_t> gameHistory;

    // Soporte para ejecución rápida en benchmark desde CLI (ej: `raven_uci.exe bench 11`)
    if (argc >= 2 && std::string(argv[1]) == "bench") {
        int benchDepth = (argc >= 3) ? std::clamp(std::stoi(argv[2]), 1, 20) : 11;
        std::cout << "=== RAVEN SOVEREIGN TITAN v3.0 BENCHMARK (Depth=" << benchDepth << ", Threads=" << activeThreads << ") ===\n";
        uint64_t totalNodes = 0;
        int depthReached = 0;
        auto tStart = std::chrono::steady_clock::now();
        uint32_t bestMove = smp->findBestMove(board, benchDepth, &totalNodes, 0, &depthReached, 0);
        auto tEnd = std::chrono::steady_clock::now();
        double elapsedMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
        double nps = (elapsedMs > 0.0) ? (totalNodes / (elapsedMs / 1000.0)) : 0.0;
        std::cout << "Resultado: bestmove=" << moveToStringUci(bestMove)
                  << " depth=" << depthReached
                  << " nodes=" << totalNodes
                  << " time=" << elapsedMs << "ms"
                  << " nps=" << static_cast<uint64_t>(nps) << "\n";
        return 0;
    }

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        if (cmd == "uci") {
            std::cout << "id name Raven Sovereign Titan v3.0\n";
            std::cout << "id author Nirven Node Labs (Nirven Node Labs & Antigravity)\n";
            std::cout << "option name Hash type spin default 256 min 1 max 4096\n";
            std::cout << "option name Threads type spin default " << activeThreads << " min 1 max 64\n";
            std::cout << "option name MoveOverhead type spin default 10 min 0 max 5000\n";
            std::cout << "uciok\n" << std::flush;
        } else if (cmd == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (cmd == "setoption") {
            std::string nameWord, optName, valWord, optVal;
            iss >> nameWord; // "name"
            if (nameWord == "name") {
                iss >> optName;
                iss >> valWord; // "value"
                if (valWord == "value" && (iss >> optVal)) {
                    if (optName == "Threads") {
                        activeThreads = std::clamp(std::stoi(optVal), 1, 64);
                        smp->setThreads(activeThreads);
                    } else if (optName == "Hash") {
                        tt.clear();
                    } else if (optName == "MoveOverhead") {
                        moveOverheadMs = std::clamp(std::stoi(optVal), 0, 5000);
                    }
                }
            }
        } else if (cmd == "ucinewgame") {
            tt.clear();
            board.reset();
            gameHistory.clear();
        } else if (cmd == "position") {
            std::string posType;
            iss >> posType;
            if (posType == "startpos") {
                board.reset();
                gameHistory.clear();
                std::string movesWord;
                if (iss >> movesWord && movesWord == "moves") {
                    std::string mStr;
                    while (iss >> mStr) {
                        uint32_t m = stringUciToMove(mStr, board);
                        if (m != 0) {
                            board.makeMove(m);
                            gameHistory.push_back(board.zobrist);
                        }
                    }
                }
            } else if (posType == "fen") {
                std::string fenStr, token;
                int tokenCount = 0;
                while (tokenCount < 6 && (iss >> token)) {
                    if (token == "moves") break;
                    if (!fenStr.empty()) fenStr += " ";
                    fenStr += token;
                    tokenCount++;
                }
                board.loadFEN(fenStr);
                gameHistory.clear();
                gameHistory.push_back(board.zobrist);

                if (token == "moves") {
                    std::string mStr;
                    while (iss >> mStr) {
                        uint32_t m = stringUciToMove(mStr, board);
                        if (m != 0) {
                            board.makeMove(m);
                            gameHistory.push_back(board.zobrist);
                        }
                    }
                } else {
                    std::string movesWord;
                    if (iss >> movesWord && movesWord == "moves") {
                        std::string mStr;
                        while (iss >> mStr) {
                            uint32_t m = stringUciToMove(mStr, board);
                            if (m != 0) {
                                board.makeMove(m);
                                gameHistory.push_back(board.zobrist);
                            }
                        }
                    }
                }
            }
        } else if (cmd == "go") {
            int wtime = 0, btime = 0, winc = 0, binc = 0;
            int movetime = 0, depth = 100;
            uint64_t nodeBudget = 0;

            std::string sub;
            while (iss >> sub) {
                if (sub == "wtime") iss >> wtime;
                else if (sub == "btime") iss >> btime;
                else if (sub == "winc") iss >> winc;
                else if (sub == "binc") iss >> binc;
                else if (sub == "movetime") iss >> movetime;
                else if (sub == "depth") iss >> depth;
                else if (sub == "nodes") iss >> nodeBudget;
                else if (sub == "infinite") { depth = 100; movetime = 0; }
            }

            int allocatedMs = 0;
            if (movetime > 0) {
                allocatedMs = std::max(5, movetime - moveOverheadMs);
            } else {
                int myTime = board.turnWhite ? wtime : btime;
                int myInc  = board.turnWhite ? winc : binc;
                if (myTime > 0) {
                    allocatedMs = (myTime / 24) + (myInc / 2);
                    allocatedMs = std::min(allocatedMs, myTime / 3);
                    allocatedMs = std::max(5, allocatedMs - moveOverheadMs);
                }
            }

            uint64_t nodesSearched = 0;
            int depthReached = 0;
            auto t0 = std::chrono::steady_clock::now();
            uint32_t bestMove = smp->findBestMove(board, depth, &nodesSearched, allocatedMs, &depthReached, nodeBudget);
            auto t1 = std::chrono::steady_clock::now();
            double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
            uint64_t nps = (ms > 0.0) ? static_cast<uint64_t>(nodesSearched / (ms / 1000.0)) : 0;

            std::cout << "info depth " << depthReached
                      << " time " << static_cast<int>(ms)
                      << " nodes " << nodesSearched
                      << " nps " << nps << "\n";
            std::cout << "bestmove " << moveToStringUci(bestMove) << "\n" << std::flush;
        } else if (cmd == "quit") {
            break;
        }
    }

    return 0;
}
