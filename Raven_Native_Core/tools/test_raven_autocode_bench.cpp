#include "cortex/RavenAutocodeAgentC20.hpp"
#include <iostream>

int main() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path repo_root = fs::current_path(ec);
    if (!fs::exists(repo_root / "06_Data_Engine", ec) && fs::exists(repo_root / ".." / "06_Data_Engine", ec)) {
        repo_root = fs::weakly_canonical(repo_root / "..", ec);
    }
    const fs::path bin_path = repo_root / "06_Data_Engine" / "raven_generative_cortex.bin";

    Raven::Generative::RavenGenerativeEngine gen_engine;
    Raven::Hardware::AllocationPlan plan{};
    const bool loaded = gen_engine.load_governed(bin_path.string(), Raven::Hardware::ProblemTier::TIER_2_SYNTHESIS, &plan);
    std::cout << "RVLM_LOADED=" << (loaded ? "true" : "false")
              << " | NeuralAVX2=" << (gen_engine.neural_ready() ? "true" : "false")
              << " | Bin=" << bin_path.string() << "\n";
    if (!loaded) {
        std::cerr << "[FAIL] No se pudo cargar raven_generative_cortex.bin\n";
        return 1;
    }

    const auto bench = Raven::Autocode::run_autocode_benchmark_20(repo_root, gen_engine);
    std::cout << bench.dump(2) << "\n";
    const int64_t passed = bench.value_int("passed", 0);
    const int64_t total = bench.value_int("total", 0);
    const int64_t rb_fail = bench.value_int("rollback_failures", 1);
    const int64_t rlvr = bench.value_int("rlvr_distilled_count", 0);
    std::cout << "RESUMEN AUTOCODE BENCH: PASS=" << passed << "/" << total
              << " | ROLLBACK_FAILURES=" << rb_fail
              << " | RLVR_DISTILLED=" << rlvr << "\n";
    return (passed == total && rb_fail == 0 && rlvr > 0) ? 0 : 1;
}
