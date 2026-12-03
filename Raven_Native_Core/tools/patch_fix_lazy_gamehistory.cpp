#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/include/engine/SearchEngine.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. Eliminar duplicado en Searcher
    std::string dup1 = "    void setGameHistory(const std::vector<uint64_t>* h) noexcept { gameHistory = h; }\r\n";
    size_t pos1 = content.find(dup1);
    if (pos1 != std::string::npos) {
        content.erase(pos1, dup1.length());
        std::cout << "[+] Duplicado eliminado con CRLF\n";
    } else {
        std::string dup1_lf = "    void setGameHistory(const std::vector<uint64_t>* h) noexcept { gameHistory = h; }\n";
        size_t pos1_lf = content.find(dup1_lf);
        if (pos1_lf != std::string::npos) {
            content.erase(pos1_lf, dup1_lf.length());
            std::cout << "[+] Duplicado eliminado con LF\n";
        }
    }

    // 2. Agregar setGameHistory a LazySMP
    std::string target2 = "void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }";
    std::string repl2   = "void setDualNNUE(const SovereignDualNNUE* d) noexcept { dualNNUE = d; }\r\n    void setGameHistory(const std::vector<uint64_t>* h) noexcept { gameHistory = h; }";
    size_t pos2 = content.find(target2);
    if (pos2 != std::string::npos) {
        content.replace(pos2, target2.length(), repl2);
        std::cout << "[+] setGameHistory anadido a LazySMP\n";
    }

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    return 0;
}
