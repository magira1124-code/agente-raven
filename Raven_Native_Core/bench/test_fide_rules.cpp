#include <iostream>
#include <cassert>
#include <vector>
#include "bitboard/FastBoard.hpp"

using namespace Raven::Core::Bitboard;

void test_rejects_friendly_overlap() {
    FastBoard b;
    // Intentar mover pieza sobre pieza aliada: a1 (0, torre blanca) a b1 (1, caballo blanco)
    uint32_t illegal = FastBoard::encodeMove(0, 1, 0);
    assert(b.makeMove(illegal) == false);
    std::cout << "[PASS] test_rejects_friendly_overlap\n";
}

void test_white_kingside_castle() {
    FastBoard b;
    // Secuencia para liberar camino al enroque blanco (e2e4, e7e5, g1f3, b8c6, f1c4, g8f6)
    // 1. e2e4: 12 -> 28
    assert(b.makeMove(FastBoard::encodeMove(12, 28, 0)));
    // 1... e7e5: 52 -> 36
    assert(b.makeMove(FastBoard::encodeMove(52, 36, 0)));
    // 2. g1f3: 6 -> 21
    assert(b.makeMove(FastBoard::encodeMove(6, 21, 0)));
    // 2... b8c6: 57 -> 42
    assert(b.makeMove(FastBoard::encodeMove(57, 42, 0)));
    // 3. f1c4: 5 -> 26
    assert(b.makeMove(FastBoard::encodeMove(5, 26, 0)));
    // 3... g8f6: 62 -> 45
    assert(b.makeMove(FastBoard::encodeMove(62, 45, 0)));

    std::vector<uint32_t> legal;
    b.generateLegalMoves(legal);

    // Enroque blanco: e1 (4) -> g1 (6)
    uint32_t castleMove = FastBoard::encodeMove(4, 6, 0);
    bool found = false;
    for (uint32_t m : legal) {
        if ((m & 0x3F) == 4 && ((m >> 6) & 0x3F) == 6) {
            found = true;
            break;
        }
    }
    assert(found && "Enroque corto blanco no encontrado en jugadas legales");
    assert(b.makeMove(castleMove));

    // Rey blanco en g1 (6) y Torre blanca en f1 (5)
    assert(b.pieces[W_KING] & (1ULL << 6));
    assert(b.pieces[W_ROOK] & (1ULL << 5));
    // Derechos de enroque de blancas eliminados
    assert((b.castling & 0x3) == 0);

    std::cout << "[PASS] test_white_kingside_castle\n";
}

void test_en_passant_capture() {
    FastBoard b;
    // 1. e2e4 (12->28)
    assert(b.makeMove(FastBoard::encodeMove(12, 28, 0)));
    // 1... a7a6 (48->40)
    assert(b.makeMove(FastBoard::encodeMove(48, 40, 0)));
    // 2. e4e5 (28->36)
    assert(b.makeMove(FastBoard::encodeMove(28, 36, 0)));
    // 2... d7d5 (51->35) - Peón negro avanza dos casillas
    assert(b.makeMove(FastBoard::encodeMove(51, 35, 0)));

    // Casilla ep debe ser d6 (43)
    assert(b.epSquare == 43);

    std::vector<uint32_t> legal;
    b.generateLegalMoves(legal);

    // Captura al paso: e5 (36) -> d6 (43)
    bool epFound = false;
    for (uint32_t m : legal) {
        if ((m & 0x3F) == 36 && ((m >> 6) & 0x3F) == 43) {
            epFound = true;
            break;
        }
    }
    assert(epFound && "Captura En Passant e5xd6 no encontrada en jugadas legales");

    uint32_t epMove = FastBoard::encodeMove(36, 43, 0);
    assert(b.makeMove(epMove));

    // El peón blanco está en d6 (43)
    assert(b.pieces[W_PAWN] & (1ULL << 43));
    // El peón negro en d5 (35) fue eliminado al paso
    assert(!(b.pieces[B_PAWN] & (1ULL << 35)));

    std::cout << "[PASS] test_en_passant_capture\n";
}

void test_pawn_promotion() {
    FastBoard b;
    for (int p = 0; p < 12; ++p) b.pieces[p] = 0;
    b.pieces[W_KING] = (1ULL << 4);  // e1
    b.pieces[B_KING] = (1ULL << 63); // h8
    b.pieces[W_PAWN] = (1ULL << 52); // e7
    b.pieces[B_ROOK] = (1ULL << 59); // d8
    b.turnWhite = true;
    b.updateOccupancies();

    std::vector<uint32_t> legal;
    b.generateLegalMoves(legal);

    bool wAdvQ = false, wAdvN = false, wAdvR = false, wAdvB = false;
    bool wCapQ = false, wCapN = false, wCapR = false, wCapB = false;

    for (uint32_t m : legal) {
        int from = m & 0x3F;
        int to = (m >> 6) & 0x3F;
        int promo = (m >> 16) & 0x7;
        if (from == 52 && to == 60) {
            if (promo == 4) wAdvQ = true;
            if (promo == 1) wAdvN = true;
            if (promo == 3) wAdvR = true;
            if (promo == 2) wAdvB = true;
        }
        if (from == 52 && to == 59) {
            if (promo == 4) wCapQ = true;
            if (promo == 1) wCapN = true;
            if (promo == 3) wCapR = true;
            if (promo == 2) wCapB = true;
        }
    }

    assert(wAdvQ && wAdvN && wAdvR && wAdvB && "Las 4 promociones FIDE por avance deben existir");
    assert(wCapQ && wCapN && wCapR && wCapB && "Las 4 promociones FIDE por captura deben existir");

    FastBoard copyAdv = b;
    uint32_t moveAdvQ = FastBoard::encodeMove(52, 60, 0, 4);
    assert(copyAdv.makeMove(moveAdvQ));
    assert(copyAdv.pieces[W_QUEEN] & (1ULL << 60));
    assert(!(copyAdv.pieces[W_PAWN] & (1ULL << 52)));

    FastBoard copyCap = b;
    uint32_t moveCapQ = FastBoard::encodeMove(52, 59, B_ROOK, 4);
    assert(copyCap.makeMove(moveCapQ));
    assert(copyCap.pieces[W_QUEEN] & (1ULL << 59));
    assert(!(copyCap.pieces[B_ROOK] & (1ULL << 59)));
    assert(!(copyCap.pieces[W_PAWN] & (1ULL << 52)));

    FastBoard bBlack;
    for (int p = 0; p < 12; ++p) bBlack.pieces[p] = 0;
    bBlack.pieces[W_KING] = (1ULL << 63);
    bBlack.pieces[B_KING] = (1ULL << 4);
    bBlack.pieces[B_PAWN] = (1ULL << 11); // d2 (11)
    bBlack.pieces[W_ROOK] = (1ULL << 2);  // c1 (2)
    bBlack.turnWhite = false;
    bBlack.updateOccupancies();

    std::vector<uint32_t> legalBlack;
    bBlack.generateLegalMoves(legalBlack);

    bool bAdvQ = false, bAdvN = false, bAdvR = false, bAdvB = false;
    bool bCapQ = false, bCapN = false, bCapR = false, bCapB = false;

    for (uint32_t m : legalBlack) {
        int from = m & 0x3F;
        int to = (m >> 6) & 0x3F;
        int promo = (m >> 16) & 0x7;
        if (from == 11 && to == 3) {
            if (promo == 4) bAdvQ = true;
            if (promo == 1) bAdvN = true;
            if (promo == 3) bAdvR = true;
            if (promo == 2) bAdvB = true;
        }
        if (from == 11 && to == 2) {
            if (promo == 4) bCapQ = true;
            if (promo == 1) bCapN = true;
            if (promo == 3) bCapR = true;
            if (promo == 2) bCapB = true;
        }
    }

    assert(bAdvQ && bAdvN && bAdvR && bAdvB && "Las 4 promociones FIDE negras por avance deben existir");
    assert(bCapQ && bCapN && bCapR && bCapB && "Las 4 promociones FIDE negras por captura deben existir");

    FastBoard copyBAdv = bBlack;
    uint32_t moveBAdvQ = FastBoard::encodeMove(11, 3, 0, 4);
    assert(copyBAdv.makeMove(moveBAdvQ));
    assert(copyBAdv.pieces[B_QUEEN] & (1ULL << 3));
    assert(!(copyBAdv.pieces[B_PAWN] & (1ULL << 11)));

    std::cout << "[PASS] test_pawn_promotion (FIDE White & Black, Push & Capture)\n";
}

void test_insufficient_material() {
    // 1. Posición inicial: suficiente material (peones y piezas mayores presentes)
    FastBoard bInit;
    assert(!bInit.hasInsufficientMaterial());

    // 2. K vs K (Rey contra Rey): Material Insuficiente FIDE
    FastBoard bKvK;
    for (int p = 0; p < 12; ++p) bKvK.pieces[p] = 0;
    bKvK.pieces[W_KING] = (1ULL << 4);  // e1
    bKvK.pieces[B_KING] = (1ULL << 60); // e8
    bKvK.updateOccupancies();
    assert(bKvK.hasInsufficientMaterial() && "K vs K debe ser material insuficiente");

    // 3. KB vs K: Material Insuficiente FIDE
    FastBoard bKBvK = bKvK;
    bKBvK.pieces[W_BISHOP] = (1ULL << 2); // c1
    bKBvK.updateOccupancies();
    assert(bKBvK.hasInsufficientMaterial() && "KB vs K debe ser material insuficiente");

    // 4. KN vs K: Material Insuficiente FIDE
    FastBoard bKNvK = bKvK;
    bKNvK.pieces[W_KNIGHT] = (1ULL << 1); // b1
    bKNvK.updateOccupancies();
    assert(bKNvK.hasInsufficientMaterial() && "KN vs K debe ser material insuficiente");

    // 5. KB vs KB en casillas del MISMO color (ambos en casillas claras o ambos oscuras)
    FastBoard bKBvKB_Same = bKvK;
    bKBvKB_Same.pieces[W_BISHOP] = (1ULL << 2);  // c1: (0 + 2)%2 = 0
    bKBvKB_Same.pieces[B_BISHOP] = (1ULL << 58); // c8: (7 + 2)%2 = 1 (opuesto)
    // Ajustar para que sean del MISMO color:
    // c1 (0,2)=2 (par). f8 (7,5)=12 (par). Ambos son del mismo color!
    bKBvKB_Same.pieces[B_BISHOP] = (1ULL << 61); // f8: 61/8=7, 61%8=5 -> 7+5=12 -> par
    bKBvKB_Same.updateOccupancies();
    assert(bKBvKB_Same.hasInsufficientMaterial() && "KB vs KB en mismo color de casilla debe ser material insuficiente");

    // 6. Peón solitario (KP vs K): NO es insuficiente (puede coronar)
    FastBoard bKPvK = bKvK;
    bKPvK.pieces[W_PAWN] = (1ULL << 12); // e2
    bKPvK.updateOccupancies();
    assert(!bKPvK.hasInsufficientMaterial() && "KP vs K no es insuficiente");

    // 7. Torre solitaria (KR vs K): NO es insuficiente (puede dar mate)
    FastBoard bKRvK = bKvK;
    bKRvK.pieces[W_ROOK] = (1ULL << 0); // a1
    bKRvK.updateOccupancies();
    assert(!bKRvK.hasInsufficientMaterial() && "KR vs K no es insuficiente");

    std::cout << "[PASS] test_insufficient_material (FIDE Art. 1.3/5.2.2 Dead Positions)\n";
}

int main() {
    std::cout << "=== Raven Native Core C++20: FIDE Rules Test Suite ===\n";
    test_rejects_friendly_overlap();
    test_white_kingside_castle();
    test_en_passant_capture();
    test_pawn_promotion();
    test_insufficient_material();
    std::cout << ">>> TODOS LOS TESTS DE PARIDAD FIDE EN C++20 APROBADOS CON ÉXITO <<<\n";
    return 0;
}
