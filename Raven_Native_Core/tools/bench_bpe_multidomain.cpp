// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN INTELLIGENCE CORE
// Module: bench_bpe_multidomain.cpp
// Specification: Benchmark de Silicio C++26 para Tokenizador BPE 65k Multidominio
// Watermark: 0x4E495256454E
// Author: Nirven Node Labs / Raven Titan / Antigravity
// ============================================================================

#include <iostream>
#include <chrono>
#include <vector>
#include <string>
#include "raven_bpe_tokenizer.hpp"

struct TestCase {
    std::string domain;
    std::string text;
};

int main() {
    std::cout << "===============================================================================\n";
    std::cout << " BENCHMARK DE SILICIO: TOKENIZADOR SOBERANO RAVEN BPE 65K (AVX2 / C++26)\n";
    std::cout << " Evaluacion de Compresion Real, Velocidad (tokens/s) y Reversibilidad Exacta\n";
    std::cout << "===============================================================================\n\n";

    Raven::Tokenizer::RavenBpeTokenizer tok;
    bool ok = tok.load_binary("./01_Arena_y_Cerebro/raven_vocab_65k.bin");
    if (!ok) {
        std::cerr << "[-] Error cargando raven_vocab_65k.bin\n";
        return 1;
    }

    std::cout << "[+] Vocabulario cargado en RAM: " << tok.vocab_size() << " hypertokens\n\n";

    std::vector<TestCase> testCases = {
        {"WEB3_SMART_CONTRACT",
         "pragma solidity contract function uint256 address external public nonReentrant SafeERC20 safeTransfer abi.encode keccak256 msg.sender msg.value tx.origin assembly SSTORE SLOAD"},

        {"FARMACOLOGIA_Y_CLINICA",
         "PACIENTE CON J18.9 TRATADO CON CEFTRIAXONA PARACETAMOL NORADRENALINA MIDAZOLAM FENTANILO GLUCONATO DE CALCIO BICARBONATO DE SODIO CRITERIO_AEP_INGRESO"},

        {"TRAUMA_ATLS_Y_HEMODINAMICA",
         "ATLS_CLASE_IV RESUCITACION_CONTROL_DANOS TRANSFUSION_MASIVA_1_1_1 ACIDO_TRANEXAMICO_1G PAM_OBJETIVO_65 GASTO_CARDIACO FILTRADO_GLOMERULAR ANION_GAP_ELEVADO HENDERSON_HASSELBALCH"},

        {"LOGICA_CAUSAL_PEARL",
         "do_operator backdoor_criterion frontdoor_criterion d_separation structural_causal_model counterfactual_query simpsons_paradox_resolved causal_inference_engine"},

        {"AJEDREZ_Y_SILICIO_AVX2",
         "FastBoard Bitboard SovereignDualNNUE HalfKAv2 LazySMP TranspositionTable ZobristHash Stockfish17 ELO_3060 Tablas_FIDE SIMD_AVX2 Zero_Alloc Lock_Free_CAS"}
    };

    size_t totalBytesIn = 0;
    size_t totalBytesOut = 0;
    size_t totalTokens = 0;
    double totalTimeMicros = 0.0;

    for (const auto& tc : testCases) {
        auto t0 = std::chrono::high_resolution_clock::now();
        auto tokens = tok.encode(tc.text, true);
        auto t1 = std::chrono::high_resolution_clock::now();
        double micros = std::chrono::duration<double, std::micro>(t1 - t0).count();

        std::string decoded = tok.decode(tokens);
        bool match = (decoded == tc.text);

        size_t bytesIn = tc.text.length();
        size_t bytesOut = tokens.size() * sizeof(uint16_t);
        float ratio = static_cast<float>(bytesIn) / static_cast<float>(bytesOut);

        totalBytesIn += bytesIn;
        totalBytesOut += bytesOut;
        totalTokens += tokens.size();
        totalTimeMicros += micros;

        std::cout << "-------------------------------------------------------------------------------\n";
        std::cout << " Dominio:        " << tc.domain << "\n";
        std::cout << " Texto Original: \"" << tc.text.substr(0, 60) << "...\" (" << bytesIn << " bytes)\n";
        std::cout << " Hypertokens:    " << tokens.size() << " tokens (" << bytesOut << " bytes)\n";
        std::cout << " Compresion:     " << ratio << "x (" << (1.0f - 1.0f/ratio)*100.0f << "% ahorro)\n";
        std::cout << " Latencia:       " << micros << " us\n";
        std::cout << " Reversibilidad: " << (match ? "[OK] 100% LOSSLESS EXACTO" : "[FAIL] CORRUPCION") << "\n";
    }

    std::cout << "\n===============================================================================\n";
    std::cout << " RESUMEN GLOBAL EN SILICIO\n";
    std::cout << " Bytes Originales Totales: " << totalBytesIn << " bytes\n";
    std::cout << " Bytes BPE 65k Totales:    " << totalBytesOut << " bytes (" << totalTokens << " uint16_t)\n";
    std::cout << " Compresion Global Media:  " << static_cast<float>(totalBytesIn) / static_cast<float>(totalBytesOut) << "x\n";
    std::cout << " Rendimiento Throughput:   " << (totalTokens / (totalTimeMicros * 1e-6)) / 1e6 << " Millones de tokens/segundo\n";
    std::cout << "===============================================================================\n";

    return 0;
}
