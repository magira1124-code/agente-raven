#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/include/engine/SearchEngine.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. Single-thread master
    std::string t1 = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\r\n            return master.findBestMove";
    std::string r1 = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\r\n            master.setGameHistory(gameHistory);\r\n            return master.findBestMove";
    size_t p1 = content.find(t1);
    if (p1 != std::string::npos) content.replace(p1, t1.length(), r1);

    // 2. Multi-thread master
    std::string t2 = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\r\n        uint64_t masterNodes = 0;";
    std::string r2 = "Searcher master(sharedTT, nnue, muscle, dualNNUE);\r\n        master.setGameHistory(gameHistory);\r\n        uint64_t masterNodes = 0;";
    size_t p2 = content.find(t2);
    if (p2 != std::string::npos) content.replace(p2, t2.length(), r2);

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    std::cout << "[+] master.setGameHistory inyectado con exito!\n";
    return 0;
}
