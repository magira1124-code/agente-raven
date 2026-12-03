#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/src/SovereignDualNNUE.cpp";
    std::ifstream in(path, std::ios::binary);
    if (!in) { std::cerr << "Cannot open SovereignDualNNUE.cpp\n"; return 1; }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::string target = "    std::string fen = board.toFEN();\n    int score = evaluateFEN(fen);";
    size_t pos = content.find(target);
    if (pos == std::string::npos) {
        target = "    std::string fen = board.toFEN();\r\n    int score = evaluateFEN(fen);";
        pos = content.find(target);
    }
    if (pos == std::string::npos) {
        std::cerr << "Target not found in SovereignDualNNUE.cpp\n";
        return 1;
    }

    std::string replacement = 
"    thread_local std::string fenBuffer;\n"
"    if (fenBuffer.capacity() < 96) fenBuffer.reserve(96);\n"
"    board.toFEN(fenBuffer);\n"
"    int score = evaluateFEN(fenBuffer);";

    content.replace(pos, target.length(), replacement);

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    std::cout << "Successfully patched SovereignDualNNUE.cpp with zero-alloc thread_local fenBuffer\n";
    return 0;
}
