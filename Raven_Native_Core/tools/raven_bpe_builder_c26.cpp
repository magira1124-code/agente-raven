// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN INTELLIGENCE CORE
// Module: raven_bpe_builder_c26.cpp
// Specification: Generador y Compilador Nativo C++26 del Vocabulario BPE 65k
// Architecture: ISO C++20/C++26 Puro | Cero Dependencias | uint16_t Hypertokens
// Watermark: 0x4E495256454E
// Author: Nirven Node Labs / Raven Titan / Antigravity
// ============================================================================

#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <iomanip>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace Raven::BpeBuilder {

struct TokenEntry {
    uint16_t id{0};
    std::string categoria;
    std::string simbolo;
    std::string hex_utf8;
    uint16_t len_bytes{0};
};

std::string stringToHex(std::string_view s) {
    std::ostringstream oss;
    for (unsigned char c : s) {
        oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(c);
    }
    return oss.str();
}

} // namespace Raven::BpeBuilder

int main() {
    using namespace Raven::BpeBuilder;
    std::cout << "===============================================================================\n";
    std::cout << " NIRVEN LABS - COMPILADOR NATIVO BPE 65K HYPERTOKENS (ISO C++26)\n";
    std::cout << " Politica: Cero Dependencias | uint16_t Hypertokens | Sello: 0x4E495256454E\n";
    std::cout << "===============================================================================\n\n";

    const std::string tsvPath = "./01_Arena_y_Cerebro/simbolos_golden.tsv";
    const std::string binPath = "./01_Arena_y_Cerebro/raven_vocab_65k.bin";

    std::vector<TokenEntry> tokens;
    std::unordered_set<std::string> existingSymbols;
    uint16_t maxId = 255;

    // 1. Leer tokens existentes en simbolos_golden.tsv
    std::ifstream inTsv(tsvPath);
    if (inTsv.is_open()) {
        std::string line;
        std::getline(inTsv, line); // Encabezado
        while (std::getline(inTsv, line)) {
            if (line.empty()) continue;
            std::istringstream iss(line);
            std::string idStr, cat, sym, hexStr, lenStr;
            if (std::getline(iss, idStr, '\t') &&
                std::getline(iss, cat, '\t') &&
                std::getline(iss, sym, '\t') &&
                std::getline(iss, hexStr, '\t') &&
                std::getline(iss, lenStr, '\t')) {
                uint16_t id = static_cast<uint16_t>(std::stoul(idStr));
                uint16_t len = static_cast<uint16_t>(std::stoul(lenStr));
                tokens.push_back({id, cat, sym, hexStr, len});
                existingSymbols.insert(sym);
                if (id > maxId) maxId = id;
            }
        }
        inTsv.close();
        std::cout << "[+] Cargados " << tokens.size() << " tokens existentes desde TSV. Max ID actual: " << maxId << "\n";
    } else {
        std::cout << "[!] No se pudo abrir TSV previo. Iniciando desde ID 256.\n";
    }

    // 2. Lexico Soberano de Expansion de Alta Densidad
    std::vector<std::pair<std::string, std::vector<std::string>>> domainPacks = {
        {"FARMACO_PARENTERAL", {
            "CEFTRIAXONA", "CIPROFLOXACINO", "FENTANILO", "MIDAZOLAM", "PROPOFOL",
            "NORADRENALINA", "ADRENALINA", "VASOPRESINA", "DOBUTAMINA", "DOPAMINA",
            "HIDROCORTISONA", "METILPREDNISOLONA", "FUROSEMIDA", "ENOXAPARINA",
            "HEPARINA SODICA", "ACIDO TRANEXAMICO", "OXITOCINA", "GLUCONATO DE CALCIO",
            "BICARBONATO DE SODIO", "SULFATO DE MAGNESIO", "ATROPINA", "ROCURONIO",
            "VECURONIO", "SUCCINILCOLINA", "MORFINA", "KETAMINA", "MEROPENEM", "VANCOMICINA",
            "PIPERACILINA TAZOBACTAM", "AMPICILINA SULBACTAM", "AMIKACINA", "GENTAMICINA"
        }},
        {"CIE10_EMERGENCIA", {
            "J18.9", "A09", "K35.8", "S06.0", "I21.9", "I50.9", "R57.0", "R57.1", "R57.2",
            "R65.2", "E11.0", "N17.9", "J96.0", "K92.2", "I64", "T81.4", "S36.0", "S36.1",
            "S27.0", "S27.1", "K80.0", "K85.9", "K40.9", "O00.9", "O14.9", "O72.1"
        }},
        {"AUDITORIA_HOSPITALARIA", {
            "CRITERIO_AEP_INGRESO", "CRITERIO_AEP_ESTANCIA", "GLOSA_MEDICA_RECUPERADA",
            "NTS_MINSA_139", "DIAS_ESTANCIA_EXCESO", "INTERCONSULTA_EXTEMPORANEA",
            "PERTINENCIA_CLINICA_APROBADA", "PERTINENCIA_CLINICA_DENEGADA",
            "AUDITORIA_CONCURRENTE", "AUDITORIA_RETROSPECTIVA", "COMITE_FARMACOTERAPIA",
            "GUIA_PRACTICA_CLINICA", "EPICRISIS_INCOMPLETA", "FORMULARIO_UNICO_ATENCION",
            "CONSENTIMIENTO_INFORMADO", "HISTORIA_CLINICA_DIGITAL", "TRIAGE_MANCHESTER",
            "SOFA_SCORE", "APACHE_II", "CURB65_SCORE", "QSOFA_SCORE"
        }},
        {"FISIOLOGIA_HEMODINAMICA", {
            "PAM_OBJETIVO_65", "PRESION_ARTERIAL_MEDIA", "GASTO_CARDIACO",
            "RESISTENCIA_VASCULAR_SISTEMICA", "FILTRADO_GLOMERULAR", "CKD_EPI_FORMULA",
            "COCKCROFT_GAULT", "BICARBONATO_ESTANDAR", "ANION_GAP_ELEVADO", "DELTA_GAP",
            "ACIDOSIS_METABOLICA", "ALCALOSIS_METABOLICA", "ACIDOSIS_RESPIRATORIA",
            "ALCALOSIS_RESPIRATORIA", "HENDERSON_HASSELBALCH", "ENFOQUE_STEWART",
            "SID_EFECTIVO", "FUERZA_IONES_FUERTES", "SATURACION_VENOSA_CENTRAL",
            "CLEARANCE_LACTATO", "RETORNO_VENOSO_GUYTON", "SHUNT_INTRAPULMONAR",
            "POISEUILLE_RESISTENCIA", "COMPLIANCE_PULMONAR", "PAO2_FIO2_RATIO"
        }},
        {"ATLS_TRAUMA", {
            "ATLS_10MA_EDICION", "ATLS_CLASE_I", "ATLS_CLASE_II", "ATLS_CLASE_III", "ATLS_CLASE_IV",
            "FAST_ECOGRAFIA_POSITIVO", "E_FAST_EXTENDIDO", "TORACOCENTESIS_AGUJA",
            "DESCOMPRESION_PLEURAL", "TUBO_DRENAJE_TORACICO", "CRICOTIROIDOTOMIA_QUIRURGICA",
            "INTUBACION_SECUENCIA_RAPIDA", "RESUCITACION_CONTROL_DANOS", "TRANSFUSION_MASIVA_1_1_1",
            "BALON_REBOA", "ACIDO_TRANEXAMICO_1G", "HIPOTENSION_PERMISIVA", "TRIADA_DE_LA_MUERTE",
            "COAGULOPATIA_TRAUMA", "LAPAROTOMIA_EXPLORADORA", "CONTROL_HEMORRAGICO_PRECOZ"
        }},
        {"WEB3_SOLIDITY", {
            "pragma solidity", " contract ", " function ", "uint256 ", "address ", "bytes32 ",
            "external ", "public ", "internal ", "private ", "view ", "pure ", "payable ",
            "modifier ", "event ", "emit ", "revert ", "require(", "assert(", "mapping(",
            "struct ", "constructor(", "fallback()", "receive()", "override", "virtual",
            "indexed ", "memory ", "storage ", "calldata ", "msg.sender", "msg.value",
            "tx.origin", "block.timestamp", "block.number", "block.chainid", "nonReentrant",
            "ReentrancyGuard", "IERC20", "SafeERC20", "safeTransfer(", "safeTransferFrom(",
            "permit(", "keccak256(", "ecrecover(", "abi.encode(", "abi.encodePacked(",
            "abi.encodeWithSignature(", "abi.encodeWithSelector(", "delegatecall(",
            "staticcall(", "selfdestruct(", "assembly {", "SSTORE", "SLOAD", "MLOAD", "MSTORE",
            "CREATE2", "CALLVALUE", "CALLDATALOAD"
        }},
        {"VULNERABILIDAD_DEFI", {
            "SWC_107_REENTRANCY", "SWC_101_INTEGER_OVERFLOW", "SWC_104_UNCHECKED_CALL",
            "SWC_105_UNPROTECTED_SELFDESTRUCT", "SWC_106_UNPROTECTED_STORE",
            "SWC_112_DELEGATECALL_UNTRUSTED", "SWC_115_TX_ORIGIN_AUTH",
            "SWC_116_TIMESTAMP_DEPENDENCE", "SWC_120_WEAK_PRNG", "SWC_128_DOS_GAS_LIMIT",
            "FLASH_LOAN_ATTACK", "READ_ONLY_REENTRANCY", "ORACLE_MANIPULATION",
            "SANDWICH_MEV", "FRONT_RUNNING", "SLIPPAGE_EXCEEDED", "PRIVILEGE_ESCALATION",
            "SIGNATURE_REPLAY", "CROSS_CHAIN_BRIDGE_EXPLOIT"
        }},
        {"CAUSAL_PEARL_LOGIC", {
            "do_operator", "d_separation", "backdoor_criterion", "frontdoor_criterion",
            "structural_causal_model", "counterfactual_query", "simpsons_paradox_resolved",
            "confounder_shield", "instrumental_variable", "average_treatment_effect",
            "causal_directed_acyclic_graph", "interventional_distribution",
            "observational_distribution", "colliders_blocking", "unobserved_confounder",
            "invariant_causal_prediction", "causal_inference_engine"
        }},
        {"AJEDREZ_SILICIO", {
            "FastBoard", "Bitboard", "SovereignDualNNUE", "HalfKAv2", "LazySMP",
            "TranspositionTable", "ZobristHash", "MaterialBalance", "PieceSquareTables",
            "ContinuationHistory", "RecaptureExtensions", "NullMovePruning",
            "LateMoveReductions", "SingularExtensions", "QuiescenceSearch",
            "PrincipalVariation", "Stockfish17", "ELO_3060", "FIDE_Master", "Tablas_FIDE",
            "SIMD_AVX2", "Zero_Alloc", "Lock_Free_CAS"
        }},
        {"HIPERPALABRAS_ESPANOL", {
            " de ", " la ", " que ", " en ", " el ", " un ", " por ", " para ", " con ",
            " del ", " los ", " las ", " se ", " una ", " al ", " es ", " como ", " mas ",
            " paciente ", " diagnostico ", " tratamiento ", " hospitalario ", " clinica ",
            " quirurgico ", " hemodinamico ", " administracion ", " evaluacion ", " resultado ",
            "PACIENTE", "DIAGNOSTICO", "TRATADO", "TRATAMIENTO", "CLINICA", "HOSPITALARIO",
            "JUGADA", "PARTIDA", "SCORE", "TABLAS", "CONTROL", "ESTADO", "VERIFICACION"
        }}
    };

    size_t addedCount = 0;
    for (const auto& [cat, symbols] : domainPacks) {
        for (const auto& sym : symbols) {
            std::vector<std::string> variants = {sym};
            if (!sym.empty() && sym.front() != ' ') {
                variants.push_back(" " + sym);
            }
            for (const auto& v : variants) {
                if (existingSymbols.find(v) == existingSymbols.end()) {
                    if (maxId + 2 >= 65500) {
                        std::cerr << "[!] ALERTA: Limite de vocabulario (65500) alcanzado.\n";
                        break;
                    }
                    maxId += 2;
                    TokenEntry entry;
                    entry.id = maxId;
                    entry.categoria = cat;
                    entry.simbolo = v;
                    entry.hex_utf8 = stringToHex(v);
                    entry.len_bytes = static_cast<uint16_t>(v.length());
                    tokens.push_back(entry);
                    existingSymbols.insert(v);
                    addedCount++;
                }
            }
        }
    }

    std::cout << "[+] Nuevos hypertokens incorporados: " << addedCount << ". Total en vocabulario: " << tokens.size() << "\n";
    std::cout << "[+] Rango de IDs ocupados: 256 a " << maxId << " (Tope disponible: 65499)\n";

    // 3. Escribir TSV maestro actualizado
    std::ofstream outTsv(tsvPath);
    if (outTsv.is_open()) {
        outTsv << "token_id\tcategoria\tsimbolo\thex_utf8\tlen_bytes\n";
        for (const auto& t : tokens) {
            outTsv << t.id << "\t" << t.categoria << "\t" << t.simbolo << "\t" << t.hex_utf8 << "\t" << t.len_bytes << "\n";
        }
        outTsv.close();
        std::cout << "[+] TSV maestro persistido exitosamente en: " << tsvPath << "\n";
    }

    // 4. Compilar archivo binario raven_vocab_65k.bin (Magic RVOC)
    // Especiales canónicos: 65500..65535
    std::vector<std::pair<uint16_t, std::string>> specialTokens = {
        {65535, "<|endoftext|>"},
        {65534, "<|im_start|>"},
        {65533, "<|im_end|>"},
        {65532, "<|thought|>"},
        {65531, "<|solidity|>"},
        {65530, "<|rust|>"},
        {65529, "<|move|>"},
        {65528, "<|cpp|>"},
        {65527, "<|python|>"},
        {65526, "<|audit|>"},
        {65525, "<|chess|>"},
        {65524, "<|pad|>"}
    };

    uint32_t totalBinaryTokens = static_cast<uint32_t>(specialTokens.size() + tokens.size());

    std::ofstream outBin(binPath, std::ios::binary);
    if (!outBin.is_open()) {
        std::cerr << "[-] Error critico al crear: " << binPath << "\n";
        return 1;
    }

    const char magic[4] = {'R', 'V', 'O', 'C'};
    outBin.write(magic, 4);
    outBin.write(reinterpret_cast<const char*>(&totalBinaryTokens), 4);

    // Escribir tokens especiales primero
    for (const auto& [id, tokStr] : specialTokens) {
        uint16_t len = static_cast<uint16_t>(tokStr.length());
        outBin.write(reinterpret_cast<const char*>(&id), 2);
        outBin.write(reinterpret_cast<const char*>(&len), 2);
        outBin.write(tokStr.data(), len);
    }

    // Escribir hypertokens
    for (const auto& t : tokens) {
        uint16_t id = t.id;
        uint16_t len = t.len_bytes;
        outBin.write(reinterpret_cast<const char*>(&id), 2);
        outBin.write(reinterpret_cast<const char*>(&len), 2);
        outBin.write(t.simbolo.data(), len);
    }
    outBin.close();

    std::cout << "[+] Binario compilado: " << binPath << " (" << totalBinaryTokens << " tokens empaquetados)\n\n";

    return 0;
}
