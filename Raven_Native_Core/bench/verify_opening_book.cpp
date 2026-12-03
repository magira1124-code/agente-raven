#include <iostream>
#include <sstream>
#include <vector>
#include <string>
#include "bitboard/FastBoard.hpp"

using namespace Raven::Core::Bitboard;

void testLine(const std::string& name, const std::string& line) {
    FastBoard b;
    std::istringstream iss(line);
    std::string uci;
    int moveIdx = 0;
    while (iss >> uci) {
        moveIdx++;
        int from = (uci[0] - 'a') + (uci[1] - '1') * 8;
        int to = (uci[2] - 'a') + (uci[3] - '1') * 8;
        int promo = 0;
        if (uci.size() >= 5) {
            char p = static_cast<char>(std::tolower(static_cast<unsigned char>(uci[4])));
            if (p == 'q') promo = 4;
            else if (p == 'n') promo = 1;
            else if (p == 'r') promo = 3;
            else if (p == 'b') promo = 2;
        }
        uint32_t matchedMove = 0;
        std::vector<uint32_t> legals;
        b.generateLegalMoves(legals);
        for (uint32_t m : legals) {
            if ((m & 0x3F) == from && ((m >> 6) & 0x3F) == to) {
                if (promo != 0) {
                    if (((m >> 16) & 0x7) == promo) { matchedMove = m; break; }
                } else {
                    matchedMove = m; break;
                }
            }
        }
        if (matchedMove == 0) {
            std::cout << "[ERROR] Linea '" << name << "' fallo en mov " << moveIdx << " (" << uci << ")\n";
            std::cout << "  FEN actual: " << b.toFEN() << "\n";
            std::cout << "  Movimientos legales: ";
            for (uint32_t lm : legals) {
                int f = lm & 0x3F, t = (lm >> 6) & 0x3F;
                std::cout << (char)('a' + f%8) << (char)('1' + f/8) << (char)('a' + t%8) << (char)('1' + t/8) << " ";
            }
            std::cout << "\n";
            return;
        }
        b.makeMove(matchedMove);
    }
    std::cout << "[OK] Linea '" << name << "' verificada con exito (" << moveIdx << " movimientos)\n";
}

int main() {
    // 1. Taimanov:
    // 1. e4 c5 2. Nf3 e6 3. d4 cxd4 4. Nxd4 Nc6 5. Nc3 a6 6. Be2 Qc7 7. O-O Nf6 8. Be3 Bb4
    // 9. Na4 Be7 10. Nxc6 bxc6
    testLine("Siciliana Taimanov", "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6 b1c3 a7a6 f1e2 d8c7 e1g1 g8f6 c1e3 f8b4 c3a4 b4e7 d4c6 b7c6");

    // 2. Winawer:
    // 1. e4 e6 2. d4 d5 3. Nc3 Bb4 4. e5 c5 5. a3 Bxc3+ 6. bxc3 Ne7 7. Qg4 Qc7 8. Qxg7 Rg8 9. Qxh7 cxd4 10. Ne2 Nbc6
    testLine("Francesa Winawer Principal", "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4 e4e5 c7c5 a2a3 b4c3 b2c3 g8e7 d1g4 d8c7 g4g7 h8g8 g7h7 c5d4 g1e2 b8c6");

    // 3. Marshall:
    // 1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 4. Ba4 Nf6 5. O-O Be7 6. Re1 b5 7. Bb3 O-O 8. c3 d5 9. exd5 Nxd5 10. Nxe5 Nxe5 11. Rxe5 c6 12. d4 Bd6 13. Re1 Qh4 14. g3 Qh3
    testLine("Ruy Lopez Marshall", "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 e8g8 c2c3 d7d5 e4d5 f6d5 f3e5 c6e5 e1e5 c7c6 d2d4 e7d6 e5e1 d8h4 g2g3 h4h3");

    // 4. Inglesa (1. c4)
    // 1. c4 e5 2. Nc3 Nf6 3. Nf3 Nc6 4. g3 d5 5. cxd5 Nxd5 6. Bg2 Nb6 7. O-O Be7
    testLine("Inglesa 1.c4 e5", "c2c4 e7e5 b1c3 g8f6 g1f3 b8c6 g2g3 d7d5 c4d5 f6d5 f1g2 d5b6 e1g1 f8e7");

    // 5. Reti (1. Nf3)
    // 1. Nf3 d5 2. g3 Nf6 3. Bg2 c6 4. O-O Bg4 5. d3 Nbd7 6. Nbd2 e5 7. e4 Bd6
    testLine("Reti 1.Nf3 d5", "g1f3 d7d5 g2g3 g8f6 f1g2 c7c6 e1g1 c8g4 d2d3 b8d7 b1d2 e7e5 e2e4 f8d6");

    return 0;
}
