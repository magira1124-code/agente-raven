#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/include/engine/SearchEngine.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. En Searcher: arreglar bloque de setters
    size_t sIdx = content.find("void setNNUE(const SovereignNNUE* n)");
    size_t evalIdx = content.find("[[nodiscard]] int evaluatePosition", sIdx);
    if (sIdx != std::string::npos && evalIdx != std::string::npos) {
        std::string cleanSetters = 
"void setNNUE(const SovereignNNUE* n) noexcept { nnue = n; }\r\n"
"    void setMuscleMemory(const SovereignMuscleMemory* m) noexcept { muscleMemory = m; }\r\n"
"    void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }\r\n"
"    void setGameHistory(const std::vector<uint64_t>* hist) noexcept { gameHistory = hist; }\r\n\r\n    ";
        content.replace(sIdx, evalIdx - sIdx, cleanSetters);
        std::cout << "[+] Setters de Searcher limpiados.\n";
    }

    // 2. En LazySMP: encontrar class LazySMP primero
    size_t lazyPos = content.find("class LazySMP {");
    if (lazyPos != std::string::npos) {
        size_t dPos = content.find("void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }", lazyPos);
        if (dPos != std::string::npos) {
            std::string replLazy = 
"void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }\r\n    void setGameHistory(const std::vector<uint64_t>* hist) noexcept { gameHistory = hist; }";
            content.replace(dPos, std::string("void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }").length(), replLazy);
            std::cout << "[+] setGameHistory anadido a LazySMP con exito!\n";
        } else {
            std::cerr << "[-] No se encontro setDualNNUE en LazySMP\n";
        }
    } else {
        std::cerr << "[-] No se encontro class LazySMP\n";
    }

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    return 0;
}
