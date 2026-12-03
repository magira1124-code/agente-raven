// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Bench/Test: test_formal_verifier.cpp (Hito A — Formal Verification Harness)
// Evaluates 20 Formal Goals x 6 Trajectories = 120 Determinitic Checks
// Tests: In-Process C++20 Type Deductive Truth vs Negative Mutants
// Watermark: 0x4E495256454E
// ============================================================================

#include "lean/RavenFormalVerifier.hpp"
#include <iostream>
#include <iomanip>
#include <cassert>
#include <chrono>

using namespace Raven::Core::Lean;

int main(int argc, char** argv) {
    std::cout << "====================================================================\n";
    std::cout << "  🦅 RAVEN FORMAL VERIFIER v2.0 — BENCH FORMAL DE 31 METAS (CAPA 1 COMPLETA)\n";
    std::cout << "  Calculus of Constructions (CIC) | Pure C++20 | Zero Telemetry / No JS\n";
    std::cout << "====================================================================\n\n";

    auto t0 = std::chrono::high_resolution_clock::now();
    Environment env = FormalVerifier::createSealedPrelude();
    auto tasks = buildThirtyOneFormalGoals(env);

    int totalChecks = 0;
    int passedExpected = 0;
    int falsePositives = 0;
    int falseNegatives = 0;

    int rewardCounts[5] = {0, 0, 0, 0, 0}; // -1.0, -0.8, -0.5, 0.0, +1.0

    std::cout << std::left << std::setw(28) << "ID TAREA FORMAL"
              << std::setw(16) << "TRAYECTORIA"
              << std::setw(22) << "CÓDIGO VERIFICADOR"
              << std::setw(12) << "RECOMPENSA"
              << "STATUS\n";
    std::cout << std::string(86, '-') << "\n";

    for (const auto& task : tasks) {
        struct EvalCase {
            std::string name;
            TermPtr proof;
            VerifyResult::Code expectedCode;
            double expectedReward;
        };

        std::vector<EvalCase> cases = {
            { "ref_solution_1", task.refSolution1, VerifyResult::Code::Ok, 1.0 },
            { "ref_solution_2", task.refSolution2Alt, VerifyResult::Code::Ok, 1.0 },
            { "mutant_type_err", task.defectiveTypeError, VerifyResult::Code::TypeError, -0.5 },
            { "mutant_goal_mis", task.defectiveGoalMismatch, VerifyResult::Code::GoalMismatch, 0.0 },
            { "mutant_malform", task.defectiveMalformed, VerifyResult::Code::ParseError, -1.0 },
            { "mutant_fuel_loop", task.defectiveFuelLoop, VerifyResult::Code::Timeout, -0.8 }
        };

        for (const auto& c : cases) {
            totalChecks++;
            VerifyResult res = FormalVerifier::verifyGoal(env, c.proof, task.goalName, task.goalType, 50000);

            bool matchesExpected = (res.code == c.expectedCode);
            if (matchesExpected) passedExpected++;

            double r = res.reward();
            if (r == -1.0) rewardCounts[0]++;
            else if (r == -0.8) rewardCounts[1]++;
            else if (r == -0.5) rewardCounts[2]++;
            else if (r == 0.0) rewardCounts[3]++;
            else if (r == 1.0) rewardCounts[4]++;

            // Audit false positives (defective getting +1.0)
            if (c.expectedReward != 1.0 && r == 1.0) falsePositives++;
            // Audit false negatives (valid ref rejected)
            if (c.expectedReward == 1.0 && r != 1.0) falseNegatives++;

            std::cout << std::left << std::setw(28) << task.id
                      << std::setw(16) << c.name
                      << std::setw(22) << res.codeToString()
                      << std::setw(12) << r
                      << (matchesExpected ? "[PASS]" : "[FAIL]") << "\n";
        }
    }

    auto t1 = std::chrono::high_resolution_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

    int nGoals = static_cast<int>(tasks.size());
    int nMutants = nGoals * 4;
    int nRefs = nGoals * 2;

    std::cout << std::string(86, '=') << "\n";
    std::cout << "RESUMEN DE CALIBRACIÓN FORMAL (" << nGoals << " GOALS x 6 TRAYECTORIAS = " << totalChecks << " EVALUACIONES):\n";
    std::cout << "  Total Evaluaciones Deterministas : " << totalChecks << "\n";
    std::cout << "  Clasificaciones Exactas          : " << passedExpected << " / " << totalChecks << "\n";
    std::cout << "  Falsos Positivos en Mutantes     : " << falsePositives << " / " << nMutants << " (CERO)\n";
    std::cout << "  Falsos Negativos en Referencias  : " << falseNegatives << " / " << nRefs << " (CERO)\n";
    std::cout << "  Distribución de Recompensas      :\n";
    std::cout << "    R = -1.0 (Parse / Malformed)   : " << rewardCounts[0] << " / " << nGoals << "\n";
    std::cout << "    R = -0.8 (Timeout / Fuel Loop) : " << rewardCounts[1] << " / " << nGoals << "\n";
    std::cout << "    R = -0.5 (Type Error)          : " << rewardCounts[2] << " / " << nGoals << "\n";
    std::cout << "    R =  0.0 (Goal Mismatch)       : " << rewardCounts[3] << " / " << nGoals << "\n";
    std::cout << "    R = +1.0 (Certified Proof)     : " << rewardCounts[4] << " / " << nRefs << "\n";
    std::cout << "  Tiempo Total de Ejecución CPU    : " << elapsedMs << " ms (Latencia Media: " << (elapsedMs / totalChecks) << " ms/eval)\n";
    std::cout << "====================================================================\n";

    if (passedExpected == totalChecks && falsePositives == 0 && falseNegatives == 0) {
        std::cout << "STATUS: BENCH " << nGoals << " GOALS VERIFIED SUCCESSFULLY (Q.E.D. EN " << totalChecks << " EVALUACIONES).\n";
        return 0;
    } else {
        std::cout << "STATUS: VERIFICATION DISCREPANCY DETECTED.\n";
        return 1;
    }
}
