#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/include/engine/SearchEngine.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::string findStr = "continuationHistory[pIdx][to] += depth * depth * 2;";
    size_t fpos = content.find(findStr);
    if (fpos != std::string::npos) {
        size_t start = content.rfind("int pIdx = board.getPieceAt(from);", fpos);
        // Encontrar el final del bloque del if (pIdx >= 0 && pIdx < 12)
        // El bloque termina después de val /= 2; } } }
        size_t agingPos = content.find("// History Aging / Normalization", fpos);
        if (start != std::string::npos && agingPos != std::string::npos) {
            std::string repl = 
"int pIdx = board.getPieceAt(from);\r\n"
"                    if (pIdx >= 0 && pIdx < 12 && prevMove != 0) {\r\n"
"                        int prevTo = (prevMove >> 6) & 0x3F;\r\n"
"                        int conthistBonus = depth * depth * 2;\r\n"
"                        continuationHistory[prevTo][pIdx][to] += conthistBonus;\r\n"
"                        if (continuationHistory[prevTo][pIdx][to] > 16384) {\r\n"
"                            for (auto& plane : continuationHistory) {\r\n"
"                                for (auto& row : plane) {\r\n"
"                                    for (auto& val : row) val /= 2;\r\n"
"                                }\r\n"
"                            }\r\n"
"                        }\r\n"
"                        // Continuation Malus para jugadas tranquilas fallidas\r\n"
"                        for (uint32_t qm : quietsTried) {\r\n"
"                            if (qm == move) continue;\r\n"
"                            int qFrom = qm & 0x3F;\r\n"
"                            int qTo = (qm >> 6) & 0x3F;\r\n"
"                            int qPiece = board.getPieceAt(qFrom);\r\n"
"                            if (qPiece >= 0 && qPiece < 12) {\r\n"
"                                continuationHistory[prevTo][qPiece][qTo] -= bonus;\r\n"
"                                if (continuationHistory[prevTo][qPiece][qTo] < -16384) {\r\n"
"                                    continuationHistory[prevTo][qPiece][qTo] = -16384;\r\n"
"                                }\r\n"
"                            }\r\n"
"                        }\r\n"
"                    }\r\n\r\n                    ";
            content.replace(start, agingPos - start, repl);
            std::cout << "[+] Bloque beta conthist 3D reemplazado!\n";
        }
    } else {
        std::cerr << "[-] findStr no encontrado\n";
    }

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    return 0;
}
