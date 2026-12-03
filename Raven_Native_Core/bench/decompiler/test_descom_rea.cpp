// ============================================================================
// RAVEN REA — SUITE DE PRUEBAS DE DESCOM REA (C++17..C++26)
// Verificación Integral del Descompilador Universal Soberano de Silicio
// ============================================================================

#include "../../include/decompiler/raven_rea_universal.hpp"
#include <iostream>
#include <cassert>
#include <string>

using namespace Raven::REA;
using namespace Raven::REA::Decompiler;

int main() {
    std::cout << "================================================================================\n";
    std::cout << "  DEScom REA — SUITE DE PRUEBAS DEL DESCOMPILADOR UNIVERSAL SOBERANO\n";
    std::cout << "================================================================================\n\n";

    int passed = 0;

    // Test 1: Descompilación x86_64 y Forma SSA
    {
        std::cout << "[Test 1] Descompilador x86_64 (Prólogo, Aritmética y Retorno)... ";
        const uint8_t code[] = {
            0x55,                         // push rbp
            0x48, 0x89, 0xE5,             // mov rbp, rsp
            0x48, 0x83, 0xEC, 0x20,       // sub rsp, 32
            0xB8, 0x2A, 0x00, 0x00, 0x00, // mov eax, 42
            0xBB, 0x08, 0x00, 0x00, 0x00, // mov ebx, 8
            0x01, 0xD8,                   // add eax, ebx (42 + 8 = 50)
            0xC3                          // ret
        };

        auto rep = DescomEngine::Decompile(code, sizeof(code), 0x00401000, "x86_64");
        assert(rep.ir_instructions_count >= 5);
        assert(rep.basic_blocks_count >= 1);
        assert(rep.decompiled_cpp.find("int32_t") != std::string::npos);
        assert(rep.decompiled_cpp.find("return") != std::string::npos);
        assert(rep.raven_refinement_prompt.find("\"instruction\"") != std::string::npos);
        std::cout << "PASS [OK]\n";
        passed++;
    }

    // Test 2: Descompilación MIPS R3000 (PlayStation 1 / Crash Bandicoot & Sony GTE)
    {
        std::cout << "[Test 2] Descompilador MIPS R3000 (Opcodes PSX, Memoria y Coprocesador 2 GTE)... ";
        // lui $at, 0x8001; ori $at, $at, 0x1000; addiu $v0, $at, 5; cop2 RTPS; jr $ra
        const uint32_t mips_raw[] = {
            0x3C018001, // lui $at, 0x8001
            0x34211000, // ori $at, $at, 0x1000
            0x24220005, // addiu $v0, $at, 5
            0x4A00001E, // COP2 RTPS (Sony GTE)
            0x03E00008  // jr $ra
        };

        auto rep = DescomEngine::Decompile(reinterpret_cast<const uint8_t*>(mips_raw), sizeof(mips_raw), 0x80010000, "MIPS");
        assert(rep.ir_instructions_count >= 4);
        assert(rep.decompiled_cpp.find("GTE_RTPS") != std::string::npos);
        assert(rep.decompiled_cpp.find("return") != std::string::npos);
        std::cout << "PASS [OK]\n";
        passed++;
    }

    // Test 3: Descompilación JVM Bytecode (Minecraft Java Edition Stack Machine)
    {
        std::cout << "[Test 3] Descompilador JVM (iconst, istore, iload, iadd, ireturn)... ";
        const uint8_t jvm_raw[] = {
            0x07,       // iconst_4
            0x36, 0x01, // istore 1
            0x08,       // iconst_5
            0x36, 0x02, // istore 2
            0x15, 0x01, // iload 1
            0x15, 0x02, // iload 2
            0x60,       // iadd
            0xAC        // ireturn
        };

        auto rep = DescomEngine::Decompile(jvm_raw, sizeof(jvm_raw), 0x00000001, "JVM");
        assert(rep.ir_instructions_count >= 6);
        assert(rep.decompiled_cpp.find("return") != std::string::npos);
        std::cout << "PASS [OK]\n";
        passed++;
    }

    // Test 4: Integración Directa con UniversalReaEngine::DecompileSection
    {
        std::cout << "[Test 4] Integración UniversalReaEngine sobre Fixture Crash Bandicoot... ";
        auto rep = UniversalReaEngine::DecompileSection("fixtures/crash_bandicoot_1.psx", 2048, 256);
        assert(rep.architecture == "PLAYSTATION_PSX");
        assert(rep.ir_instructions_count > 0);
        assert(!rep.decompiled_cpp.empty());
        std::cout << "PASS [OK]\n";
        passed++;
    }

    std::cout << "\n================================================================================\n";
    std::cout << "  RESULTADO DEScom REA: " << passed << "/4 PRUEBAS EXITOSAS (100% PASS)\n";
    std::cout << "================================================================================\n";

    return 0;
}
