#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdint>
#include "bitboard/FastBoard.hpp"

using namespace Raven::Core::Bitboard;

int uciSquare(const std::string& sq) {
    if (sq.size() < 2) return -1;
    int file = sq[0] - 'a';
    int rank = sq[1] - '1';
    if (file < 0 || file > 7 || rank < 0 || rank > 7) return -1;
    return rank * 8 + file;
}

uint32_t findLegalMoveUci(FastBoard& b, const std::string& uci) {
    if (uci.size() < 4) return 0;
    int from = uciSquare(uci.substr(0, 2));
    int to = uciSquare(uci.substr(2, 2));
    if (from < 0 || to < 0) return 0;

    int promo = 0;
    if (uci.size() >= 5) {
        char p = uci[4];
        if (p == 'q') promo = 4;
        else if (p == 'n') promo = 1;
        else if (p == 'r') promo = 3;
        else if (p == 'b') promo = 2;
    }

    std::vector<uint32_t> legal;
    b.generateLegalMoves(legal);

    for (uint32_t m : legal) {
        if ((m & 0x3F) == from && ((m >> 6) & 0x3F) == to) {
            if (promo != 0) {
                if (((m >> 16) & 0x7) == promo) return m;
            } else {
                return m;
            }
        }
    }
    return 0;
}

int main() {
    std::string pgnPath = "./01_Arena_y_Cerebro/torneo_blitz_raven_sf17.pgn";
    std::ifstream f(pgnPath);
    if (!f.is_open()) {
        std::cerr << "[-] No se pudo abrir " << pgnPath << "\n";
        return 1;
    }

    std::cout << "===============================================================\n";
    std::cout << "  VERIFICADOR DE INTEGRIDAD LEGAL FIDE EN PARTIDAS DEL CLÚSTER\n";
    std::cout << "===============================================================\n";

    std::string line;
    uint64_t totalGames = 0;
    uint64_t totalPlies = 0;
    uint64_t illegalMoves = 0;

    while (std::getline(f, line)) {
        if (line.rfind("1.", 0) == 0) { // Línea de jugadas
            totalGames++;
            FastBoard b;
            std::istringstream iss(line);
            std::string token;

            while (iss >> token) {
                if (token.empty()) continue;
                if (token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "*") break;

                // Si es número de jugada (ej. "1.", "25.")
                size_t dotPos = token.find('.');
                if (dotPos != std::string::npos) {
                    token = token.substr(dotPos + 1);
                    if (token.empty()) continue;
                }

                totalPlies++;
                uint32_t m = findLegalMoveUci(b, token);
                if (m == 0) {
                    std::cerr << "[-] JUGADA ILEGAL DETECTADA en Partida #" << totalGames 
                              << " | Jugada UCI: " << token 
                              << " | Turno: " << (b.turnWhite ? "Blancas" : "Negras") << "\n";
                    illegalMoves++;
                    break;
                }

                if (!b.makeMove(m)) {
                    std::cerr << "[-] ERROR makeMove en Partida #" << totalGames 
                              << " | Jugada UCI: " << token << "\n";
                    illegalMoves++;
                    break;
                }
            }
        }
    }

    std::cout << "\n[+] Partidas PGN analizadas con éxito: " << totalGames << "\n";
    std::cout << "[+] Movimientos verificados contra motor FIDE: " << totalPlies << "\n";
    std::cout << "[+] Jugadas ilegales detectadas: " << illegalMoves << "\n";

    if (illegalMoves == 0) {
        std::cout << "\n✅ VERIFICACIÓN 100% LIMPIA: Todas las victorias y jugadas son estrictamente legales bajo el reglamento FIDE.\n";
    } else {
        std::cout << "\n❌ ERROR: Se encontraron jugadas ilegales.\n";
    }

    return illegalMoves == 0 ? 0 : 1;
}
