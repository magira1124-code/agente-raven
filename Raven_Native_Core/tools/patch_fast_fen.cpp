#include <iostream>
#include <fstream>
#include <string>

int main() {
    std::string path = "./Raven_Native_Core/include/bitboard/FastBoard.hpp";
    std::ifstream in(path, std::ios::binary);
    if (!in) { std::cerr << "Cannot open FastBoard.hpp\n"; return 1; }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::string target = "[[nodiscard]] std::string toFEN() const noexcept {";
    size_t pos = content.find(target);
    if (pos == std::string::npos) {
        std::cerr << "Target not found in FastBoard.hpp\n";
        return 1;
    }

    std::string replacement = 
R"(    void toFEN(std::string& fen) const noexcept {
        fen.clear();
        for (int rank = 7; rank >= 0; --rank) {
            int emptyCount = 0;
            for (int col = 0; col < 8; ++col) {
                int sq = rank * 8 + col;
                char piece = '.';
                for (int p = 0; p < 12; ++p) {
                    if (pieces[p] & (1ULL << sq)) {
                        constexpr char SYMBOLS[12] = {'P','N','B','R','Q','K','p','n','b','r','q','k'};
                        piece = SYMBOLS[p];
                        break;
                    }
                }
                if (piece == '.') {
                    emptyCount++;
                } else {
                    if (emptyCount > 0) {
                        fen += static_cast<char>('0' + emptyCount);
                        emptyCount = 0;
                    }
                    fen += piece;
                }
            }
            if (emptyCount > 0) fen += static_cast<char>('0' + emptyCount);
            if (rank > 0) fen += '/';
        }
        fen += turnWhite ? " w " : " b ";
        std::string castlingStr = "";
        if (castling & 1) castlingStr += 'K';
        if (castling & 2) castlingStr += 'Q';
        if (castling & 4) castlingStr += 'k';
        if (castling & 8) castlingStr += 'q';
        if (castlingStr.empty()) castlingStr = "-";
        fen += castlingStr;
        fen += " ";
        bool epLegal = false;
        if (epSquare >= 0 && epSquare < 64) {
            int epCol = epSquare % 8;
            int epRank = epSquare / 8;
            if (turnWhite && epRank == 5) {
                int vSq = epSquare - 8;
                if (epCol > 0 && (pieces[W_PAWN] & (1ULL << (vSq - 1)))) epLegal = true;
                if (epCol < 7 && (pieces[W_PAWN] & (1ULL << (vSq + 1)))) epLegal = true;
            } else if (!turnWhite && epRank == 2) {
                int vSq = epSquare + 8;
                if (epCol > 0 && (pieces[B_PAWN] & (1ULL << (vSq - 1)))) epLegal = true;
                if (epCol < 7 && (pieces[B_PAWN] & (1ULL << (vSq + 1)))) epLegal = true;
            }
        }
        if (epLegal) {
            fen += static_cast<char>('a' + (epSquare % 8));
            fen += static_cast<char>('1' + (epSquare / 8));
        } else {
            fen += "-";
        }
        fen += " " + std::to_string(halfmove) + " 1";
    }

    [[nodiscard]] std::string toFEN() const noexcept {
        std::string fen;
        fen.reserve(96);
        toFEN(fen);
        return fen;
    }

    [[nodiscard]] std::string toFEN_legacy() const noexcept {)";

    content.replace(pos, target.length(), replacement);

    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), content.size());
    out.close();
    std::cout << "Successfully patched FastBoard.hpp with zero-alloc toFEN(std::string&)\n";
    return 0;
}
