// ============================================================================
// RAVEN SOVEREIGN RLVR ORACLE SUITE — 4 CANONICAL VAULT INVARIANTS
// Specifications:
//   1. vault.split7030.preserve    : dist + res == gross (centavo entero)
//   2. vault.rofr.window           : elapsed >= 172800 => PublicPool
//   3. vault.tokens.max_supply     : total_minted <= 500 (sin inflación fantasma)
//   4. vault.physiology.pam_bounds : pam = dbp + (sbp - dbp) / 3, shock < 65 mmHg
// ============================================================================

#include <iostream>
#include <cstdint>
#include <cassert>
#include <cmath>

namespace Raven::Vault {

// --- 1. SPLIT 70/30 ---
inline uint64_t split_dist(uint64_t gross) noexcept { return (gross * 70) / 100; }
inline uint64_t split_res(uint64_t gross) noexcept { return gross - split_dist(gross); }

// --- 2. ROFR 48H WINDOW ---
constexpr uint64_t ROFR_WINDOW_SEC = 172800; // 48 horas
enum class ListingPool : uint8_t { PrivateROFR = 0, PublicPool = 1 };

inline ListingPool eval_rofr(uint64_t elapsed_sec) noexcept {
    return (elapsed_sec >= ROFR_WINDOW_SEC) ? ListingPool::PublicPool : ListingPool::PrivateROFR;
}

// --- 3. MAX SUPPLY 500 ---
constexpr uint64_t MAX_SUPPLY = 500;
struct TokenLedger {
    uint64_t minted{0};

    bool mint(uint64_t amount) noexcept {
        if (minted + amount > MAX_SUPPLY) return false; // Veto estricto
        minted += amount;
        return true;
    }
};

// --- 4. PAM BOUNDS & SHOCK ---
struct Vitals {
    double sbp; // Sistólica
    double dbp; // Diastólica
};

inline double compute_pam(Vitals v) noexcept {
    if (v.sbp < v.dbp) return 0.0; // Invariante fisiológica: sistólica >= diastólica
    return v.dbp + (v.sbp - v.dbp) / 3.0;
}

inline bool is_shock(double pam) noexcept {
    return (pam > 0.0 && pam < 65.0);
}

} // namespace Raven::Vault

int main() {
    using namespace Raven::Vault;
    std::cout << "==================================================================" << std::endl;
    std::cout << "  RAVEN SOVEREIGN RLVR ORACLE: 4 INVARIANTES CANÓNICOS DEL VAULT" << std::endl;
    std::cout << "==================================================================" << std::endl;

    // --- PRUEBA 1: Split 70/30 en Centavos Enteros ---
    for (uint64_t g = 0; g < 1000000; ++g) {
        uint64_t d = split_dist(g);
        uint64_t r = split_res(g);
        assert(d + r == g);
        assert(d <= g);
        assert(r <= g);
    }
    // Casos de borde
    assert(split_dist(0) == 0 && split_res(0) == 0);
    assert(split_dist(1) == 0 && split_res(1) == 1);
    assert(split_dist(100) == 70 && split_res(100) == 30);
    std::cout << "[PASS 1/4] Invariante vault.split7030.preserve validada en 1,000,000 centavos." << std::endl;

    // --- PRUEBA 2: Ventana ROFR 48h (172,800 s) ---
    assert(eval_rofr(0) == ListingPool::PrivateROFR);
    assert(eval_rofr(172799) == ListingPool::PrivateROFR);
    assert(eval_rofr(172800) == ListingPool::PublicPool);
    assert(eval_rofr(172801) == ListingPool::PublicPool);
    assert(eval_rofr(UINT64_MAX) == ListingPool::PublicPool);
    std::cout << "[PASS 2/4] Invariante vault.rofr.window validada en frontera exacta de 48h." << std::endl;

    // --- PRUEBA 3: Max Supply Estricto (500 tokens) ---
    TokenLedger ledger;
    assert(ledger.mint(250) == true);
    assert(ledger.mint(250) == true);
    assert(ledger.mint(1) == false); // Debe rechazar: excede 500
    assert(ledger.mint(1000) == false);
    assert(ledger.minted == 500);
    std::cout << "[PASS 3/4] Invariante vault.tokens.max_supply validada: tope inmutable = 500." << std::endl;

    // --- PRUEBA 4: Fisiología PAM y Shock ---
    // Caso normal (120/80)
    double pam_norm = compute_pam({120.0, 80.0});
    assert(std::abs(pam_norm - 93.3333) < 0.01);
    assert(is_shock(pam_norm) == false);

    // Caso shock hipovolémico grave (70/40)
    double pam_shock = compute_pam({70.0, 40.0}); // 40 + 30/3 = 50 mmHg
    assert(std::abs(pam_shock - 50.0) < 0.01);
    assert(is_shock(pam_shock) == true);

    // Caso de borde: sbp < dbp debe anularse
    assert(compute_pam({50.0, 80.0}) == 0.0);
    std::cout << "[PASS 4/4] Invariante vault.physiology.pam_bounds validada (PAM 120/80=93.3, 70/40=50.0)." << std::endl;

    std::cout << "==================================================================" << std::endl;
    std::cout << "✅ RECOMPENSA RLVR: 1.0 (4/4 INVARIANTES CANÓNICOS APROBADOS AL 100%)" << std::endl;
    std::cout << "==================================================================" << std::endl;

    return 0; // PASS = Exit Code 0 -> Reward 1.0
}
