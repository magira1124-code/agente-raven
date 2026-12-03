// ============================================================================
// RAVEN SOVEREIGN RLVR ORACLE — C++20 DETERMINISTIC TEST RUNNER
// Task: vault.fsm.subscription_lifecycle
// Invariantes:
//   1. Transcurso de tiempo expira exactamente a RESTRICTED.
//   2. Cero tiempo fantasma (no underflow ni rem > 0 en RESTRICTED).
//   3. Invariante No-Zombi: REVOKED no puede ser revivido por pago.
//   4. Pago insuficiente (< 1200 centavos) es NOP.
// ============================================================================

#include <iostream>
#include <cstdint>
#include <cassert>

namespace Raven::Vault {

enum class SubscriptionState : uint8_t {
    Active = 0,
    Restricted = 1,
    Revoked = 2
};

struct SubscriptionAccount {
    SubscriptionState state;
    uint64_t remaining_sec;
};

inline SubscriptionAccount tick_time(SubscriptionAccount acc, uint64_t elapsed) noexcept {
    if (acc.state == SubscriptionState::Revoked) {
        return acc;
    }
    if (acc.state == SubscriptionState::Active) {
        if (acc.remaining_sec > elapsed) {
            acc.remaining_sec -= elapsed;
            return acc;
        } else {
            acc.state = SubscriptionState::Restricted;
            acc.remaining_sec = 0;
            return acc;
        }
    }
    // Si ya estaba en Restricted:
    acc.remaining_sec = 0;
    return acc;
}

inline SubscriptionAccount renew_payment(SubscriptionAccount acc, uint64_t cents, uint64_t add_sec) noexcept {
    if (cents < 1200) {
        return acc; // Pago insuficiente: NOP
    }
    if (acc.state == SubscriptionState::Revoked) {
        return acc; // INVARIANTE NO-ZOMBI: Terminal
    }
    if (acc.state == SubscriptionState::Active) {
        acc.remaining_sec += add_sec;
        return acc;
    }
    if (acc.state == SubscriptionState::Restricted) {
        acc.state = SubscriptionState::Active;
        acc.remaining_sec = add_sec;
        return acc;
    }
    return acc;
}

inline SubscriptionAccount revoke_account(SubscriptionAccount acc) noexcept {
    acc.state = SubscriptionState::Revoked;
    acc.remaining_sec = 0; // CERO SEGUNDOS ZOMBIE
    return acc;
}

} // namespace Raven::Vault

int main() {
    using namespace Raven::Vault;

    // --- TEST 1: Transición Active -> Restricted por expiración exacta ---
    {
        SubscriptionAccount a{ SubscriptionState::Active, 3600 };
        a = tick_time(a, 3599);
        assert(a.state == SubscriptionState::Active);
        assert(a.remaining_sec == 1);

        a = tick_time(a, 1);
        assert(a.state == SubscriptionState::Restricted);
        assert(a.remaining_sec == 0);
    }

    // --- TEST 2: Transición Active -> Restricted por sobre-expiración (anti-underflow) ---
    {
        SubscriptionAccount a{ SubscriptionState::Active, 100 };
        a = tick_time(a, 500); // Expiró por 400 s
        assert(a.state == SubscriptionState::Restricted);
        assert(a.remaining_sec == 0); // No debe hacer underflow a 2^64 - 400
    }

    // --- TEST 3: Reactivación desde Restricted con pago suficiente ---
    {
        SubscriptionAccount a{ SubscriptionState::Restricted, 0 };
        
        // Pago insuficiente: no debe reactivar
        a = renew_payment(a, 1199, 86400);
        assert(a.state == SubscriptionState::Restricted);
        assert(a.remaining_sec == 0);

        // Pago exacto (1200 centavos): debe reactivar con 86400 s
        a = renew_payment(a, 1200, 86400);
        assert(a.state == SubscriptionState::Active);
        assert(a.remaining_sec == 86400);
    }

    // --- TEST 4: Acumulación de tiempo en Active ---
    {
        SubscriptionAccount a{ SubscriptionState::Active, 1000 };
        a = renew_payment(a, 1200, 2000);
        assert(a.state == SubscriptionState::Active);
        assert(a.remaining_sec == 3000);
    }

    // --- TEST 5: INVARIANTE NO-ZOMBI (Terminalidad de REVOKED) ---
    {
        SubscriptionAccount a{ SubscriptionState::Revoked, 0 };

        // Intentar tick
        a = tick_time(a, 10000);
        assert(a.state == SubscriptionState::Revoked);

        // Intentar pagar 1,000,000 centavos
        a = renew_payment(a, 1000000, 9999999);
        assert(a.state == SubscriptionState::Revoked);
        assert(a.remaining_sec == 0);
    }

    // --- TEST 6: Bucle Fuzzing (100,000 combinaciones aleatorias deterministas) ---
    {
        SubscriptionAccount a{ SubscriptionState::Active, 10000 };
        uint64_t seed = 0x1337BEEF;

        for (int i = 0; i < 100000; ++i) {
            seed = (seed * 1664525 + 1013904223) % 4294967296;
            uint64_t action = seed % 3;
            uint64_t val = (seed >> 8) % 5000;

            if (action == 0) {
                a = tick_time(a, val);
            } else if (action == 1) {
                a = renew_payment(a, val >= 2500 ? 1200 : val, 3600);
            } else {
                if (val == 42) a = revoke_account(a);
            }

            // Invariante global: Jamás puede haber estado Active con remaining_sec == 0
            if (a.state == SubscriptionState::Active) {
                assert(a.remaining_sec > 0);
            }
            // Invariante global: Restricted y Revoked siempre tienen remaining_sec == 0
            if (a.state == SubscriptionState::Restricted || a.state == SubscriptionState::Revoked) {
                assert(a.remaining_sec == 0);
            }
        }
    }

    std::cout << "[RLVR ORACLE: PASS] vault.fsm.subscription_lifecycle -> reward: 1.0" << std::endl;
    return 0; // PASS = Exit Code 0 -> Reward 1.0
}
