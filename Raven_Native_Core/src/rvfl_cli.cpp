// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Module: rvfl_cli.cpp (Raven Verified Formal Lean v2.13 - Strict RLVR Oracle)
// Specification: Native C++20 Executable for RLVR Target Witness Verification
// Security Invariants:
//   1. Mandatory `--goal <thm_name> "<expected_prop>"` and exactly 1 input file:
//      - Missing `--goal` -> exit code 1 (blocks trivial `theorem t : True := True.intro`).
//      - Missing input file (`rvfl.exe --goal name "True"`) -> exit code 1.
//      - Multiple input files or unknown flags -> exit code 1.
//   2. `verifyRLVRTarget` executes on a dedicated 8 MB stack OS thread, parses
//      `<expected_prop>` in an isolated sealed prelude environment (`goalEnv`),
//      enforces `<expected_prop> : Sort(0)` (`Prop`), elaborates the canonical AST
//      and SHA-256 fingerprint, verifies the candidate file with `allowAxioms = false`,
//      and requires an exact `theorem`/`lemma` matching `<thm_name>` and `<expected_prop>`.
// Architecture: Zero External Dependencies | 100% Deterministic Fail-Closed TCB
// Autor Principal & Creador: NirvenLabs
// Co-Disenado por: Nirven Node Labs + Raven Titan + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#include "lean/LeanRavenKernel.hpp"
#include "lean/LeanRavenParser.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <iomanip>
#include <vector>

using namespace Raven::Core::Lean;

static void printBanner() {
    std::cout << "============================================================================\n";
    std::cout << "  RVFL v2.13 — RAVEN VERIFIED FORMAL LEAN (Strict RLVR Witness Oracle)\n";
    std::cout << "  CoC + Impredicative Prop + Sealed Prelude | Pure C++20 | Zero Dependencies\n";
    std::cout << "============================================================================\n";
}

static void printUsage() {
    std::cerr << "\nUso obligatorio (Oraculo RLVR Fail-Closed):\n";
    std::cerr << "  rvfl.exe <candidato.lean> --goal <nombre_teorema> \"<proposicion_esperada>\"\n";
}

static bool verifyGoalFile(const std::string& path,
                           const std::string& goalName,
                           const std::string& goalProp,
                           bool printLogs = true) {
    if (path.empty() || goalName.empty() || goalProp.empty()) {
        std::cerr << "[RVFL ERROR] Archivo, nombre de teorema objetivo y proposicion son obligatorios.\n";
        return false;
    }

    std::ifstream in(path, std::ios::in | std::ios::binary);
    if (!in.is_open()) {
        std::cerr << "[RVFL ERROR] No se pudo abrir el archivo: " << path << "\n";
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string src = ss.str();

    auto t0 = std::chrono::high_resolution_clock::now();
    try {
        RLVRVerificationResult res = LeanParser::verifyRLVRTarget(src, goalName, goalProp, printLogs);
        auto t1 = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

        std::cout << "\n[RLVR TARGET FILE] " << path << "\n";
        std::cout << "----------------------------------------------------------------------------\n";
        if (printLogs) {
            for (const auto& logLine : res.stats.logs) {
                std::cout << "  " << logLine << "\n";
            }
            std::cout << "----------------------------------------------------------------------------\n";
        }
        std::cout << "  [OK] Teorema Objetivo    : " << goalName << "\n";
        std::cout << "  [OK] Meta Texto Original : " << goalProp << "\n";
        std::cout << "  [OK] Meta Elaborada AST  : " << res.elaboratedGoalProp << "\n";
        std::cout << "  [OK] Hash SHA-256 Meta   : 0x" << res.elaboratedGoalHash << "\n";
        std::cout << "  [OK] Pasos de Reduccion  : " << res.globalStepsUsed << " pasos globales\n";
        std::cout << "  [OK] Pila Dedicada       : 8 MB OS Thread (STACK_SIZE_RESERVATION)\n";
        std::cout << "  [OK] Axiomas Externos    : " << res.stats.axiomsAdded << " (BLOQUEADOS: Entorno Sellado)\n";
        std::cout << "  [OK] Definiciones (def)  : " << res.stats.defsVerified << "\n";
        std::cout << "  [OK] Teoremas (Q.E.D.)   : " << res.stats.theoremsVerified << "\n";
        std::cout << std::fixed << std::setprecision(3);
        std::cout << "  [OK] Tiempo de Silicio   : " << ms << " ms\n";
        std::cout << "  [VEREDICTO]              : 100% FORMALLY VERIFIED (RLVR TARGET WITNESS MATCHED, REWARD = 1.0)\n";
        return true;
    } catch (const std::exception& ex) {
        std::cerr << "\n[RVFL TYPECHECK REJECTED] Archivo: " << path << "\n";
        std::cerr << "  Motivo: " << ex.what() << "\n";
        return false;
    }
}

int main(int argc, char** argv) {
    printBanner();

    if (argc < 2) {
        std::cerr << "[RVFL ERROR] No se proporcionaron argumentos.\n";
        printUsage();
        return 1;
    }

    bool hasGoal = false;
    std::string goalName;
    std::string goalProp;
    std::vector<std::string> files;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--goal") {
            if (hasGoal) {
                std::cerr << "[RVFL ERROR] El flag --goal fue especificado mas de una vez.\n";
                printUsage();
                return 1;
            }
            if (i + 2 >= argc) {
                std::cerr << "[RVFL ERROR] El flag --goal requiere exactamente 2 argumentos: <nombre_teorema> \"<proposicion_esperada>\".\n";
                printUsage();
                return 1;
            }
            hasGoal = true;
            goalName = argv[++i];
            goalProp = argv[++i];
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "[RVFL ERROR] Flag no reconocido o deshabilitado en el oraculo RLVR: " << arg << "\n";
            printUsage();
            return 1;
        } else {
            files.push_back(arg);
        }
    }

    if (!hasGoal || goalName.empty() || goalProp.empty()) {
        std::cerr << "[RVFL ERROR] El oraculo RLVR exige obligatoriamente --goal <nombre_teorema> \"<proposicion_esperada>\".\n";
        printUsage();
        return 1;
    }

    if (files.size() != 1) {
        std::cerr << "[RVFL ERROR] Se requiere exactamente 1 archivo .lean candidato (recibidos: "
                  << files.size() << ").\n";
        printUsage();
        return 1;
    }

    bool ok = verifyGoalFile(files[0], goalName, goalProp, true);
    return ok ? 0 : 1;
}
