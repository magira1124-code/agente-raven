#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/include/engine/SearchEngine.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in) { std::cerr << "Cannot open " << path << "\n"; return 1; }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. Upgrade Singular Extension block
    std::string targetSE = 
        "        // Singular Extension (SE) con Double Extension (+2 plies)\r\n"
        "        int singularExtension = 0;\r\n"
        "        TTEntry ttEntry{};\r\n"
        "        if (depth >= 6 && ply > 0 && !inCheck && ttMove != 0 && excludedMove == 0) {\r\n"
        "            if (tt.getEntry(board.zobrist, ttEntry) && ttEntry.move == ttMove && ttEntry.flag != TTFlag::UPPERBOUND && ttEntry.depth >= depth - 3 && std::abs(ttEntry.score) < MATE_SCORE - 100) {\r\n"
        "                int singularBeta = ttEntry.score - 2 * depth;\r\n"
        "                int sDepth = (depth - 1) / 2;\r\n"
        "                uint32_t dummy = 0;\r\n"
        "                int sScore = negamax(board, sDepth, singularBeta - 1, singularBeta, ply, dummy, deadline, aborted, maxNodesBudget, startNodes, prevMove, ttMove, stopSignal);\r\n"
        "                if (aborted && *aborted) return alpha;\r\n"
        "                if (sScore < singularBeta) {\r\n"
        "                    singularExtension = 1; // Singular move confirmado (+1)\r\n"
        "                    if (sScore < singularBeta - 35 && depth >= 9) {\r\n"
        "                        singularExtension = 2; // Double singular extension (+2)\r\n"
        "                    }\r\n"
        "                }\r\n"
        "            }\r\n"
        "        }";

    std::string replSE = 
        "        // Singular Extension (SE) Avanzada con Multi-Cut y Extensiones Dobles/Triples\r\n"
        "        int singularExtension = 0;\r\n"
        "        TTEntry ttEntry{};\r\n"
        "        if (depth >= 6 && !inCheck && ttMove != 0 && excludedMove == 0) {\r\n"
        "            if (tt.getEntry(board.zobrist, ttEntry) && ttEntry.move == ttMove && ttEntry.flag != TTFlag::UPPERBOUND && ttEntry.depth >= depth - 3 && std::abs(ttEntry.score) < MATE_SCORE - 100) {\r\n"
        "                int singularMargin = (depth >= 10) ? (3 * depth) : (2 * depth + 25);\r\n"
        "                int singularBeta = ttEntry.score - singularMargin;\r\n"
        "                int sDepth = (depth - 1) / 2;\r\n"
        "                uint32_t dummy = 0;\r\n"
        "                int sScore = negamax(board, sDepth, singularBeta - 1, singularBeta, ply, dummy, deadline, aborted, maxNodesBudget, startNodes, prevMove, ttMove, stopSignal);\r\n"
        "                if (aborted && *aborted) return alpha;\r\n"
        "                if (sScore >= singularBeta) {\r\n"
        "                    if (singularBeta >= beta && ply > 0) {\r\n"
        "                        stats.betaCutoffs.fetch_add(1, std::memory_order_relaxed);\r\n"
        "                        return singularBeta; // Multi-Cut cutoff\r\n"
        "                    }\r\n"
        "                } else {\r\n"
        "                    singularExtension = 1; // Singular move confirmado (+1)\r\n"
        "                    if (sScore < singularBeta - 45) {\r\n"
        "                        singularExtension = 2; // Double singular extension (+2)\r\n"
        "                        if (sScore < singularBeta - 90 && depth >= 9) {\r\n"
        "                            singularExtension = 3; // Triple singular extension (+3)\r\n"
        "                        }\r\n"
        "                    }\r\n"
        "                }\r\n"
        "            }\r\n"
        "        }";

    size_t pos = content.find(targetSE);
    if (pos != std::string::npos) {
        content.replace(pos, targetSE.size(), replSE);
        std::cout << "[+] Upgraded Singular Extensions in SearchEngine.hpp\n";
    } else {
        std::cerr << "[-] targetSE not found!\n";
        return 1;
    }

    // 2. Add Enhanced Negative SEE Pruning for both captures and quiet moves
    std::string targetFP = "            // Futility Pruning en nodos frontera (depth <= 2)";
    std::string replSEE = 
        "            // Negative SEE Pruning: Podar capturas y jugadas tranquilas que regalan piezas limpias\r\n"
        "            if (!inCheck && !givesCheck && ply > 0 && depth <= 6 && i >= 1 && !isPromo && !isKiller && !isCounter) {\r\n"
        "                int seeThreshold = isCap ? (-35 * depth) : (-20 * depth);\r\n"
        "                if (board.see(move) < seeThreshold) {\r\n"
        "                    continue; // Poda SEE segura de piezas colgadas\r\n"
        "                }\r\n"
        "            }\r\n\r\n"
        "            // Futility Pruning en nodos frontera (depth <= 2)";

    pos = content.find(targetFP);
    if (pos != std::string::npos) {
        content.replace(pos, targetFP.size(), replSEE);
        std::cout << "[+] Added Enhanced Negative SEE Pruning in SearchEngine.hpp\n";
    } else {
        std::cerr << "[-] targetFP not found!\n";
        return 1;
    }

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    std::cout << "[+] All search improvements applied successfully!\n";
    return 0;
}
