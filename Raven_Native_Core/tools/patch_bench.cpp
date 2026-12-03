#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/bench/bench_raven_vs_stockfish17.cpp";
    std::ifstream in(path, std::ios::binary);
    if (!in) { std::cerr << "Cannot open " << path << "\n"; return 1; }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    // 1. Add headers
    std::string targetInc = "#include \"engine/SearchEngine.hpp\"";
    std::string replInc = "#include \"engine/SearchEngine.hpp\"\r\n#include \"engine/SovereignNNUE.hpp\"\r\n#include \"engine/SovereignMuscleMemory.hpp\"";
    size_t pos = content.find(targetInc);
    if (pos == std::string::npos) {
        std::cerr << "targetInc not found\n";
        return 1;
    }
    content.replace(pos, targetInc.size(), replInc);

    // 2. Replace dualNNUE loading and LazySMP invocation
    std::string targetLoad = "    std::cout << \"[*] Inicializando Evaluador Dual-NNUE HalfKAv2 en Raven Native Core...\\n\";";
    pos = content.find(targetLoad);
    if (pos == std::string::npos) {
        std::cerr << "targetLoad not found\n";
        return 1;
    }

    std::string targetSMP = "    Engine::LazySMP ravenSMP(ravenTT, nullptr, nullptr, activeThreads, &dualNNUE);";
    size_t posSMP = content.find(targetSMP, pos);
    if (posSMP == std::string::npos) {
        std::cerr << "targetSMP not found\n";
        return 1;
    }

    std::string replBlock = 
R"RAW(    std::cout << "[*] Inicializando Red Neuronal NNUE Soberana (RVTN_NUE AVX2)...\n";
    Engine::SovereignNNUE nativeNNUE;
    std::string nnuePath = "./01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin";
    if (!nativeNNUE.load(nnuePath)) {
        nativeNNUE.load("01_Arena_y_Cerebro/memory_data/Raven_Titan_Sovereign.bin");
    }
    std::cout << "[+] Red Neuronal NNUE (394 KB) cargada: " << (nativeNNUE.isLoaded() ? "ACTIVA (AVX2 Accumulator)" : "FALLO") << "\n";

    std::cout << "[*] Inicializando Memoria Muscular Soberana (14.8 MB, 1.23M Entradas)...\n";
    Engine::SovereignMuscleMemory muscle;
    std::string musclePath = "./01_Arena_y_Cerebro/memory_data/muscle_memory_chess_raw.bin";
    if (!muscle.load(musclePath)) {
        muscle.load("01_Arena_y_Cerebro/memory_data/muscle_memory_chess_raw.bin");
    }
    std::cout << "[+] Memoria Muscular Soberana cargada: " << muscle.size() << " entradas tacticas O(1) (" << (muscle.isLoaded() ? "ACTIVA" : "FALLO") << ")\n";

    Engine::OpeningBook book;
    std::cout << "[+] Libro de Aperturas GM cargado: " << book.getPositionCount() << " posiciones maestras.\n\n";

    Engine::TranspositionTable ravenTT;
    Engine::LazySMP ravenSMP(ravenTT, &nativeNNUE, &muscle, activeThreads, nullptr);)RAW";

    content.replace(pos, (posSMP + targetSMP.size()) - pos, replBlock);

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    std::cout << "[+] Patch applied successfully to bench_raven_vs_stockfish17.cpp\n";
    return 0;
}
