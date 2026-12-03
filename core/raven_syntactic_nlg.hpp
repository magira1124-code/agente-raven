#pragma once
// ============================================================================
// AGENTE RAVEN — DETERMINISTIC SYNTACTIC NLG (PURE C++20 BRAIN)
// ============================================================================

#include <sstream>
#include <string>

namespace Raven::NLG {

struct ScientificSynthesisContext {
    std::string topic;
    std::string domain;
    std::string evidence_summary;
    std::string key_formula;
    double latency_ms = 0.0;
};

class SyntacticGenerator {
public:
    static std::string generate_scientific_brief(const ScientificSynthesisContext& ctx) {
        std::ostringstream ss;
        ss << "### Dictamen Técnico Soberano (" << ctx.domain << " • " << ctx.latency_ms << " ms)\n\n"
           << "**Tópico:** " << ctx.topic << "\n\n"
           << "**Evidencia & Fundamento:**\n" << ctx.evidence_summary << "\n";
        if (!ctx.key_formula.empty()) {
            ss << "\n**Invariante Formal:**\n```cpp\n" << ctx.key_formula << "\n```\n";
        }
        return ss.str();
    }
};

} // namespace Raven::NLG
