#include <iostream>
#include <fstream>
#include <string>

int main() {
    // 1. Patch FastBoard.hpp
    {
        std::string path = "./Raven_Native_Core/include/bitboard/FastBoard.hpp";
        std::ifstream in(path, std::ios::binary);
        if (!in) { std::cerr << "Cannot open " << path << "\n"; return 1; }
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();

        // White passed pawn stop square
        std::string targetW = 
            "                // Casilla de avance libre (Unobstructed Stop Square)\r\n"
            "                if (!(occAll & (1ULL << (sq + 8)))) {\r\n"
            "                    mgBonus += 15;\r\n"
            "                    egBonus += 25;\r\n"
            "                }";
        std::string replW = 
            "                // Casilla de avance libre y control de bloqueo\r\n"
            "                if (!(occAll & (1ULL << (sq + 8)))) {\r\n"
            "                    mgBonus += 15;\r\n"
            "                    egBonus += 25;\r\n"
            "                    if (rank >= 4) egBonus += 35; // Corredor peligroso de avance libre\r\n"
            "                } else if (occBlack & (1ULL << (sq + 8))) {\r\n"
            "                    // Bloqueo directo por pieza negra: el peon esta neutralizado\r\n"
            "                    mgBonus -= 20;\r\n"
            "                    egBonus -= 45;\r\n"
            "                }";

        size_t pos = content.find(targetW);
        if (pos != std::string::npos) {
            content.replace(pos, targetW.size(), replW);
            std::cout << "[+] Patched White passed pawn blockading in FastBoard.hpp\n";
        } else {
            std::cerr << "[-] targetW not found!\n";
            return 1;
        }

        // Black passed pawn stop square
        std::string targetB = 
            "                // Casilla de avance libre (Unobstructed Stop Square)\r\n"
            "                if (!(occAll & (1ULL << (sq - 8)))) {\r\n"
            "                    mgBonus += 15;\r\n"
            "                    egBonus += 25;\r\n"
            "                }";
        std::string replB = 
            "                // Casilla de avance libre y control de bloqueo\r\n"
            "                if (!(occAll & (1ULL << (sq - 8)))) {\r\n"
            "                    mgBonus += 15;\r\n"
            "                    egBonus += 25;\r\n"
            "                    if (relRank >= 4) egBonus += 35; // Corredor peligroso de avance libre\r\n"
            "                } else if (occWhite & (1ULL << (sq - 8))) {\r\n"
            "                    // Bloqueo directo por pieza blanca: el peon negro esta neutralizado\r\n"
            "                    mgBonus -= 20;\r\n"
            "                    egBonus -= 45;\r\n"
            "                }";

        pos = content.find(targetB);
        if (pos != std::string::npos) {
            content.replace(pos, targetB.size(), replB);
            std::cout << "[+] Patched Black passed pawn blockading in FastBoard.hpp\n";
        } else {
            std::cerr << "[-] targetB not found!\n";
            return 1;
        }

        std::ofstream out(path, std::ios::binary);
        out.write(content.data(), content.size());
        out.close();
    }

    // 2. Patch bench_raven_vs_stockfish17.cpp for Dynamic Time Allocation
    {
        std::string path = "./Raven_Native_Core/bench/bench_raven_vs_stockfish17.cpp";
        std::ifstream in(path, std::ios::binary);
        if (!in) { std::cerr << "Cannot open " << path << "\n"; return 1; }
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();

        std::string targetTime = 
            "                    if (useTimeControl) {\r\n"
            "                        move = ravenSMP.findBestMove(board, 100, &moveNodes, timeControlMs);\r\n"
            "                    } else {";

        std::string replTime = 
            "                    if (useTimeControl) {\r\n"
            "                        int dynamicTimeMs = timeControlMs;\r\n"
            "                        int tension = Engine::AffectiveHeuristics::computeTacticalTension(board);\r\n"
            "                        bool inCheck = board.isInCheck();\r\n"
            "                        bool enemyAdvancedPawn = false;\r\n"
            "                        if (ravenIsWhite) {\r\n"
            "                            Bitboard::Bitboard64 bP = board.pieces[Bitboard::B_PAWN];\r\n"
            "                            while (bP) {\r\n"
            "                                int sq = Bitboard::lsb(bP);\r\n"
            "                                if (sq / 8 <= 3) { enemyAdvancedPawn = true; break; }\r\n"
            "                                bP &= (bP - 1);\r\n"
            "                            }\r\n"
            "                        } else {\r\n"
            "                            Bitboard::Bitboard64 wP = board.pieces[Bitboard::W_PAWN];\r\n"
            "                            while (wP) {\r\n"
            "                                int sq = Bitboard::lsb(wP);\r\n"
            "                                if (sq / 8 >= 4) { enemyAdvancedPawn = true; break; }\r\n"
            "                                wP &= (wP - 1);\r\n"
            "                            }\r\n"
            "                        }\r\n"
            "                        if (inCheck || tension >= 45 || enemyAdvancedPawn) {\r\n"
            "                            dynamicTimeMs = static_cast<int>(timeControlMs * 2.2);\r\n"
            "                        } else if (ply <= 10 && tension < 25) {\r\n"
            "                            dynamicTimeMs = static_cast<int>(timeControlMs * 0.7);\r\n"
            "                        }\r\n"
            "                        move = ravenSMP.findBestMove(board, 100, &moveNodes, dynamicTimeMs);\r\n"
            "                    } else {";

        size_t pos = content.find(targetTime);
        if (pos != std::string::npos) {
            content.replace(pos, targetTime.size(), replTime);
            std::cout << "[+] Patched Dynamic Time Allocation in bench_raven_vs_stockfish17.cpp\n";
        } else {
            std::cerr << "[-] targetTime not found!\n";
            return 1;
        }

        std::ofstream out(path, std::ios::binary);
        out.write(content.data(), content.size());
        out.close();
    }

    std::cout << "[+] All upgrades applied successfully!\n";
    return 0;
}
