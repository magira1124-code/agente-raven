#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/bench/bench_raven_vs_stockfish17.cpp";
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return 1;
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. Instanciar dualNNUE y pasar a ravenSMP
    std::string t1 = "Engine::TranspositionTable ravenTT;\r\n    Engine::LazySMP ravenSMP(ravenTT, &nativeNNUE, &muscle, activeThreads, nullptr);";
    std::string r1 = 
"std::cout << \"[*] Inicializando Evaluador Dual-NNUE (Big Net 133 MiB + Small Net 3.5 MiB)...\\n\";\r\n"
"    Engine::SovereignDualNNUE dualNNUE;\r\n"
"    bool dualLoaded = dualNNUE.load();\r\n"
"    std::cout << \"[+] Evaluador Dual-NNUE: \" << (dualLoaded ? \"ACTIVO (nn-1111cefa1111 + nn-37f18f62d772 en RAM)\" : \"FALLO - Usando micro-net SovereignNNUE\") << \"\\n\\n\";\r\n"
"    Engine::TranspositionTable ravenTT;\r\n"
"    Engine::LazySMP ravenSMP(ravenTT, &nativeNNUE, &muscle, activeThreads, dualLoaded ? &dualNNUE : nullptr);";

    size_t p1 = content.find(t1);
    if (p1 != std::string::npos) {
        content.replace(p1, t1.length(), r1);
        std::cout << "[+] dualNNUE inyectado en bench_raven_vs_stockfish17.cpp\n";
    } else {
        // Probar con \n
        std::string t1_lf = "Engine::TranspositionTable ravenTT;\n    Engine::LazySMP ravenSMP(ravenTT, &nativeNNUE, &muscle, activeThreads, nullptr);";
        size_t p1_lf = content.find(t1_lf);
        if (p1_lf != std::string::npos) {
            content.replace(p1_lf, t1_lf.length(), r1);
            std::cout << "[+] dualNNUE inyectado con LF\n";
        } else {
            std::cerr << "[-] No se encontro t1\n";
        }
    }

    // 2. Agregar ravenSMP.setGameHistory(&gameHistory); antes de la búsqueda
    std::string t2 = "if (isRavenTurn) {\r\n                uint32_t bookMove = book.getBookMove(board, ply, rng);";
    std::string r2 = "if (isRavenTurn) {\r\n                ravenSMP.setGameHistory(&gameHistory);\r\n                uint32_t bookMove = book.getBookMove(board, ply, rng);";
    size_t p2 = content.find(t2);
    if (p2 != std::string::npos) {
        content.replace(p2, t2.length(), r2);
        std::cout << "[+] setGameHistory inyectado en isRavenTurn\n";
    } else {
        std::string t2_lf = "if (isRavenTurn) {\n                uint32_t bookMove = book.getBookMove(board, ply, rng);";
        size_t p2_lf = content.find(t2_lf);
        if (p2_lf != std::string::npos) {
            content.replace(p2_lf, t2_lf.length(), r2);
            std::cout << "[+] setGameHistory inyectado con LF\n";
        } else {
            std::cerr << "[-] No se encontro t2\n";
        }
    }

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    return 0;
}
