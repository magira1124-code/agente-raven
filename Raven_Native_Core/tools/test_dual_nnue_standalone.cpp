#include <iostream>
#include "engine/SovereignDualNNUE.hpp"
#include "bitboard/FastBoard.hpp"

int main() {
    std::cout << "[*] Probando evaluador Dual-NNUE (Big Net 133 MiB + Small Net 3.5 MiB)...\n";
    Raven::Core::Engine::SovereignDualNNUE dualNNUE;
    if (dualNNUE.load()) {
        std::cout << "[+] EXITO: Dual-NNUE cargado en memoria RAM con exito!\n";
        Raven::Core::Bitboard::FastBoard board;
        int score = dualNNUE.evaluate(board);
        std::cout << "[+] Evaluacion posicional de inicio: " << score << " cp\n";
    } else {
        std::cerr << "[-] Error al cargar Dual-NNUE\n";
        return 1;
    }
    return 0;
}
