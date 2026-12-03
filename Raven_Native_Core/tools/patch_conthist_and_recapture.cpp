#include <iostream>
#include <fstream>
#include <string>
#include <sstream>

int main() {
    std::string path = "./Raven_Native_Core/include/engine/SearchEngine.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        std::cerr << "[-] Error abriendo " << path << "\n";
        return 1;
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. Reemplazar definición de continuationHistory
    std::string target1 = "std::array<std::array<int32_t, 64>, 12> continuationHistory{};";
    std::string repl1   = "std::array<std::array<std::array<int16_t, 64>, 12>, 64> continuationHistory{};";
    size_t pos1 = content.find(target1);
    if (pos1 == std::string::npos) {
        std::cerr << "[-] No se encontro target1\n";
        return 1;
    }
    content.replace(pos1, target1.length(), repl1);

    // 2. Reemplazar clearHeuristics para continuationHistory
    std::string target2 = "for (auto& row : continuationHistory) row.fill(0);";
    std::string repl2   = "for (auto& plane : continuationHistory) { for (auto& row : plane) row.fill(0); }";
    size_t pos2 = content.find(target2);
    if (pos2 == std::string::npos) {
        std::cerr << "[-] No se encontro target2\n";
        return 1;
    }
    content.replace(pos2, target2.length(), repl2);

    // 3. Move ordering continuationHistory indexing
    std::string target3 = 
"                    score += historyScores[from][to];\n"
"                    int piece = board.getPieceAt(from);\n"
"                    if (piece >= 0 && piece < 12) {\n"
"                        score += continuationHistory[piece][to];\n"
"                    }";
    std::string repl3 =
"                    score += historyScores[from][to];\n"
"                    int piece = board.getPieceAt(from);\n"
"                    if (piece >= 0 && piece < 12) {\n"
"                        if (prevMove != 0) {\n"
"                            int prevTo = (prevMove >> 6) & 0x3F;\n"
"                            score += continuationHistory[prevTo][piece][to];\n"
"                        }\n"
"                    }";
    // Normalizar \r si existen
    size_t pos3 = content.find("score += continuationHistory[piece][to];");
    if (pos3 != std::string::npos) {
        // Encontramos la línea, busquemos el bloque alrededor
        size_t startBlock = content.rfind("score += historyScores[from][to];", pos3);
        size_t endBlock = content.find("}", pos3);
        if (startBlock != std::string::npos && endBlock != std::string::npos) {
            endBlock = content.find("\n", endBlock);
            std::string toReplace = content.substr(startBlock, endBlock - startBlock + 1);
            content.replace(startBlock, toReplace.length(), repl3 + "\n");
        }
    } else {
        std::cerr << "[-] No se encontro target3\n";
        return 1;
    }

    // 4. Recapture Extension
    std::string target4 = "int ext = (i == 0 && move == ttMove) ? singularExtension : 0;";
    std::string repl4 = 
"int ext = (i == 0 && move == ttMove) ? singularExtension : 0;\n"
"            // Recapture Extension: Preservar profundidad en intercambios tácticos forzados\n"
"            if (prevMove != 0 && ((prevMove >> 12) & 0x7) > 0 && isCap) {\n"
"                int prevTo = (prevMove >> 6) & 0x3F;\n"
"                int currTo = (move >> 6) & 0x3F;\n"
"                if (currTo == prevTo && board.see(move) >= 0) {\n"
"                    ext = std::max(ext, 1);\n"
"                }\n"
"            }";
    size_t pos4 = content.find(target4);
    if (pos4 == std::string::npos) {
        std::cerr << "[-] No se encontro target4\n";
        return 1;
    }
    content.replace(pos4, target4.length(), repl4);

    // 5. Continuation Beta cutoffs & Malus
    size_t pos5 = content.find("continuationHistory[pIdx][to] += depth * depth * 2;");
    if (pos5 != std::string::npos) {
        size_t startBlock = content.rfind("int pIdx = board.getPieceAt(from);", pos5);
        size_t endBlock = content.find("break; // Corte Beta", pos5);
        if (startBlock != std::string::npos && endBlock != std::string::npos) {
            // Busquemos el cierre de la llave de pIdx antes de break
            size_t closePidx = content.rfind("}", endBlock);
            std::string repl5 =
"int pIdx = board.getPieceAt(from);\n"
"                    if (pIdx >= 0 && pIdx < 12 && prevMove != 0) {\n"
"                        int prevTo = (prevMove >> 6) & 0x3F;\n"
"                        int conthistBonus = depth * depth * 2;\n"
"                        continuationHistory[prevTo][pIdx][to] += conthistBonus;\n"
"                        if (continuationHistory[prevTo][pIdx][to] > 16384) {\n"
"                            for (auto& plane : continuationHistory) {\n"
"                                for (auto& row : plane) {\n"
"                                    for (auto& val : row) val /= 2;\n"
"                                }\n"
"                            }\n"
"                        }\n"
"                        // Continuation Malus para jugadas tranquilas fallidas\n"
"                        for (uint32_t qm : quietsTried) {\n"
"                            if (qm == move) continue;\n"
"                            int qFrom = qm & 0x3F;\n"
"                            int qTo = (qm >> 6) & 0x3F;\n"
"                            int qPiece = board.getPieceAt(qFrom);\n"
"                            if (qPiece >= 0 && qPiece < 12) {\n"
"                                continuationHistory[prevTo][qPiece][qTo] -= bonus;\n"
"                                if (continuationHistory[prevTo][qPiece][qTo] < -16384) {\n"
"                                    continuationHistory[prevTo][qPiece][qTo] = -16384;\n"
"                                }\n"
"                            }\n"
"                        }\n"
"                    }";
            // Encontrar hasta el cierre del bloque de pIdx
            size_t pidxEnd = content.find("}\n", pos5);
            if (pidxEnd != std::string::npos) {
                pidxEnd += 2;
                content.replace(startBlock, pidxEnd - startBlock, repl5 + "\n");
            }
        }
    } else {
        std::cerr << "[-] No se encontro target5\n";
        return 1;
    }

    // 6. LazySMP setGameHistory
    std::string target6 = "const SovereignDualNNUE* dualNNUE{nullptr};\n    int numThreads{1};";
    std::string repl6 = 
"const SovereignDualNNUE* dualNNUE{nullptr};\n"
"    const std::vector<uint64_t>* gameHistory{nullptr};\n"
"    int numThreads{1};";
    size_t pos6 = content.find("const SovereignDualNNUE* dualNNUE{nullptr};");
    if (pos6 != std::string::npos) {
        size_t nextSemicolon = content.find("int numThreads{1};", pos6);
        if (nextSemicolon != std::string::npos) {
            content.insert(nextSemicolon, "const std::vector<uint64_t>* gameHistory{nullptr};\n    ");
        }
    }

    // Método setGameHistory en LazySMP
    std::string target7 = "void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }";
    std::string repl7 = 
"void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }\n"
"    void setGameHistory(const std::vector<uint64_t>* h) noexcept { gameHistory = h; }";
    size_t pos7 = content.find(target7);
    if (pos7 != std::string::npos) {
        content.replace(pos7, target7.length(), repl7);
    }

    // Pasar gameHistory a master y helper en findBestMove
    std::string target8 = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\n            return master.findBestMove";
    std::string repl8   = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\n            master.setGameHistory(gameHistory);\n            return master.findBestMove";
    size_t pos8 = content.find(target8);
    if (pos8 != std::string::npos) {
        content.replace(pos8, target8.length(), repl8);
    }

    std::string target9 = "Searcher helper(sharedTT, nnue, muscle, dualNNUE);";
    std::string repl9   = "Searcher helper(sharedTT, nnue, muscle, dualNNUE);\n                helper.setGameHistory(gameHistory);";
    size_t pos9 = content.find(target9);
    if (pos9 != std::string::npos) {
        content.replace(pos9, target9.length(), repl9);
    }

    std::string target10 = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\n        uint64_t masterNodes = 0;";
    std::string repl10   = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\n        master.setGameHistory(gameHistory);\n        uint64_t masterNodes = 0;";
    size_t pos10 = content.find(target10);
    if (pos10 != std::string::npos) {
        content.replace(pos10, target10.length(), repl10);
    }

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        std::cerr << "[-] Error escribiendo " << path << "\n";
        return 1;
    }
    out.write(content.data(), content.size());
    out.close();

    std::cout << "[+] Parche Paso A aplicado exitosamente a SearchEngine.hpp!\n";
    return 0;
}
