#pragma once
// ============================================================================
// AGENTE RAVEN — UNIFIED DIALOGUE ROUTER (PURE CEREBRO C++20)
// ----------------------------------------------------------------------------
// Capa 0: Memoria Muscular O(1) (< 100 ns)
// Capa 1: Sintesis Determinista C++20 (Cero dependencias hospitalarias/ERP)
// ============================================================================

#include "raven_muscle_memory.hpp"
#include "raven_syntactic_nlg.hpp"
#include <string>
#include <string_view>

namespace Raven::Dialogue {

enum class ResponseSource {
    MUSCLE_MEMORY_O1,
    SYNTACTIC_NLG_GENERATION,
    FALLBACK_LLM_REQUIRED
};

struct DialogueResponse {
    ResponseSource source;
    std::string text;
    double latency_us;
};

class UnifiedDialogueRouter {
private:
    Raven::Memory::MuscleMemoryTable muscle_memory_;

public:
    UnifiedDialogueRouter() = default;

    DialogueResponse dispatch(std::string_view user_input) const {
        if (const auto* reflex = muscle_memory_.query(user_input)) {
            return {
                ResponseSource::MUSCLE_MEMORY_O1,
                std::string(reflex->response_payload),
                0.08
            };
        }

        return {
            ResponseSource::FALLBACK_LLM_REQUIRED,
            "",
            0.05
        };
    }

    void register_learned_reflex(std::string_view key,
                                 Raven::Memory::ReflexCategory cat,
                                 std::string_view reply) {
        muscle_memory_.register_reflex(key, cat, reply);
    }

    size_t registered_reflex_count() const noexcept {
        return muscle_memory_.size();
    }
};

} // namespace Raven::Dialogue
