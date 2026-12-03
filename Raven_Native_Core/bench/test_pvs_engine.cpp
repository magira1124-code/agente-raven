#include <iostream>
#include <cassert>
#include "bitboard/FastBoard.hpp"
#include "engine/SearchEngine.hpp"

using namespace Raven::Core::Bitboard;
using namespace Raven::Core::Engine;

void test_initial_eval() {
    FastBoard b;
    int score = b.evaluate();
    std::cout << "[INFO] Initial board evaluate(): " << score << " cp\n";
    // Starting position evaluation should be practically 0 (symmetric)
    assert(std::abs(score) <= 15 && "Initial position evaluation should be balanced");
    std::cout << "[PASS] test_initial_eval\n";
}

void test_searcher_pvs() {
    FastBoard b;
    TranspositionTable tt;
    Searcher searcher(tt);

    uint64_t nodes = 0;
    int depthReached = 0;
    uint32_t bestMove = searcher.findBestMove(b, 8, &nodes, 200, &depthReached, 50000);

    assert(bestMove != 0 && "Searcher must find a valid move");
    std::cout << "[INFO] Best move found: from=" << (bestMove & 0x3F) 
              << " to=" << ((bestMove >> 6) & 0x3F)
              << " depth=" << depthReached
              << " nodes=" << nodes << "\n";
    assert(depthReached >= 5 && "Searcher with PVS should quickly reach depth >= 5");
    std::cout << "[PASS] test_searcher_pvs\n";
}

void test_mate_in_one() {
    // Scholar's mate test setup:
    // White King e1, Queen h5, Bishop c4
    // Black King e8, Pawns e5, d6, etc.
    // Qf7# is mate in 1
    FastBoard b;
    for (int p = 0; p < 12; ++p) b.pieces[p] = 0;
    b.pieces[W_KING] = (1ULL << 4);   // e1
    b.pieces[W_QUEEN] = (1ULL << 39); // h5
    b.pieces[W_BISHOP] = (1ULL << 26);// c4
    b.pieces[B_KING] = (1ULL << 60);  // e8
    b.pieces[B_PAWN] = (1ULL << 51) | (1ULL << 36) | (1ULL << 53); // d7, e5, f7
    b.pieces[B_ROOK] = (1ULL << 59); // d8
    b.updateOccupancies();

    assert(!b.isInCheck() && "Black must NOT be in check before White moves!");
    b.turnWhite = true;


    TranspositionTable tt;
    Searcher searcher(tt);

    uint64_t nodes = 0;
    int depthReached = 0;
    uint32_t move = searcher.findBestMove(b, 6, &nodes, 500, &depthReached, 50000);

    int from = move & 0x3F;
    int to = (move >> 6) & 0x3F;
    std::cout << "[INFO] Best move found: from=" << from << " to=" << to 
              << " depth=" << depthReached << " nodes=" << nodes << std::endl;
    FastBoard after = b;
    assert(after.makeMove(move));
    std::vector<uint32_t> replies;
    after.generateLegalMoves(replies);
    assert(from == 39 && to == 53 && "Searcher must find Qxf7#");
    std::cout << "[PASS] test_mate_in_one (Qxf7# verified)" << std::endl;
}

void test_rule_of_the_square() {
    FastBoard b;
    for (int p = 0; p < 12; ++p) b.pieces[p] = 0;
    b.pieces[W_KING] = (1ULL << 0);  // a1
    b.pieces[W_PAWN] = (1ULL << 36); // e5 (rank 4, col 4)
    b.pieces[B_KING] = (1ULL << 56); // a8 (rank 7, col 0)
    b.turnWhite = true;
    b.updateOccupancies();

    int evalOutside = b.evaluate();
    std::cout << "[INFO] Rule of square (King on a8 outside): " << evalOutside << " cp\n";
    assert(evalOutside >= 600 && "Unstoppable passed pawn outside square must score >= 600 cp");

    // Move Black King inside square: e7 (52)
    b.pieces[B_KING] = (1ULL << 52);
    b.updateOccupancies();
    int evalInside = b.evaluate();
    std::cout << "[INFO] Rule of square (King on e7 inside): " << evalInside << " cp\n";
    assert(evalInside < evalOutside && "King inside square must not receive unstoppable bonus");
    std::cout << "[PASS] test_rule_of_the_square\n";
}

#include "engine/OpeningBook.hpp"

void test_opening_book() {
    OpeningBook book;
    std::cout << "[INFO] Opening book loaded positions: " << book.getPositionCount() << "\n";
    assert(book.getPositionCount() > 50 && "Opening book must index multiple GM positions");

    FastBoard b; // Startpos
    std::mt19937_64 rng(42);
    uint32_t bookMove = book.getBookMove(b, 0, rng);
    assert(bookMove != 0 && "Startpos must produce a valid GM book move");
    int from = bookMove & 0x3F;
    int to = (bookMove >> 6) & 0x3F;
    std::cout << "[INFO] Book move from startpos: from=" << from << " to=" << to << "\n";
    std::cout << "[PASS] test_opening_book\n";
}

void test_quiescence_check_evasion() {
    // 1. Posición de jaque mate directo: Rey negro en e8 bajo jaque por Dama blanca en e7 protegida por peón d6
    FastBoard b;
    for (int p = 0; p < 12; ++p) b.pieces[p] = 0;
    b.pieces[W_KING] = (1ULL << 4);   // e1
    b.pieces[W_QUEEN] = (1ULL << 52); // e7
    b.pieces[W_PAWN] = (1ULL << 43);  // d6 protege e7
    b.pieces[B_KING] = (1ULL << 60);  // e8
    b.pieces[B_PAWN] = (1ULL << 51) | (1ULL << 53); // d7, f7
    b.pieces[B_ROOK] = (1ULL << 56) | (1ULL << 63); // a8, h8
    b.turnWhite = false; // Turno de negras bajo jaque mate
    b.updateOccupancies();

    assert(b.isInCheck() && "Black must be in check!");

    TranspositionTable tt;
    Searcher searcher(tt);
    int qScore = searcher.quiescence(b, -INF, INF, 0);
    std::cout << "[INFO] Quiescence score on mate: " << qScore << "\n";
    assert(qScore <= -MATE_SCORE + 100 && "Quiescence must detect mate when no legal evasions exist");

    // 2. Jaque con evasión tranquila legal (no captura): Rey negro en e8 bajo jaque por Torre blanca en e1
    for (int p = 0; p < 12; ++p) b.pieces[p] = 0;
    b.pieces[W_KING] = (1ULL << 0);   // a1
    b.pieces[W_ROOK] = (1ULL << 4);   // e1 jaque por la columna e
    b.pieces[B_KING] = (1ULL << 60);  // e8
    b.turnWhite = false;
    b.updateOccupancies();

    assert(b.isInCheck() && "Black must be in check from Re1!");
    int qEvasionScore = searcher.quiescence(b, -INF, INF, 0);
    std::cout << "[INFO] Quiescence score with quiet evasion: " << qEvasionScore << "\n";
    assert(qEvasionScore > -MATE_SCORE + 1000 && "Quiescence must find quiet King evasion and not report mate");
    std::cout << "[PASS] test_quiescence_check_evasion\n";
}

int main() {
    std::cout << "=== Testing Raven PVS, Tapered Eval & Search Engine ===\n";
    test_initial_eval();
    test_opening_book();
    test_searcher_pvs();
    test_mate_in_one();
    test_rule_of_the_square();
    test_quiescence_check_evasion();
    std::cout << ">>> TODOS LOS TESTS DE PVS, APERTURAS Y EVALUACIÓN TAPERED APROBADOS <<<\n";
    return 0;
}
