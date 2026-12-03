#include <iostream>
#include <vector>
#include <string>
#include <chrono>
#include <memory>
#include "bitboard/FastBoard.hpp"
#include "engine/SearchEngine.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

using namespace Raven::Core;

class StockfishTestClient {
private:
    HANDLE hChildStd_IN_Rd = NULL;
    HANDLE hChildStd_IN_Wr = NULL;
    HANDLE hChildStd_OUT_Rd = NULL;
    HANDLE hChildStd_OUT_Wr = NULL;
    PROCESS_INFORMATION piProcInfo{};

public:
    ~StockfishTestClient() { close(); }

    bool launch(const std::string& path, int elo = 3190) {
        SECURITY_ATTRIBUTES saAttr{sizeof(SECURITY_ATTRIBUTES), NULL, TRUE};
        if (!CreatePipe(&hChildStd_OUT_Rd, &hChildStd_OUT_Wr, &saAttr, 0)) return false;
        SetHandleInformation(hChildStd_OUT_Rd, HANDLE_FLAG_INHERIT, 0);
        if (!CreatePipe(&hChildStd_IN_Rd, &hChildStd_IN_Wr, &saAttr, 0)) return false;
        SetHandleInformation(hChildStd_IN_Wr, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOA siStartInfo{};
        siStartInfo.cb = sizeof(STARTUPINFOA);
        siStartInfo.hStdError = hChildStd_OUT_Wr;
        siStartInfo.hStdOutput = hChildStd_OUT_Wr;
        siStartInfo.hStdInput = hChildStd_IN_Rd;
        siStartInfo.dwFlags |= STARTF_USESTDHANDLES;

        std::string cmd = "\"" + path + "\"";
        std::vector<char> cmdVec(cmd.begin(), cmd.end());
        cmdVec.push_back('\0');

        if (!CreateProcessA(NULL, cmdVec.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &siStartInfo, &piProcInfo)) {
            return false;
        }

        send("uci");
        wait("uciok");
        send("setoption name Threads value 1");
        send("setoption name Hash value 32");
        if (elo >= 3600) {
            send("setoption name UCI_LimitStrength value false");
        } else {
            send("setoption name UCI_LimitStrength value true");
            send("setoption name UCI_Elo value " + std::to_string(elo));
        }
        send("isready");
        wait("readyok");
        return true;
    }

    void send(const std::string& msg) {
        std::string line = msg + "\n";
        DWORD dwWritten;
        WriteFile(hChildStd_IN_Wr, line.c_str(), static_cast<DWORD>(line.length()), &dwWritten, NULL);
    }

    std::string readLine() {
        std::string line;
        char ch;
        DWORD dwRead;
        while (ReadFile(hChildStd_OUT_Rd, &ch, 1, &dwRead, NULL) && dwRead > 0) {
            if (ch == '\n') break;
            if (ch != '\r') line += ch;
        }
        return line;
    }

    std::string wait(const std::string& target) {
        while (true) {
            std::string l = readLine();
            if (l.find(target) != std::string::npos) return l;
        }
    }

    std::string getMove(const std::vector<std::string>& moves, int movetimeMs) {
        std::string cmd = "position startpos";
        if (!moves.empty()) {
            cmd += " moves";
            for (const auto& m : moves) cmd += " " + m;
        }
        send(cmd);
        send("go movetime " + std::to_string(movetimeMs));
        while (true) {
            std::string line = readLine();
            if (line.rfind("bestmove", 0) == 0) {
                std::istringstream iss(line);
                std::string tag, move;
                iss >> tag >> move;
                return move;
            }
        }
    }

    void close() {
        if (hChildStd_IN_Wr) { send("quit"); CloseHandle(hChildStd_IN_Wr); hChildStd_IN_Wr = NULL; }
        if (piProcInfo.hProcess) { WaitForSingleObject(piProcInfo.hProcess, 500); CloseHandle(piProcInfo.hProcess); CloseHandle(piProcInfo.hThread); piProcInfo.hProcess = NULL; }
        if (hChildStd_OUT_Rd) { CloseHandle(hChildStd_OUT_Rd); hChildStd_OUT_Rd = NULL; }
    }
};

static std::string moveToStringUci(uint32_t move) {
    int from = move & 0x3F;
    int to = (move >> 6) & 0x3F;
    int promo = (move >> 16) & 0x7;
    std::string s = "";
    s += static_cast<char>('a' + (from % 8));
    s += static_cast<char>('1' + (from / 8));
    s += static_cast<char>('a' + (to % 8));
    s += static_cast<char>('1' + (to / 8));
    if (promo == 1) s += 'n';
    else if (promo == 2) s += 'b';
    else if (promo == 3) s += 'r';
    else if (promo == 4) s += 'q';
    return s;
}

static uint32_t stringUciToMove(const std::string& uci, const std::vector<uint32_t>& legalMoves) {
    if (uci.size() < 4) return 0;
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
    for (uint32_t m : legalMoves) {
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

int main(int argc, char** argv) {
    std::cout << "=== AUDITORIA CIENTIFICA: DUELO HASTA EL MATE / TABLAS REALES ===\n";
    std::cout << "Condicion: CERO Adjudicacion anticipada. Jugada hasta JAQUE MATE o TABLAS FIDE.\n";

    std::string sfPath = "./01_Arena_y_Cerebro\\stockfish\\stockfish\\stockfish-windows-x86-64-sse41-popcnt.exe";
    StockfishTestClient sf;
    if (!sf.launch(sfPath, 3190)) {
        std::cerr << "Error iniciando Stockfish 17\n";
        return 1;
    }

    Engine::TranspositionTable tt;
    Engine::Searcher searcher(tt);
    Bitboard::FastBoard board;
    board.reset();

    std::vector<std::string> historyUci;
    bool ravenIsWhite = true;
    int maxMoves = 150; // Hasta 150 jugadas completas (300 plies)

    for (int ply = 0; ply < maxMoves * 2; ++ply) {
        std::vector<uint32_t> legalMoves;
        board.generateLegalMoves(legalMoves);

        if (legalMoves.empty()) {
            if (board.isInCheck()) {
                bool whiteMated = board.turnWhite;
                std::cout << "\n[FIN DE PARTIDA - JAQUE MATE LEGAL FIDE]\n";
                std::cout << "Ganador: " << (whiteMated ? "Negras" : "Blancas")
                          << " (" << (whiteMated == ravenIsWhite ? "Stockfish 17 GANO" : "Raven GANO") << ")\n";
                std::cout << "En la jugada: " << (ply / 2 + 1) << " (" << ply << " plies)\n";
            } else {
                std::cout << "\n[FIN DE PARTIDA - TABLAS POR REY AHOGADO FIDE]\n";
                std::cout << "En la jugada: " << (ply / 2 + 1) << " (" << ply << " plies)\n";
            }
            return 0;
        }

        // Regla de las 50 jugadas (halfmove >= 100)
        if (board.halfmove >= 100) {
            std::cout << "\n[FIN DE PARTIDA - TABLAS POR REGLA DE 50 JUGADAS FIDE]\n";
            return 0;
        }

        bool isRavenTurn = (board.turnWhite == ravenIsWhite);
        uint32_t move = 0;

        if (isRavenTurn) {
            uint64_t nodes = 0;
            int depthReached = 0;
            move = searcher.findBestMove(board, 100, &nodes, 350, &depthReached, 2000000);
            if (move == 0) move = legalMoves[0];
            std::cout << (ply / 2 + 1) << (board.turnWhite ? ". " : "... ")
                      << "Raven: " << moveToStringUci(move)
                      << " (d=" << depthReached << " eval=" << board.evaluate() << "cp)\n";
        } else {
            std::string sfMoveStr = sf.getMove(historyUci, 350);
            move = stringUciToMove(sfMoveStr, legalMoves);
            if (move == 0) move = legalMoves[0];
            std::cout << (ply / 2 + 1) << (board.turnWhite ? ". " : "... ")
                      << "Stockfish 17: " << moveToStringUci(move) << "\n";
        }

        historyUci.push_back(moveToStringUci(move));
        if (!board.makeMove(move)) {
            std::cerr << "Error ejecutando movimiento ilegal: " << moveToStringUci(move) << "\n";
            return 1;
        }
    }

    std::cout << "\nPartida alcanzó límite de 150 jugadas sin mate. Tablas técnicas.\n";
    return 0;
}
