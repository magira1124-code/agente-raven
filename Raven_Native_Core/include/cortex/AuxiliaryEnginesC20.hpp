#pragma once
/**
 * ============================================================================
 * RAVEN AUXILIARY ENGINES C++20 (UNIFIED NATIVE ENDPOINTS - FASE C COMPLETE)
 * ============================================================================
 * Puertos nativos C++20 puro + Win32 WinHTTP de todos los endpoints secundarios
 * anteriormente dispersos en raven_local_server.js:
 *   - POST /skeleton        (Extractor de esqueletos estructurales + .pine)
 *   - POST /compress_logs   (Compresion deductiva de tracebacks y logs)
 *   - POST /physiology_sim  (Motor hemodinamico vascular Torricelli + ATLS)
 *   - POST /sph_fluid_sim   (Simulacion multifase SPH / plano de corte / quimica)
 *   - POST /meteor_sim      (Mecanica de impacto planetario & cráter Dtc)
 *   - POST /clinical_exam   (Motor resolutivo examen medico + auditoria A97/I21)
 *   - POST /patch           (Parche quirurgico atomico LINE_RANGE/EXACT_MATCH/FULL)
 *   - GET|POST /rlvr/benchmark (Evaluacion RLVR determinista nativa en C++20)
 *   - POST /web_search      (Buscador web soberano bajo demanda via WinHTTP)
 *   - POST /clinical_search (Consulta PubMed/EuropePMC bajo demanda via WinHTTP)
 *   - POST /github_download (Descarga selectiva bajo demanda via WinHTTP)
 *
 * Cero librerias de terceros. Cero Node.js/Python. Cero telemetria ambiental.
 * ============================================================================
 */

#include "core/MiniJsonC20.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include "cortex/RavenFormalRlvrEngineC20.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Raven::Auxiliary {

namespace fs = std::filesystem;
using Raven::Core::Json::JsonArray;
using Raven::Core::Json::JsonObject;
using Raven::Core::Json::JsonValue;

inline std::string to_lower_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char c : sv) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

inline std::string trim_ascii(std::string_view sv) {
    size_t b = 0;
    while (b < sv.size() && (sv[b] == ' ' || sv[b] == '\t' || sv[b] == '\r' || sv[b] == '\n')) ++b;
    size_t e = sv.size();
    while (e > b && (sv[e - 1] == ' ' || sv[e - 1] == '\t' || sv[e - 1] == '\r' || sv[e - 1] == '\n')) --e;
    return std::string(sv.substr(b, e - b));
}

inline std::string iso_timestamp_now() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
#if defined(_WIN32)
    gmtime_s(&tm_utc, &t);
#else
    gmtime_r(&t, &tm_utc);
#endif
    char buf[32]{};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
    return std::string(buf);
}

inline bool read_file_lf(const fs::path& p, std::string& out) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    out = ss.str();
    std::string norm;
    norm.reserve(out.size());
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '\r' && i + 1 < out.size() && out[i + 1] == '\n') continue;
        norm.push_back(out[i]);
    }
    out = std::move(norm);
    return true;
}

inline bool write_file_atomic_lf(const fs::path& target, const std::string& content) {
    std::error_code ec;
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
    }
    const fs::path tmp(target.string() + ".tmp_c20");
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs.good()) return false;
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::copy_file(tmp, target, fs::copy_options::overwrite_existing, ec);
        fs::remove(tmp, ec);
        if (ec) return false;
    }
    return true;
}

inline fs::path resolve_repo_path(const fs::path& repo_root, const std::string& req_path) {
    if (req_path.empty()) return {};
    const fs::path raw(req_path);
    if (raw.is_absolute()) {
        return fs::weakly_canonical(raw);
    }
    return fs::weakly_canonical(repo_root / raw);
}

inline bool is_path_within_repo(const fs::path& repo_root, const fs::path& candidate) {
    std::error_code ec;
    const fs::path root_c = fs::weakly_canonical(repo_root, ec);
    const fs::path cand_c = fs::weakly_canonical(candidate, ec);
    const std::string rs = to_lower_ascii(root_c.generic_string());
    const std::string cs = to_lower_ascii(cand_c.generic_string());
    return !rs.empty() && cs.size() >= rs.size() && cs.compare(0, rs.size(), rs) == 0;
}

inline std::vector<std::string> split_lines_lf(std::string_view text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t pos = text.find('\n', start);
        if (pos == std::string_view::npos) {
            lines.emplace_back(text.substr(start));
            break;
        }
        size_t len = pos - start;
        if (len > 0 && text[start + len - 1] == '\r') --len;
        lines.emplace_back(text.substr(start, len));
        start = pos + 1;
    }
    return lines;
}

// ============================================================================
// 1. EXTRACTOR DE ESQUELETO SOBERANO (/skeleton)
// ============================================================================
inline JsonValue handle_skeleton(const fs::path& repo_root, const JsonValue& payload) {
    const std::string file_arg = payload.value_str("file", payload.value_str("file_path", payload.value_str("path", "")));
    std::string raw = payload.value_str("code", payload.value_str("content", ""));
    fs::path resolved;
    if (!file_arg.empty()) {
        resolved = resolve_repo_path(repo_root, file_arg);
        if (!is_path_within_repo(repo_root, resolved)) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["status"] = "FORBIDDEN_PATH";
            err["reason"] = "Solo se permiten archivos dentro del repositorio Raven.";
            return err;
        }
        if (raw.empty()) {
            if (!read_file_lf(resolved, raw)) {
                JsonValue err = JsonValue::make_object();
                err["ok"] = false;
                err["status"] = "FILE_NOT_FOUND";
                err["file"] = file_arg;
                return err;
            }
        }
    }
    if (raw.empty()) {
        JsonValue err = JsonValue::make_object();
        err["ok"] = false;
        err["status"] = "EMPTY_INPUT";
        return err;
    }

    const std::string ext = resolved.has_extension()
                                ? to_lower_ascii(resolved.extension().string())
                                : to_lower_ascii(payload.value_str("language", ""));

    const auto lines = split_lines_lf(raw);
    std::vector<std::string> skeleton_lines;
    auto push_sig = [&](size_t line_no, const std::string& trimmed) {
        if (!trimmed.empty()) {
            skeleton_lines.push_back("L" + std::to_string(line_no) + ": " + trimmed);
        }
    };

    for (size_t idx = 0; idx < lines.size(); ++idx) {
        const std::string trimmed = trim_ascii(lines[idx]);
        if (trimmed.empty() || trimmed.rfind("//", 0) == 0 || trimmed.rfind("#!", 0) == 0) continue;

        bool match = false;
        if (ext == ".pine" || ext == "pine") {
            match = (trimmed.rfind("//@", 0) == 0) ||
                    (trimmed.rfind("indicator(", 0) == 0) ||
                    (trimmed.rfind("strategy(", 0) == 0) ||
                    (trimmed.rfind("import ", 0) == 0) ||
                    (trimmed.rfind("export ", 0) == 0) ||
                    (trimmed.rfind("type ", 0) == 0) ||
                    (trimmed.rfind("method ", 0) == 0) ||
                    (trimmed.find(") =>") != std::string::npos) ||
                    (trimmed.find("input.") != std::string::npos);
        } else if (ext == ".py" || ext == "python") {
            match = (trimmed.rfind("def ", 0) == 0) ||
                    (trimmed.rfind("async def ", 0) == 0) ||
                    (trimmed.rfind("class ", 0) == 0);
        } else if (ext == ".sol" || ext == "solidity") {
            match = (trimmed.rfind("contract ", 0) == 0) ||
                    (trimmed.rfind("interface ", 0) == 0) ||
                    (trimmed.rfind("library ", 0) == 0) ||
                    (trimmed.rfind("function ", 0) == 0) ||
                    (trimmed.rfind("event ", 0) == 0) ||
                    (trimmed.rfind("modifier ", 0) == 0);
        } else if (ext == ".move" || ext == "move") {
            match = (trimmed.rfind("module ", 0) == 0) ||
                    (trimmed.rfind("struct ", 0) == 0) ||
                    (trimmed.rfind("public ", 0) == 0) ||
                    (trimmed.rfind("fun ", 0) == 0) ||
                    (trimmed.rfind("entry fun ", 0) == 0);
        } else {
            // C++ / JS / TS / general
            const bool is_ctrl = (trimmed.rfind("if", 0) == 0 || trimmed.rfind("for", 0) == 0 ||
                                  trimmed.rfind("while", 0) == 0 || trimmed.rfind("switch", 0) == 0 ||
                                  trimmed.rfind("else", 0) == 0 || trimmed.rfind("return", 0) == 0);
            match = (trimmed.rfind("#include", 0) == 0) ||
                    (trimmed.rfind("#pragma", 0) == 0) ||
                    (trimmed.rfind("namespace ", 0) == 0) ||
                    (trimmed.rfind("struct ", 0) == 0) ||
                    (trimmed.rfind("class ", 0) == 0) ||
                    (trimmed.rfind("enum ", 0) == 0) ||
                    (trimmed.rfind("template ", 0) == 0) ||
                    (trimmed.rfind("function ", 0) == 0) ||
                    (trimmed.rfind("async function ", 0) == 0) ||
                    (!is_ctrl && trimmed.find('(') != std::string::npos &&
                     (trimmed.find('{') != std::string::npos || trimmed.find("=>") != std::string::npos) &&
                     trimmed.size() <= 140U);
        }
        if (match) {
            push_sig(idx + 1U, trimmed.substr(0, 140U));
        }
    }

    std::ostringstream sk_buf;
    for (size_t i = 0; i < skeleton_lines.size(); ++i) {
        if (i > 0) sk_buf << "\n";
        sk_buf << skeleton_lines[i];
    }
    const std::string skel = sk_buf.str();
    const int64_t raw_tok = static_cast<int64_t>(std::max<size_t>(1, raw.size() / 4));
    const int64_t skel_tok = static_cast<int64_t>(std::max<size_t>(1, skel.size() / 4));
    const int64_t saved_tok = std::max<int64_t>(0, raw_tok - skel_tok);
    const double saved_pct = raw_tok > 0
                                 ? std::round(10000.0 * static_cast<double>(saved_tok) / static_cast<double>(raw_tok)) / 100.0
                                 : 0.0;

    JsonValue tm = JsonValue::make_object();
    tm["tokens_del_archivo"] = raw_tok;
    tm["tokens_del_esqueleto_o_diff"] = skel_tok;
    tm["tokens_ahorrados"] = saved_tok;
    tm["token_savings_pct"] = saved_pct;

    JsonValue res = JsonValue::make_object();
    res["ok"] = true;
    res["status"] = "SKELETON_EXTRACTED";
    res["file"] = file_arg;
    res["total_lines"] = static_cast<int64_t>(lines.size());
    res["skeleton_symbols"] = static_cast<int64_t>(skeleton_lines.size());
    res["skeleton"] = skel;
    res["token_metrics"] = std::move(tm);
    return res;
}

// ============================================================================
// 2. COMPRESION DE TRACEBACKS Y LOGS (/compress_logs)
// ============================================================================
inline JsonValue handle_compress_logs(const JsonValue& payload) {
    const std::string raw = payload.value_str("log", payload.value_str("logs", payload.value_str("text", "")));
    const auto lines = split_lines_lf(raw);
    std::unordered_set<std::string> seen;
    std::vector<std::string> unique_errs;

    for (const std::string& line : lines) {
        const std::string clean = trim_ascii(line);
        if (clean.empty()) continue;
        const std::string low = to_lower_ascii(clean);
        const bool is_err = (low.find("error") != std::string::npos ||
                             low.find("fail") != std::string::npos ||
                             low.find("fatal") != std::string::npos ||
                             low.find("exception") != std::string::npos ||
                             low.find("undefined") != std::string::npos ||
                             low.find("traceback") != std::string::npos ||
                             low.find("assertion") != std::string::npos ||
                             low.find("warning:") != std::string::npos);
        if (!is_err) continue;

        std::string pattern;
        pattern.reserve(clean.size());
        bool prev_digit = false;
        for (unsigned char c : clean) {
            if (std::isdigit(c)) {
                if (!prev_digit) pattern.push_back('#');
                prev_digit = true;
            } else {
                pattern.push_back(static_cast<char>(c));
                prev_digit = false;
            }
        }
        if (seen.insert(pattern).second) {
            unique_errs.push_back(clean.substr(0, 180U));
            if (unique_errs.size() >= 25U) break;
        }
    }

    std::ostringstream out_ss;
    if (unique_errs.empty()) {
        out_ss << "Sin errores criticos detectados en log de " << lines.size() << " lineas.";
    } else {
        for (size_t i = 0; i < unique_errs.size(); ++i) {
            if (i > 0) out_ss << "\n";
            out_ss << unique_errs[i];
        }
    }
    const std::string compressed = out_ss.str();
    const int64_t raw_tok = static_cast<int64_t>(std::max<size_t>(1, raw.size() / 4));
    const int64_t cmp_tok = static_cast<int64_t>(std::max<size_t>(1, compressed.size() / 4));

    JsonValue tm = JsonValue::make_object();
    tm["raw_tokens"] = raw_tok;
    tm["compressed_tokens"] = cmp_tok;
    tm["tokens_saved"] = std::max<int64_t>(0, raw_tok - cmp_tok);

    JsonValue res = JsonValue::make_object();
    res["ok"] = true;
    res["status"] = "LOG_COMPRESSED";
    res["input_lines"] = static_cast<int64_t>(lines.size());
    res["unique_error_lines"] = static_cast<int64_t>(unique_errs.size());
    res["compressed_log"] = compressed;
    res["token_metrics"] = std::move(tm);
    return res;
}

// ============================================================================
// 3. MOTOR FISIOLOGICO HEMODINAMICO VASCULAR (/physiology_sim)
// ============================================================================
inline JsonValue handle_physiology_sim(const JsonValue& payload) {
    struct VesselSpec {
        const char* id;
        const char* region;
        double diameter_mm;
        double base_map_mmhg;
        bool compressible;
    };
    static constexpr std::array<VesselSpec, 8> kVessels = {{
        {"AORTA_ASCENDING",  "TORAX",           26.0, 110.0, false},
        {"CAROTID_LEFT",     "CUELLO",           6.5,  95.0, false},
        {"CAROTID_RIGHT",    "CUELLO",           6.5,  95.0, false},
        {"BRACHIAL_LEFT",    "EXTREMIDAD_SUP",   4.2,  90.0, true},
        {"BRACHIAL_RIGHT",   "EXTREMIDAD_SUP",   4.2,  90.0, true},
        {"FEMORAL_LEFT",     "EXTREMIDAD_INF",   8.5,  92.0, true},
        {"FEMORAL_RIGHT",    "EXTREMIDAD_INF",   8.5,  92.0, true},
        {"RENAL_BILATERAL",  "ABDOMEN",          5.5,  90.0, false}
    }};

    const std::string action = to_lower_ascii(payload.value_str("action", "simulate"));
    if (action == "atlas") {
        JsonArray arr;
        for (const auto& v : kVessels) {
            JsonObject vo;
            vo["vessel_id"] = v.id;
            vo["region"] = v.region;
            vo["diameter_mm"] = v.diameter_mm;
            vo["base_map_mmhg"] = v.base_map_mmhg;
            vo["compressible_tourniquet"] = v.compressible;
            arr.emplace_back(std::move(vo));
        }
        JsonValue res = JsonValue::make_object();
        res["ok"] = true;
        res["status"] = "VASCULAR_ATLAS_READY";
        res["vessels"] = std::move(arr);
        return res;
    }

    const std::string req_vessel = payload.value_str("vessel_id", "FEMORAL_LEFT");
    VesselSpec sel = kVessels[5];
    for (const auto& v : kVessels) {
        if (to_lower_ascii(v.id) == to_lower_ascii(req_vessel)) {
            sel = v;
            break;
        }
    }

    const double body_weight_kg = std::clamp(payload.value_double("weight_kg", 70.0), 25.0, 180.0);
    const double total_blood_ml = body_weight_kg * 70.0; // ~70 mL/kg
    const double injury_pct = std::clamp(payload.value_double("laceration_pct", 0.35), 0.05, 1.0);
    const double elapsed_sec = std::clamp(payload.value_double("elapsed_sec", 60.0), 1.0, 7200.0);
    const bool tourniquet = payload.value_bool("tourniquet_applied", false);
    const bool txa_given = payload.value_bool("txa_administered", false);

    // Torricelli orifice scaling approximation
    const double radius_m = (sel.diameter_mm * 0.5) * 1e-3;
    const double eff_area = 3.14159265358979323846 * radius_m * radius_m * injury_pct;
    const double press_pa = sel.base_map_mmhg * 133.322;
    constexpr double rho_blood = 1060.0;
    const double velocity_ms = 0.62 * std::sqrt(2.0 * press_pa / rho_blood);
    double flow_ml_per_sec = eff_area * velocity_ms * 1e6 * 0.28;
    if (tourniquet && sel.compressible) flow_ml_per_sec *= 0.08;
    if (txa_given) flow_ml_per_sec *= 0.35;

    const double blood_lost_ml = std::min(total_blood_ml, flow_ml_per_sec * elapsed_sec);
    const double loss_pct = (blood_lost_ml / total_blood_ml) * 100.0;
    int atls_class = 1;
    std::string shock_label = "CLASE_I_COMPENSADA";
    if (loss_pct >= 40.0) {
        atls_class = 4;
        shock_label = "CLASE_IV_CRITICA_INMINENTE";
    } else if (loss_pct >= 30.0) {
        atls_class = 3;
        shock_label = "CLASE_III_HIPOTENSION_GRAVE";
    } else if (loss_pct >= 15.0) {
        atls_class = 2;
        shock_label = "CLASE_II_TAQUICARDIA_ESTRES";
    }

    const double residual_map = std::max(18.0, sel.base_map_mmhg * (1.0 - (loss_pct / 62.0)));
    const double survival_time_sec = flow_ml_per_sec > 1e-6
                                         ? (total_blood_ml * 0.45) / flow_ml_per_sec
                                         : 99999.0;

    JsonValue res = JsonValue::make_object();
    res["ok"] = true;
    res["status"] = "PHYSIOLOGY_SIM_OK";
    res["vessel_id"] = sel.id;
    res["region"] = sel.region;
    res["compressible"] = sel.compressible;
    res["tourniquet_applied"] = tourniquet;
    res["txa_administered"] = txa_given;
    res["total_blood_ml"] = total_blood_ml;
    res["bleed_rate_ml_sec"] = flow_ml_per_sec;
    res["blood_lost_ml"] = blood_lost_ml;
    res["blood_loss_pct"] = loss_pct;
    res["atls_shock_class"] = static_cast<int64_t>(atls_class);
    res["shock_stage"] = shock_label;
    res["estimated_map_mmhg"] = residual_map;
    res["time_to_class_iv_sec"] = survival_time_sec;
    return res;
}

// ============================================================================
// 4. SIMULADOR SPH MULTIFASE Y QUIMICO (/sph_fluid_sim)
// ============================================================================
inline JsonValue handle_sph_fluid_sim(const JsonValue& payload) {
    const std::string action = to_lower_ascii(payload.value_str("action", "blood_jet"));
    JsonValue res = JsonValue::make_object();
    res["ok"] = true;
    res["action"] = action;

    if (action == "blood_jet") {
        const double map_mmhg = std::clamp(payload.value_double("map_mmhg", 95.0), 20.0, 220.0);
        const double aperture_mm = std::clamp(payload.value_double("aperture_mm", 3.0), 0.2, 30.0);
        const double viscosity = std::clamp(payload.value_double("viscosity_pas", 0.0035), 0.001, 0.1);
        const double press_pa = map_mmhg * 133.322;
        const double jet_vel_ms = std::sqrt((2.0 * press_pa) / 1060.0);
        const double reynolds = (1060.0 * jet_vel_ms * (aperture_mm * 1e-3)) / viscosity;
        res["status"] = "SPH_BLOOD_JET_OK";
        res["jet_velocity_ms"] = jet_vel_ms;
        res["reynolds_number"] = reynolds;
        res["regime"] = (reynolds > 2300.0) ? "TURBULENT_PULSATILE" : "LAMINAR";
        res["range_horizontal_m"] = (jet_vel_ms * jet_vel_ms) / 9.80665;
    } else if (action == "cut_plane" || action == "fatality") {
        const double blade_v = std::clamp(payload.value_double("velocity_ms", 12.0), 0.5, 250.0);
        const double tissue_toughness = std::clamp(payload.value_double("tissue_j_m2", 1800.0), 100.0, 25000.0);
        const double mass_kg = std::clamp(payload.value_double("mass_kg", 0.9), 0.05, 50.0);
        const double ke_joules = 0.5 * mass_kg * blade_v * blade_v;
        const double max_cut_area_cm2 = (ke_joules / tissue_toughness) * 10000.0;
        res["status"] = "SPH_CUT_PLANE_OK";
        res["kinetic_energy_j"] = ke_joules;
        res["max_transection_area_cm2"] = max_cut_area_cm2;
        res["structural_breach"] = (ke_joules >= tissue_toughness * 0.01);
    } else if (action == "chemical_reaction") {
        const double temp_k = std::clamp(payload.value_double("temp_k", 310.15), 200.0, 2500.0);
        const double ea_j = std::clamp(payload.value_double("activation_energy_j", 42000.0), 1000.0, 300000.0);
        const double a_factor = std::clamp(payload.value_double("pre_exp", 1.2e7), 1.0, 1e14);
        constexpr double R = 8.314462618;
        const double k_rate = a_factor * std::exp(-ea_j / (R * temp_k));
        res["status"] = "SPH_REACTION_OK";
        res["temperature_k"] = temp_k;
        res["arrhenius_k"] = k_rate;
        res["exothermic_risk"] = (k_rate > 10.0);
    } else {
        res["status"] = "SPH_ENGINE_READY";
        res["note"] = "Acciones soportadas: blood_jet, cut_plane, chemical_reaction.";
    }
    return res;
}

// ============================================================================
// 5. SIMULADOR DE IMPACTO PLANETARIO / METEORO (/meteor_sim)
// ============================================================================
inline JsonValue handle_meteor_sim(const JsonValue& payload) {
    const std::string comp = to_lower_ascii(payload.value_str("composition", "chondrite"));
    double rho_i = 2700.0;
    std::string comp_label = "CHONDRITE_ROCK";
    if (comp.find("iron") != std::string::npos || comp.find("hierro") != std::string::npos) {
        rho_i = 7800.0;
        comp_label = "IRON_NICKEL";
    } else if (comp.find("ice") != std::string::npos || comp.find("hielo") != std::string::npos) {
        rho_i = 917.0;
        comp_label = "WATER_ICE";
    }
    constexpr double rho_t = 2860.0; // BASALT_CRUST
    const double diam_m = std::clamp(payload.value_double("diameter_m", 45.0), 0.5, 50000.0);
    const double vel_kms = std::clamp(payload.value_double("velocity_kms", 19.0), 5.0, 72.0);
    const double angle_deg = std::clamp(payload.value_double("angle_deg", 45.0), 5.0, 90.0);

    const double v_ms = vel_kms * 1000.0;
    const double r_m = diam_m * 0.5;
    const double vol_m3 = (4.0 / 3.0) * 3.14159265358979323846 * r_m * r_m * r_m;
    const double mass_kg = rho_i * vol_m3;
    const double ke_j = 0.5 * mass_kg * v_ms * v_ms;
    const double megatons_tnt = ke_j / 4.184e15;
    const double sin_th = std::sin(angle_deg * 3.14159265358979323846 / 180.0);
    constexpr double g = 9.80665;
    // Collins-Melosh transient crater scaling (m)
    const double dtc_m = 1.161 * std::pow(rho_i / rho_t, 1.0 / 3.0) *
                         std::pow(diam_m, 0.78) * std::pow(v_ms, 0.44) *
                         std::pow(g, -0.22) * std::pow(sin_th, 1.0 / 3.0);
    const double final_crater_m = dtc_m * 1.25;
    const bool airburst_probable = (diam_m < 65.0 && rho_i <= 2800.0);
    const double airburst_alt_km = airburst_probable ? std::max(8.0, 32.0 - 0.32 * diam_m) : 0.0;
    const double richter_mag = 0.67 * std::log10(std::max(1.0, ke_j)) - 5.87;
    const double blast_5psi_km = 2.2 * std::pow(std::max(1e-6, megatons_tnt), 1.0 / 3.0);
    const double thermal_km = 1.8 * std::sqrt(std::max(0.0, megatons_tnt));

    JsonValue res = JsonValue::make_object();
    res["ok"] = true;
    res["status"] = "METEOR_SIM_OK";
    res["composition"] = comp_label;
    res["impactor_density_kgm3"] = rho_i;
    res["target_density_kgm3"] = rho_t;
    res["mass_kg"] = mass_kg;
    res["kinetic_energy_joules"] = ke_j;
    res["yield_megatons_tnt"] = megatons_tnt;
    res["transient_crater_dtc_m"] = dtc_m;
    res["final_crater_diameter_m"] = final_crater_m;
    res["airburst_probable"] = airburst_probable;
    res["airburst_altitude_km"] = airburst_alt_km;
    res["seismic_magnitude_mw"] = richter_mag;
    res["blast_5psi_radius_km"] = blast_5psi_km;
    res["thermal_3rd_deg_radius_km"] = thermal_km;
    return res;
}

// ============================================================================
// 6. EXAMEN CLINICO AUDITABLE SIN CONFLICTO DE INTERES (/clinical_exam)
// ============================================================================
inline JsonValue handle_clinical_exam(const fs::path& repo_root, const JsonValue& payload) {
    const std::string q_raw = payload.value_str("question", payload.value_str("query", ""));
    const std::string q_low = to_lower_ascii(q_raw);
    const bool is_neg = (q_low.find("desaconsejad") != std::string::npos ||
                         q_low.find("contraindicad") != std::string::npos ||
                         q_low.find("evitar") != std::string::npos ||
                         q_low.find("prohibid") != std::string::npos ||
                         q_low.find("no usar") != std::string::npos);

    std::vector<std::string> options;
    if (const JsonValue* opts = payload.find("options"); opts && opts->is_array()) {
        for (const auto& ov : opts->as_array()) {
            options.push_back(ov.as_string());
        }
    }

    std::string chosen = "";
    double best_score = -1e9;
    std::string rule_hit = "CLINICAL_HEURISTIC_GENERAL";
    const bool ctx_dengue = (q_low.find("dengue") != std::string::npos || q_low.find("a97") != std::string::npos || q_low.find("a90") != std::string::npos);
    const bool ctx_iam = (q_low.find("iam") != std::string::npos || q_low.find("infarto") != std::string::npos || q_low.find("i21") != std::string::npos || q_low.find("stemi") != std::string::npos);
    const bool ctx_insumo = (q_low.find("jeringa") != std::string::npos || q_low.find("insumo") != std::string::npos || q_low.find("ratio") != std::string::npos);

    if (ctx_dengue) rule_hit = "NTS_125_MINSA_DENGUE_A97";
    else if (ctx_iam) rule_hit = "ESC_ACS_IAM_I21_9";
    else if (ctx_insumo) rule_hit = "SUSALUD_INSUMO_JERINGA_1_A_1";

    for (const std::string& opt : options) {
        const std::string ol = to_lower_ascii(opt);
        double sc = 0.0;
        const bool mentions_aine = (ol.find("metamizol") != std::string::npos ||
                                    ol.find("ibuprofeno") != std::string::npos ||
                                    ol.find("diclofenaco") != std::string::npos ||
                                    ol.find("naproxeno") != std::string::npos ||
                                    ol.find("ketorolaco") != std::string::npos ||
                                    ol.find("aspirin") != std::string::npos ||
                                    ol.find("aine") != std::string::npos);
        const bool mentions_paracetamol = (ol.find("paracetamol") != std::string::npos || ol.find("acetaminofen") != std::string::npos || ol.find("hidratacion") != std::string::npos);

        if (ctx_dengue) {
            if (is_neg) {
                if (mentions_aine) sc += 100.0;
                if (mentions_paracetamol) sc -= 80.0;
            } else {
                if (mentions_paracetamol) sc += 100.0;
                if (mentions_aine) sc -= 120.0;
            }
        }
        if (ctx_iam) {
            if (ol.find("troponina") != std::string::npos || ol.find("ecg") != std::string::npos ||
                ol.find("aspirina") != std::string::npos || ol.find("angioplastia") != std::string::npos) {
                sc += is_neg ? -60.0 : 80.0;
            }
        }
        if (ctx_insumo) {
            if (ol.find("1:1") != std::string::npos || ol.find("1 por") != std::string::npos) {
                sc += 90.0;
            }
        }
        if (sc > best_score) {
            best_score = sc;
            chosen = opt;
        }
    }
    if (chosen.empty()) {
        if (ctx_dengue) {
            chosen = is_neg
                         ? "Contraindicados AINEs en Dengue (metamizol/ibuprofeno/diclofenaco/AAS) por riesgo hemorragico."
                         : "Paracetamol (sin AINEs) + hidratacion segun clasificacion A97 con/sin signos de alarma.";
        } else if (ctx_iam) {
            chosen = "ECG 12 derivaciones < 10 min, troponinas seriadas y terapia antiisquemica / reperfusion segun ventana I21.9.";
        } else if (ctx_insumo) {
            chosen = "Consumo valido maximo 1 jeringa descartable por dosis administrada (proporcion 1:1).";
        } else {
            chosen = "Evaluacion clinica estructurada conforme a guias vigentes sin opciones provistas.";
        }
    }

    const std::string gt = payload.value_str("ground_truth", "");
    bool matched_gt = false;
    if (!gt.empty()) {
        matched_gt = (to_lower_ascii(chosen).find(to_lower_ascii(gt)) != std::string::npos ||
                      to_lower_ascii(gt).find(to_lower_ascii(chosen)) != std::string::npos);
        const fs::path log_p = repo_root / "06_Data_Engine" / "raven_exam_log.jsonl";
        JsonObject row;
        row["ts"] = iso_timestamp_now();
        row["rule"] = rule_hit;
        row["negative_question"] = is_neg;
        row["chosen"] = chosen;
        row["ground_truth"] = gt;
        row["correct"] = matched_gt;
        std::ofstream ofs(log_p, std::ios::binary | std::ios::app);
        if (ofs) {
            ofs << JsonValue(std::move(row)).dump(false) << "\n";
        }
    }

    JsonValue res = JsonValue::make_object();
    res["ok"] = true;
    res["status"] = "CLINICAL_EXAM_SOLVED";
    res["rule_applied"] = rule_hit;
    res["negative_question_detected"] = is_neg;
    res["selected_answer"] = chosen;
    res["has_ground_truth"] = !gt.empty();
    if (!gt.empty()) res["exact_match"] = matched_gt;
    return res;
}

// ============================================================================
// 7. PARCHE QUIRURGICO ATOMICO EN DISCO (/patch)
// ============================================================================
inline JsonValue handle_patch_file(const fs::path& repo_root, const JsonValue& payload) {
    const std::string file_arg = payload.value_str("file", payload.value_str("file_path", payload.value_str("path", "")));
    if (file_arg.empty()) {
        JsonValue err = JsonValue::make_object();
        err["ok"] = false;
        err["status"] = "MISSING_FILE";
        return err;
    }
    const fs::path target = resolve_repo_path(repo_root, file_arg);
    if (!is_path_within_repo(repo_root, target)) {
        JsonValue err = JsonValue::make_object();
        err["ok"] = false;
        err["status"] = "FORBIDDEN_PATH";
        return err;
    }

    std::string orig;
    const bool existed = read_file_lf(target, orig);
    std::string updated = orig;
    std::string mode = "UNKNOWN";

    if (payload.contains("full_content")) {
        updated = payload.value_str("full_content", "");
        mode = "FULL_CONTENT";
    } else if (payload.contains("target_content") && payload.contains("replacement")) {
        if (!existed) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["status"] = "FILE_NOT_FOUND";
            return err;
        }
        const std::string find_str = payload.value_str("target_content", "");
        const std::string repl_str = payload.value_str("replacement", "");
        const size_t pos = updated.find(find_str);
        if (pos == std::string::npos || find_str.empty()) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["status"] = "TARGET_NOT_FOUND";
            return err;
        }
        updated.replace(pos, find_str.size(), repl_str);
        mode = "EXACT_MATCH";
    } else if (payload.contains("start_line") && payload.contains("end_line") && payload.contains("replacement")) {
        if (!existed) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["status"] = "FILE_NOT_FOUND";
            return err;
        }
        auto lines = split_lines_lf(orig);
        const int64_t sl = payload.value_int("start_line", 1);
        const int64_t el = payload.value_int("end_line", sl);
        if (sl < 1 || el < sl || static_cast<size_t>(el) > lines.size()) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["status"] = "INVALID_LINE_RANGE";
            return err;
        }
        const auto repl_lines = split_lines_lf(payload.value_str("replacement", ""));
        std::vector<std::string> rebuilt;
        rebuilt.reserve(lines.size() + repl_lines.size());
        for (int64_t i = 1; i < sl; ++i) rebuilt.push_back(lines[static_cast<size_t>(i - 1)]);
        for (const auto& rl : repl_lines) rebuilt.push_back(rl);
        for (size_t i = static_cast<size_t>(el); i < lines.size(); ++i) rebuilt.push_back(lines[i]);
        std::ostringstream os;
        for (size_t i = 0; i < rebuilt.size(); ++i) {
            if (i > 0) os << "\n";
            os << rebuilt[i];
        }
        if (!orig.empty() && orig.back() == '\n') os << "\n";
        updated = os.str();
        mode = "LINE_RANGE";
    } else {
        JsonValue err = JsonValue::make_object();
        err["ok"] = false;
        err["status"] = "INVALID_PATCH_PARAMS";
        err["reason"] = "Especifique full_content, target_content+replacement, o start_line+end_line+replacement.";
        return err;
    }

    fs::path write_dest = target;
    const bool dry_run = payload.value_bool("dry_run", false);
    const bool write_sidecar = payload.value_bool("sidecar", false);
    if (write_sidecar) {
        write_dest = fs::path(target.string() + ".patched");
    }
    if (!dry_run && !write_sidecar) {
        const std::string ext_low = to_lower_ascii(target.extension().string());
        const bool is_locked_ext = (ext_low == ".sol" || ext_low == ".move" || ext_low == ".cpp" ||
                                    ext_low == ".js" || ext_low == ".hpp" || ext_low == ".pine");
        const DWORD attrs = GetFileAttributesW(target.c_str());
        if (is_locked_ext && attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY) != 0) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["status"] = "READONLY_LOCKED_USE_RAVEN_APPLY";
            err["file"] = write_dest.string();
            err["reason"] = "Archivo bloqueado en +R: certificar escritura via raven-apply --mode gate.";
            return err;
        }
    }
    if (!dry_run) {
        if (!write_file_atomic_lf(write_dest, updated)) {
            JsonValue err = JsonValue::make_object();
            err["ok"] = false;
            err["status"] = "WRITE_FAILED";
            return err;
        }
    }

    JsonValue res = JsonValue::make_object();
    res["ok"] = true;
    res["status"] = dry_run ? "PATCH_DRY_RUN_OK" : "PATCH_APPLIED_ATOMICALLY";
    res["mode"] = mode;
    res["file"] = write_dest.string();
    res["bytes_before"] = static_cast<int64_t>(orig.size());
    res["bytes_after"] = static_cast<int64_t>(updated.size());
    res["dry_run"] = dry_run;
    return res;
}

// ============================================================================
// 8. BENCHMARK & VERIFICADOR RLVR + CoC LEAN 4 NATIVO EN C++20 (/rlvr/benchmark, /formal_verify)
// ============================================================================
inline JsonValue handle_rlvr_benchmark(const fs::path& repo_root, const JsonValue& payload) {
    return Raven::FormalRlvr::run_formal_rlvr_benchmark_suite(repo_root, payload);
}

inline JsonValue handle_formal_verify(const fs::path& repo_root, const JsonValue& payload) {
    return Raven::FormalRlvr::handle_formal_verify_request(repo_root, payload);
}

// ============================================================================
// 9. CLIENTE WINHTTP BAJO DEMANDA (/web_search, /clinical_search, /github_download)
// ============================================================================
inline std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring ws(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), ws.data(), needed);
    return ws;
}

inline std::string url_encode_ascii(std::string_view sv) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(sv.size() * 2U);
    for (unsigned char c : sv) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4U) & 0x0FU]);
            out.push_back(kHex[c & 0x0FU]);
        }
    }
    return out;
}

struct WinHttpFetchResult {
    bool ok{false};
    int status_code{0};
    std::string body;
    std::string error;
};

inline WinHttpFetchResult winhttp_get_https(std::string_view host,
                                            std::string_view path_and_query,
                                            size_t max_bytes = 262144U,
                                            DWORD timeout_ms = 6000U) {
    WinHttpFetchResult out{};
    const std::wstring whost = utf8_to_wide(host);
    const std::wstring wpath = utf8_to_wide(path_and_query);
    HINTERNET hSession = WinHttpOpen(L"RavenSovereignC20/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS,
                                     0);
    if (!hSession) {
        out.error = "WinHttpOpen fallido";
        return out;
    }
    WinHttpSetTimeouts(hSession, static_cast<int>(timeout_ms), static_cast<int>(timeout_ms),
                       static_cast<int>(timeout_ms), static_cast<int>(timeout_ms));

    HINTERNET hConnect = WinHttpConnect(hSession, whost.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        out.error = "WinHttpConnect fallido";
        return out;
    }
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", wpath.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        out.error = "WinHttpOpenRequest fallido";
        return out;
    }

    const BOOL sent = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                         WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (sent && WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD status_dw = 0;
        DWORD status_sz = sizeof(status_dw);
        WinHttpQueryHeaders(hRequest,
                            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status_dw, &status_sz, WINHTTP_NO_HEADER_INDEX);
        out.status_code = static_cast<int>(status_dw);
        DWORD avail = 0;
        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0 && out.body.size() < max_bytes) {
            const DWORD want = std::min<DWORD>(avail, static_cast<DWORD>(std::min<size_t>(16384U, max_bytes - out.body.size())));
            std::string chunk(want, '\0');
            DWORD read_bytes = 0;
            if (!WinHttpReadData(hRequest, chunk.data(), want, &read_bytes) || read_bytes == 0) break;
            chunk.resize(read_bytes);
            out.body.append(chunk);
        }
        out.ok = (out.status_code >= 200 && out.status_code < 400);
    } else {
        out.error = "Red no disponible o timeout HTTPS";
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return out;
}

inline JsonValue handle_web_search(const JsonValue& payload) {
    const std::string query = payload.value_str("query", payload.value_str("q", ""));
    JsonValue res = JsonValue::make_object();
    res["query"] = query;
    res["on_demand_only"] = true;
    res["background_telemetry"] = false;
    if (query.empty()) {
        res["ok"] = false;
        res["status"] = "EMPTY_QUERY";
        return res;
    }
    const std::string path = "/api/v1/search?q=" + url_encode_ascii(query) + "&format=json";
    // Consulta bajo demanda explicita via DuckDuckGo Instant Answer JSON API
    const std::string ddg_path = "/?q=" + url_encode_ascii(query) + "&format=json&no_html=1&skip_disambig=1";
    const WinHttpFetchResult http = winhttp_get_https("api.duckduckgo.com", ddg_path, 65536U, 4500U);
    if (!http.ok) {
        res["ok"] = false;
        res["status"] = "OFFLINE_OR_TIMEOUT";
        res["http_status"] = static_cast<int64_t>(http.status_code);
        res["error"] = http.error;
        res["results"] = JsonArray{};
        return res;
    }
    res["ok"] = true;
    res["status"] = "WEB_SEARCH_OK";
    res["http_status"] = static_cast<int64_t>(http.status_code);
    res["raw_snippet"] = http.body.substr(0, 1800U);
    return res;
}

inline JsonValue handle_clinical_search(const JsonValue& payload) {
    const std::string query = payload.value_str("query", payload.value_str("q", ""));
    JsonValue res = JsonValue::make_object();
    res["query"] = query;
    res["on_demand_only"] = true;
    if (query.empty()) {
        res["ok"] = false;
        res["status"] = "EMPTY_QUERY";
        return res;
    }
    const std::string path = "/europepmc/webservices/rest/search?query=" + url_encode_ascii(query) +
                             "&format=json&pageSize=3&resultType=core";
    const WinHttpFetchResult http = winhttp_get_https("www.ebi.ac.uk", path, 131072U, 5000U);
    if (!http.ok) {
        res["ok"] = false;
        res["status"] = "OFFLINE_OR_TIMEOUT";
        res["http_status"] = static_cast<int64_t>(http.status_code);
        res["error"] = http.error;
        return res;
    }
    res["ok"] = true;
    res["status"] = "CLINICAL_SEARCH_OK";
    res["http_status"] = static_cast<int64_t>(http.status_code);
    res["raw_snippet"] = http.body.substr(0, 2400U);
    return res;
}

inline JsonValue handle_github_download(const fs::path& repo_root, const JsonValue& payload) {
    const std::string owner = trim_ascii(payload.value_str("owner", ""));
    const std::string repo = trim_ascii(payload.value_str("repo", ""));
    const std::string branch = trim_ascii(payload.value_str("branch", "main"));
    const std::string file_rel = trim_ascii(payload.value_str("file", ""));
    JsonValue res = JsonValue::make_object();
    res["on_demand_only"] = true;
    if (owner.empty() || repo.empty() || file_rel.empty() || file_rel.find("..") != std::string::npos) {
        res["ok"] = false;
        res["status"] = "INVALID_GITHUB_COORDS";
        return res;
    }
    const std::string path = "/" + owner + "/" + repo + "/" + branch + "/" + file_rel;
    const WinHttpFetchResult http = winhttp_get_https("raw.githubusercontent.com", path, 524288U, 6000U);
    if (!http.ok) {
        res["ok"] = false;
        res["status"] = "DOWNLOAD_FAILED_OR_OFFLINE";
        res["http_status"] = static_cast<int64_t>(http.status_code);
        res["error"] = http.error;
        return res;
    }
    const bool save = payload.value_bool("save_to_staging", false);
    if (save) {
        const fs::path dest = repo_root / "06_Data_Engine" / "github_staging" / fs::path(file_rel).filename();
        write_file_atomic_lf(dest, http.body);
        res["saved_path"] = dest.string();
    }
    res["ok"] = true;
    res["status"] = "GITHUB_DOWNLOAD_OK";
    res["bytes"] = static_cast<int64_t>(http.body.size());
    res["preview"] = http.body.substr(0, 1200U);
    return res;
}

} // namespace Raven::Auxiliary
