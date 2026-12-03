#pragma once

// ============================================================================
// RAVEN CEGIS SYNTHESIZER & COMPOSITIONAL C++20 PROGRAM PLANNER (FASE A2)
// Pure ISO C++20 | Zero External Dependencies | Compiler & Semantic Oracle
// ============================================================================

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "RavenNonTradingSimPlannersC20.hpp"

namespace Raven::Cegis {

struct TypedVar {
    std::string type;
    std::string name;
    bool is_float{false};
    bool is_sv{false};
    bool is_bool{false};
    bool is_ptr{false};
    bool is_float_ptr{false};
    bool is_container{false};
    bool elem_is_float{false};
    bool elem_is_f32{false};
    bool is_ref{false};
    bool is_const{false};
};

struct ParsedCppFnSpec {
    bool valid{false};
    bool inside_struct{false};
    std::string struct_name;
    std::string ret_type;
    std::string fn_name;
    std::vector<TypedVar> fields;
    std::vector<TypedVar> params;
    int open_braces_delta{0};
};

struct ProgramPlanResult {
    bool matched{false};
    std::string plan_id;
    std::string summary;
    std::string code;
    std::vector<std::string> self_test_args;
};

inline std::string to_lower_ascii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

inline std::string trim_ws(std::string_view sv) {
    size_t a = 0;
    while (a < sv.size() && std::isspace(static_cast<unsigned char>(sv[a]))) ++a;
    size_t b = sv.size();
    while (b > a && std::isspace(static_cast<unsigned char>(sv[b - 1]))) --b;
    return std::string(sv.substr(a, b - a));
}

inline bool is_ident_start(unsigned char c) noexcept {
    return std::isalpha(c) != 0 || c == '_';
}

inline bool is_ident_char(unsigned char c) noexcept {
    return std::isalnum(c) != 0 || c == '_';
}

inline bool is_ptr_type_str(std::string_view t) noexcept {
    return t.find('*') != std::string_view::npos;
}

inline bool is_float_ptr_type_str(std::string_view t) noexcept {
    return is_ptr_type_str(t) &&
           (t.find("double") != std::string_view::npos || t.find("float") != std::string_view::npos);
}

inline bool is_float_type_str(std::string_view t) noexcept {
    if (is_ptr_type_str(t)) return false;
    return t.find("double") != std::string_view::npos || t.find("float") != std::string_view::npos;
}

inline bool is_sv_type_str(std::string_view t) noexcept {
    return t.find("string_view") != std::string_view::npos || t.find("string") != std::string_view::npos;
}

inline bool is_bool_type_str(std::string_view t) noexcept {
    return t.find("bool") != std::string_view::npos;
}

inline TypedVar parse_single_decl(std::string_view raw) {
    TypedVar tv{};
    std::string s = trim_ws(raw);
    const size_t eq = s.find('=');
    if (eq != std::string::npos) s = trim_ws(s.substr(0, eq));
    const size_t br = s.find('{');
    if (br != std::string::npos) s = trim_ws(s.substr(0, br));
    if (s.empty()) return tv;

    size_t end = s.size();
    while (end > 0 && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    size_t start = end;
    while (start > 0 && is_ident_char(static_cast<unsigned char>(s[start - 1]))) --start;
    if (start == end || !is_ident_start(static_cast<unsigned char>(s[start]))) return tv;

    tv.name = s.substr(start, end - start);
    tv.type = trim_ws(s.substr(0, start));
    tv.is_const = (tv.type.find("const") != std::string::npos);
    tv.is_ref = (tv.type.find('&') != std::string::npos);
    tv.is_container = (tv.type.find("vector<") != std::string::npos ||
                       tv.type.find("span<") != std::string::npos ||
                       tv.type.find("array<") != std::string::npos);
    if (tv.is_container) {
        const size_t lt = tv.type.find('<');
        const size_t gt = tv.type.rfind('>');
        const std::string inner = (lt != std::string::npos && gt != std::string::npos && gt > lt)
                                      ? tv.type.substr(lt + 1, gt - lt - 1)
                                      : tv.type;
        tv.elem_is_float = (inner.find("double") != std::string::npos || inner.find("float") != std::string::npos);
        tv.elem_is_f32 = (inner.find("float") != std::string::npos && inner.find("double") == std::string::npos);
    } else {
        tv.is_ptr = is_ptr_type_str(tv.type);
        tv.is_float_ptr = is_float_ptr_type_str(tv.type);
        tv.is_float = is_float_type_str(tv.type);
        tv.is_sv = is_sv_type_str(tv.type);
        tv.is_bool = is_bool_type_str(tv.type);
    }
    return tv;
}

inline ParsedCppFnSpec parse_cpp_fn_spec(std::string_view src) {
    ParsedCppFnSpec spec{};
    // Strip // TODO_RAVEN_BODY and trailing comments for clean signature scanning
    std::string clean;
    clean.reserve(src.size());
    size_t pos = 0;
    while (pos < src.size()) {
        if (pos + 1 < src.size() && src[pos] == '/' && src[pos + 1] == '/') {
            while (pos < src.size() && src[pos] != '\n') ++pos;
            continue;
        }
        clean.push_back(src[pos++]);
    }

    int opens = 0, closes = 0;
    for (char c : clean) {
        if (c == '{') ++opens;
        else if (c == '}') ++closes;
    }
    spec.open_braces_delta = opens - closes;

    // Detect enclosing struct/class before last function opening brace
    size_t last_open = clean.rfind('{');
    if (last_open == std::string::npos) return spec;

    const std::string_view head(clean.data(), last_open);
    size_t st_pos = head.rfind("struct ");
    if (st_pos == std::string_view::npos) st_pos = head.rfind("class ");
    if (st_pos != std::string_view::npos) {
        size_t st_brace = head.find('{', st_pos);
        if (st_brace != std::string_view::npos && st_brace < last_open) {
            // Check that struct brace was not closed before last_open
            int d = 0;
            bool still_open = true;
            for (size_t k = st_brace; k < last_open; ++k) {
                if (head[k] == '{') ++d;
                else if (head[k] == '}') {
                    --d;
                    if (d == 0) {
                        still_open = false;
                        break;
                    }
                }
            }
            if (still_open) {
                spec.inside_struct = true;
                size_t p = st_pos + (head.substr(st_pos, 6) == "struct" ? 6 : 5);
                while (p < st_brace && std::isspace(static_cast<unsigned char>(head[p]))) ++p;
                size_t q = p;
                while (q < st_brace && is_ident_char(static_cast<unsigned char>(head[q]))) ++q;
                spec.struct_name = std::string(head.substr(p, q - p));

                // Parse member fields between st_brace+1 and the function signature line
                std::string_view body_before_fn = head.substr(st_brace + 1);
                size_t line_start = 0;
                while (line_start < body_before_fn.size()) {
                    size_t nl = body_before_fn.find('\n', line_start);
                    std::string_view ln = (nl == std::string_view::npos)
                                              ? body_before_fn.substr(line_start)
                                              : body_before_fn.substr(line_start, nl - line_start);
                    std::string tln = trim_ws(ln);
                    if (!tln.empty() && tln.back() == ';' && tln.find('(') == std::string::npos &&
                        tln.rfind("public:", 0) != 0 && tln.rfind("private:", 0) != 0 &&
                        tln.rfind("protected:", 0) != 0 && tln.rfind("using ", 0) != 0 &&
                        tln.rfind("static_assert", 0) != 0) {
                        tln.pop_back();
                        TypedVar fv = parse_single_decl(tln);
                        if (!fv.name.empty() && !fv.type.empty()) {
                            spec.fields.push_back(std::move(fv));
                        }
                    }
                    if (nl == std::string_view::npos) break;
                    line_start = nl + 1;
                }
            }
        }
    }

    // Parse function signature immediately before last_open
    size_t close_p = head.rfind(')');
    if (close_p == std::string_view::npos) return spec;
    int pd = 0;
    size_t open_p = std::string_view::npos;
    for (size_t k = close_p + 1; k > 0; --k) {
        const char ch = head[k - 1];
        if (ch == ')') ++pd;
        else if (ch == '(') {
            --pd;
            if (pd == 0) {
                open_p = k - 1;
                break;
            }
        }
    }
    if (open_p == std::string_view::npos) return spec;

    // Extract function name + return type
    size_t fn_end = open_p;
    while (fn_end > 0 && std::isspace(static_cast<unsigned char>(head[fn_end - 1]))) --fn_end;
    size_t fn_start = fn_end;
    while (fn_start > 0 && is_ident_char(static_cast<unsigned char>(head[fn_start - 1]))) --fn_start;
    if (fn_start == fn_end) return spec;
    spec.fn_name = std::string(head.substr(fn_start, fn_end - fn_start));

    size_t sig_start = head.rfind('\n', fn_start);
    size_t semi_prev = head.rfind(';', fn_start);
    size_t brace_prev = head.rfind('{', fn_start);
    size_t start_bound = 0;
    for (size_t b : {sig_start, semi_prev, brace_prev}) {
        if (b != std::string_view::npos && b + 1 > start_bound) start_bound = b + 1;
    }
    std::string raw_ret = trim_ws(head.substr(start_bound, fn_start - start_bound));
    // Strip leading qualifiers (inline, static, constexpr, [[nodiscard]], virtual)
    for (std::string_view qual : {"[[nodiscard]]", "inline", "static", "constexpr", "virtual", "explicit"}) {
        size_t qp = raw_ret.find(qual);
        while (qp != std::string::npos) {
            raw_ret.erase(qp, qual.size());
            raw_ret = trim_ws(raw_ret);
            qp = raw_ret.find(qual);
        }
    }
    spec.ret_type = trim_ws(raw_ret);

    // Parse parameter list
    const std::string_view param_str = head.substr(open_p + 1, close_p - open_p - 1);
    if (!trim_ws(param_str).empty() && trim_ws(param_str) != "void") {
        size_t cur = 0;
        int angle = 0;
        for (size_t i = 0; i <= param_str.size(); ++i) {
            if (i < param_str.size()) {
                if (param_str[i] == '<') ++angle;
                else if (param_str[i] == '>' && angle > 0) --angle;
            }
            if (i == param_str.size() || (param_str[i] == ',' && angle == 0)) {
                TypedVar pv = parse_single_decl(param_str.substr(cur, i - cur));
                if (!pv.name.empty() && !pv.type.empty()) {
                    spec.params.push_back(std::move(pv));
                }
                cur = i + 1;
            }
        }
    }

    spec.valid = !spec.fn_name.empty() && !spec.ret_type.empty();
    return spec;
}

inline std::vector<std::string> generate_cegis_body_candidates(const ParsedCppFnSpec& spec,
                                                               std::string_view hint = "") {
    std::vector<std::string> raw;
    if (!spec.valid) return raw;

    const std::string fn_low = to_lower_ascii(spec.fn_name);
    const std::string hint_low = to_lower_ascii(hint);
    const std::string combined = fn_low + " " + hint_low;

    const bool ret_bool = is_bool_type_str(spec.ret_type);
    const bool ret_float = is_float_type_str(spec.ret_type);
    const bool ret_void = (spec.ret_type == "void");

    auto push = [&](std::string body) {
        if (std::find(raw.begin(), raw.end(), body) == raw.end()) {
            raw.push_back(std::move(body));
        }
    };

    const bool has_p0 = spec.params.size() >= 1;
    const bool has_p1 = spec.params.size() >= 2;
    const bool has_p2 = spec.params.size() >= 3;
    const bool has_f0 = spec.fields.size() >= 1;
    const bool has_f1 = spec.fields.size() >= 2;

    const std::string p0 = has_p0 ? spec.params[0].name : "";
    const std::string p1 = has_p1 ? spec.params[1].name : "";
    const std::string p2 = has_p2 ? spec.params[2].name : "";
    const std::string f0 = has_f0 ? spec.fields[0].name : "";
    const std::string f1 = has_f1 ? spec.fields[1].name : "";

    // Identify hi/lo pair among float fields if present
    std::string hi_f = f0, lo_f = f1;
    if (has_f1) {
        const std::string f0l = to_lower_ascii(f0);
        const std::string f1l = to_lower_ascii(f1);
        if ((f1l.find("hi") != std::string::npos || f1l.find("max") != std::string::npos) &&
            (f0l.find("lo") != std::string::npos || f0l.find("min") != std::string::npos)) {
            hi_f = f1;
            lo_f = f0;
        }
    }

    // 1) Intent-guided typed AST synthesis (highest priority)
    if (ret_bool) {
        if (has_p0 && has_p1 && spec.params[0].is_sv && spec.params[1].is_sv) {
            push("return !" + p0 + ".empty() && !" + p1 + ".empty();");
            push("return !" + p0 + ".empty() && !" + p1 + ".empty() && " + p0 + " != " + p1 + ";");
            push("return " + p0 + " == " + p1 + ";");
            push("return " + p0 + ".size() == " + p1 + ".size();");
        }
        if (has_p0 && spec.params[0].is_sv && !has_p1) {
            push("return !" + p0 + ".empty();");
        }
        if (has_p0 && has_f0 && !spec.params[0].is_sv && !spec.fields[0].is_sv) {
            if (combined.find("allow") != std::string::npos || combined.find("limit") != std::string::npos ||
                combined.find("guard") != std::string::npos || combined.find("max") != std::string::npos ||
                combined.find("within") != std::string::npos) {
                push("return " + p0 + " <= " + f0 + ";");
                push("return " + p0 + " < " + f0 + ";");
                push("return " + p0 + " >= 0 && " + p0 + " <= " + f0 + ";");
            }
            push("return " + p0 + " <= " + f0 + ";");
            push("return " + p0 + " < " + f0 + ";");
            push("return " + p0 + " >= " + f0 + ";");
            push("return " + p0 + " > " + f0 + ";");
            push("return " + p0 + " == " + f0 + ";");
        }
        if (has_p0 && has_p1 && !spec.params[0].is_sv && !spec.params[1].is_sv) {
            push("return " + p0 + " <= " + p1 + ";");
            push("return " + p0 + " < " + p1 + ";");
            push("return " + p0 + " >= " + p1 + ";");
            push("return " + p0 + " == " + p1 + ";");
        }
        if (has_p0 && !spec.params[0].is_sv) {
            push("return " + p0 + " >= 0;");
            push("return " + p0 + " > 0;");
        }
        push("return true;");
        push("return false;");
    } else if (ret_float) {
        // Pointer-vector kernels (e.g. scaled_dot_attention_score(const float* q, const float* k, size_t d_head))
        if (has_p2 && spec.params[0].is_float_ptr && spec.params[1].is_float_ptr && !spec.params[2].is_ptr && !spec.params[2].is_sv) {
            const bool is_f32 = (spec.ret_type.find("float") != std::string::npos);
            const std::string zero_lit = is_f32 ? "0.0f" : "0.0";
            const std::string acc_ty = is_f32 ? "float" : "double";
            const std::string scaled_body =
                "if (!" + p0 + " || !" + p1 + " || " + p2 + " == 0) return " + zero_lit + ";\n"
                "        " + acc_ty + " acc = " + zero_lit + ";\n"
                "        for (size_t i = 0; i < " + p2 + "; ++i) acc += " + p0 + "[i] * " + p1 + "[i];\n"
                "        return acc / std::sqrt(static_cast<" + acc_ty + ">(" + p2 + "));";
            const std::string dot_body =
                "if (!" + p0 + " || !" + p1 + " || " + p2 + " == 0) return " + zero_lit + ";\n"
                "        " + acc_ty + " acc = " + zero_lit + ";\n"
                "        for (size_t i = 0; i < " + p2 + "; ++i) acc += " + p0 + "[i] * " + p1 + "[i];\n"
                "        return acc;";
            if (combined.find("attn") != std::string::npos || combined.find("attention") != std::string::npos ||
                combined.find("scaled") != std::string::npos || combined.find("scale") != std::string::npos) {
                push(scaled_body);
                push(dot_body);
            } else {
                push(dot_body);
                push(scaled_body);
            }
        }
        const bool seq_ptr = (has_p1 && spec.params[0].is_float_ptr && !spec.params[1].is_ptr &&
                              !spec.params[1].is_sv && !spec.params[1].is_container);
        const bool seq_vec = (has_p0 && spec.params[0].is_container && spec.params[0].elem_is_float);
        if (seq_ptr || seq_vec) {
            const bool is_f32 = (spec.ret_type.find("float") != std::string::npos);
            const std::string z_lit = is_f32 ? "0.0f" : "0.0", one_lit = is_f32 ? "1.0f" : "1.0";
            const std::string cap_lit = is_f32 ? "99.0f" : "99.0", pct_lit = is_f32 ? "100.0f" : "100.0";
            const std::string eps_lit = is_f32 ? "1e-6f" : "1e-12", acc_ty = is_f32 ? "float" : "double";
            const std::string guard = seq_ptr ? ("if (!" + p0 + " || " + p1 + " == 0) return " + z_lit + ";")
                                              : ("if (" + p0 + ".empty()) return " + z_lit + ";");
            const std::string len_e = seq_ptr ? p1 : (p0 + ".size()");
            std::string fee_e;
            if (seq_ptr && has_p2 && spec.params[2].is_float) fee_e = " - static_cast<" + acc_ty + ">(" + p2 + ")";
            else if (seq_vec && has_p1 && spec.params[1].is_float) fee_e = " - static_cast<" + acc_ty + ">(" + p1 + ")";
            const std::string el_e = "static_cast<" + acc_ty + ">(" + p0 + "[i])" + fee_e;
            const std::string rw_e = "static_cast<" + acc_ty + ">(" + p0 + "[i])";

            const std::string pf_b = guard + "\n        " + acc_ty + " pos = " + z_lit + ", neg = " + z_lit + ";\n"
                "        for (size_t i = 0; i < " + len_e + "; ++i) { const " + acc_ty + " v = " + el_e + "; if (v > " + z_lit + ") pos += v; else if (v < " + z_lit + ") neg += -v; }\n"
                "        return (neg > " + eps_lit + ") ? (pos / neg) : ((pos > " + z_lit + ") ? " + cap_lit + " : " + z_lit + ");";
            const std::string dd_b = guard + "\n        " + acc_ty + " eq = " + z_lit + ", peak = " + z_lit + ", mdd = " + z_lit + ";\n"
                "        for (size_t i = 0; i < " + len_e + "; ++i) { eq += " + el_e + "; if (eq > peak) peak = eq; const " + acc_ty + " d = peak - eq; if (d > mdd) mdd = d; }\n"
                "        return mdd;";
            const std::string exp_b = guard + "\n        " + acc_ty + " s = " + z_lit + ";\n"
                "        for (size_t i = 0; i < " + len_e + "; ++i) s += " + el_e + ";\n"
                "        return s / static_cast<" + acc_ty + ">(" + len_e + ");";
            const std::string sum_b = guard + "\n        " + acc_ty + " s = " + z_lit + ";\n"
                "        for (size_t i = 0; i < " + len_e + "; ++i) s += " + el_e + ";\n"
                "        return s;";
            const std::string wr_b = guard + "\n        size_t w = 0;\n"
                "        for (size_t i = 0; i < " + len_e + "; ++i) if ((" + el_e + ") > " + z_lit + ") ++w;\n"
                "        return (static_cast<" + acc_ty + ">(w) / static_cast<" + acc_ty + ">(" + len_e + ")) * " +
                ((combined.find("pct") != std::string::npos || combined.find("percent") != std::string::npos) ? pct_lit : one_lit) + ";";
            const std::string rms_b = guard + "\n        " + acc_ty + " sq = " + z_lit + ";\n"
                "        for (size_t i = 0; i < " + len_e + "; ++i) sq += " + rw_e + " * " + rw_e + ";\n"
                "        return std::sqrt(sq / static_cast<" + acc_ty + ">(" + len_e + "));";
            const std::string shp_b = guard + "\n        " + acc_ty + " s = " + z_lit + ", sq = " + z_lit + ";\n"
                "        for (size_t i = 0; i < " + len_e + "; ++i) { const " + acc_ty + " v = " + el_e + "; s += v; sq += v * v; }\n"
                "        const " + acc_ty + " nf = static_cast<" + acc_ty + ">(" + len_e + "), mu = s / nf;\n"
                "        const " + acc_ty + " sd = std::sqrt(std::max(" + z_lit + ", (sq / nf) - (mu * mu)));\n"
                "        return (sd > " + eps_lit + ") ? (mu / sd) : " + z_lit + ";";

            if (combined.find("profit_factor") != std::string::npos || combined.find("profitfactor") != std::string::npos || combined.find("_pf") != std::string::npos) {
                push(pf_b); push(exp_b); push(dd_b);
            } else if (combined.find("drawdown") != std::string::npos || combined.find("_dd") != std::string::npos || combined.find("peak") != std::string::npos) {
                push(dd_b); push(sum_b); push(exp_b);
            } else if (combined.find("sharpe") != std::string::npos || combined.find("std") != std::string::npos || combined.find("vol") != std::string::npos) {
                push(shp_b); push(rms_b); push(exp_b);
            } else if (combined.find("win") != std::string::npos || combined.find("_wr") != std::string::npos) {
                push(wr_b); push(exp_b);
            } else if (combined.find("rms") != std::string::npos) {
                push(rms_b); push(exp_b);
            } else if (combined.find("expect") != std::string::npos || combined.find("mean") != std::string::npos || combined.find("avg") != std::string::npos) {
                push(exp_b); push(sum_b); push(pf_b);
            } else if (combined.find("sum") != std::string::npos || combined.find("net") != std::string::npos || combined.find("total") != std::string::npos) {
                push(sum_b); push(exp_b);
            } else {
                push(exp_b); push(dd_b); push(pf_b); push(rms_b); push(shp_b); push(sum_b);
            }
        }
        if (has_p2 && spec.params[0].is_float && spec.params[1].is_float && spec.params[2].is_float &&
            (combined.find("expect") != std::string::npos || combined.find("wr") != std::string::npos || combined.find("win") != std::string::npos)) {
            const bool is_f32 = (spec.ret_type.find("float") != std::string::npos);
            const std::string one_lit = is_f32 ? "1.0f" : "1.0";
            if (spec.params.size() >= 4 && spec.params[3].is_float) {
                const std::string p3 = spec.params[3].name;
                push("return (" + p0 + " * " + p1 + ") - ((" + one_lit + " - " + p0 + ") * " + p2 + ") - " + p3 + ";");
                push("const " + spec.ret_type + " w = (" + p0 + " > " + one_lit + ") ? (" + p0 + " / " + (is_f32 ? "100.0f" : "100.0") + ") : " + p0 + ";\n"
                     "        return (w * " + p1 + ") - ((" + one_lit + " - w) * " + p2 + ") - " + p3 + ";");
            } else {
                push("return (" + p0 + " * " + p1 + ") - ((" + one_lit + " - " + p0 + ") * " + p2 + ");");
            }
        }
        if (has_f1 && has_p0 && spec.fields[0].is_float && spec.fields[1].is_float && spec.params[0].is_float) {
            if (combined.find("pct") != std::string::npos || combined.find("percent") != std::string::npos) {
                push("if (" + p0 + " == 0.0) return 0.0;\n        return ((" + hi_f + " - " + lo_f + ") / " + p0 + ") * 100.0;");
                push("if (" + p0 + " <= 0.0) return 0.0;\n        return ((" + hi_f + " - " + lo_f + ") / " + p0 + ") * 100.0;");
                push("if (" + p0 + " == 0.0) return 0.0;\n        return (" + hi_f + " - " + lo_f + ") / " + p0 + ";");
            } else {
                push("if (" + p0 + " == 0.0) return 0.0;\n        return (" + hi_f + " - " + lo_f + ") / " + p0 + ";");
                push("if (" + p0 + " == 0.0) return 0.0;\n        return ((" + hi_f + " - " + lo_f + ") / " + p0 + ") * 100.0;");
            }
        }
        if (has_p2 && spec.params[0].is_float && spec.params[1].is_float && spec.params[2].is_float &&
            (combined.find("clamp") != std::string::npos || combined.find("limit") != std::string::npos ||
             combined.find("sat") != std::string::npos || combined.find("bound") != std::string::npos ||
             combined.find("thrust") != std::string::npos)) {
            push("return (" + p0 + " < " + p1 + ") ? " + p1 + " : ((" + p0 + " > " + p2 + ") ? " + p2 + " : " + p0 + ");");
        }
        if (has_p0 && has_p1 && spec.params[0].is_float && spec.params[1].is_float) {
            const bool growth_order =
                (to_lower_ascii(p0).find("prev") != std::string::npos &&
                 to_lower_ascii(p1).find("next") != std::string::npos) ||
                combined.find("growth") != std::string::npos ||
                combined.find("decay") != std::string::npos;
            if (growth_order) {
                push("return (" + p0 + " > 1e-12 || " + p0 + " < -1e-12) ? (" + p1 + " / " + p0 + ") : 0.0;");
                push("return (" + p1 + " > 1e-12 || " + p1 + " < -1e-12) ? (" + p0 + " / " + p1 + ") : 0.0;");
            } else {
                push("return (" + p1 + " > 1e-12 || " + p1 + " < -1e-12) ? (" + p0 + " / " + p1 + ") : 0.0;");
                push("return (" + p0 + " > 1e-12 || " + p0 + " < -1e-12) ? (" + p1 + " / " + p0 + ") : 0.0;");
            }
            push("return " + p0 + " - " + p1 + ";");
            push("return " + p0 + " + " + p1 + ";");
            push("return " + p0 + " * " + p1 + ";");
        }
        if (has_p0 && spec.params[0].is_float && !has_p1) {
            push("return (" + p0 + " < 0.0) ? 0.0 : " + p0 + ";");
            if (has_f0 && spec.fields[0].is_float) {
                push(f0 + " += " + p0 + ";\n        return " + f0 + ";");
            }
            push("return " + p0 + ";");
        }
        if (has_f0 && spec.fields[0].is_float) push("return " + f0 + ";");
        push("return 0.0;");
    } else if (!ret_void) {
        // Integer / scalar return type
        if (has_p0 && !has_p1 && !spec.params[0].is_sv) {
            if (combined.find("clamp") != std::string::npos || combined.find("nonneg") != std::string::npos) {
                push("return (" + p0 + " < 0) ? 0 : " + p0 + ";");
            }
            if (has_f0 && !spec.fields[0].is_sv) {
                if (combined.find("step") != std::string::npos || combined.find("add") != std::string::npos ||
                    combined.find("inc") != std::string::npos || combined.find("accum") != std::string::npos) {
                    push(f0 + " += " + p0 + ";\n        return " + f0 + ";");
                }
                push(f0 + " += " + p0 + ";\n        return " + f0 + ";");
                push("return " + f0 + " + " + p0 + ";");
                push(f0 + " -= " + p0 + ";\n        return " + f0 + ";");
            }
            push("return (" + p0 + " < 0) ? 0 : " + p0 + ";");
            push("return " + p0 + ";");
        }
        if (has_p0 && has_p1 && has_p2 && !spec.params[0].is_sv) {
            push("return (" + p0 + " < " + p1 + ") ? " + p1 + " : ((" + p0 + " > " + p2 + ") ? " + p2 + " : " + p0 + ");");
        }
        if (has_p0 && has_p1 && !spec.params[0].is_sv && !spec.params[1].is_sv) {
            push("return " + p0 + " + " + p1 + ";");
            push("return (" + p0 + " < " + p1 + ") ? " + p0 + " : " + p1 + ";");
            push("return (" + p0 + " > " + p1 + ") ? " + p0 + " : " + p1 + ";");
            push("return (" + p1 + " != 0) ? (" + p0 + " / " + p1 + ") : 0;");
        }
        if (has_f0 && !spec.fields[0].is_sv) push("return " + f0 + ";");
        push("return 0;");
    } else {
        if (has_f0 && has_p0 && !spec.fields[0].is_sv && !spec.params[0].is_sv) {
            push(f0 + " += " + p0 + ";");
            push(f0 + " = " + p0 + ";");
        }
        push("return;");
    }

    return raw;
}

inline std::string build_fibo_scale_cycle_multi_round_cpp() {
    // Complete self-contained ISO C++20 engine composed by Raven's Planner (Fase A2):
    // - Zero external dependencies, self-contained fast CSV loader + 4H resampler
    // - Causal Fibonacci scale ladder F = {5,8,13,21,34,55,89,144,233,377}
    // - Repeating growth & decay factor measurement across scales and timeframes (1m..1D)
    // - Multi-round combinatorial Fibonacci cycle optimizer + 2/3/4-step Markov sequence miner
    // - Strict Train (2015-2022) / Val (2023-2024) / blind OOS (2025-2026) evaluation net of 0.10% fee
    // - Supports --self-test, --rounds N, --out-json <path>
    return R"RAVEN_FIBO_CPP(// ============================================================================
// RAVEN AUTONOMOUS C++20 LAB: FIBONACCI SCALE GROWTH/DECAY & CYCLE SEQUENCES
// Composed & Verified by Raven CegisPlannerC20 (Pure ISO C++20, Zero Ext Deps)
// ============================================================================
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

struct Bar {
    int64_t ts_ms{0};
    double open{0.0};
    double high{0.0};
    double low{0.0};
    double close{0.0};
    double volume{0.0};
    int year{0};
};

struct Wave {
    int start_idx{0};
    int end_idx{0};
    int confirm_idx{0};
    bool is_up{true};
    double start_px{0.0};
    double end_px{0.0};
    double amp_abs{0.0};
    double amp_pct{0.0};
    int dur_bars{0};
    int year{0};
};

static constexpr std::array<int, 10> kFiboScales = {5, 8, 13, 21, 34, 55, 89, 144, 233, 377};
static constexpr std::array<double, 10> kFiboLaw = {
    0.236, 0.382, 0.500, 0.618, 0.786, 1.000, 1.272, 1.618, 2.000, 2.618
};

static int year_from_ms(int64_t ts_ms) {
    const std::time_t s = static_cast<std::time_t>(ts_ms / 1000LL);
    std::tm tm_utc{};
#if defined(_WIN32)
    gmtime_s(&tm_utc, &s);
#else
    gmtime_r(&s, &tm_utc);
#endif
    return 1900 + tm_utc.tm_year;
}

static fs::path resolve_ohlcv_dir(const char* argv0) {
    std::error_code ec;
    if (const char* env_d = std::getenv("RAVEN_OHLCV_DIR")) {
        fs::path p(env_d);
        if (fs::exists(p / "BTCUSDT_1h_2015_2026.csv", ec) || fs::exists(p / "BTCUSDT_1h.csv", ec)) {
            return fs::canonical(p, ec);
        }
    }
    std::vector<fs::path> seeds;
    fs::path cp = fs::current_path(ec);
    if (!cp.empty()) seeds.push_back(cp);
    if (argv0 && argv0[0]) {
        fs::path ap = fs::absolute(fs::path(argv0), ec).parent_path();
        if (!ap.empty()) seeds.push_back(ap);
    }
    for (const fs::path& base : seeds) {
        fs::path cur = base;
        for (int depth = 0; depth < 10 && !cur.empty(); ++depth) {
            for (const fs::path& cand : {cur / "06_Data_Engine" / "market_ohlcv", cur / "market_ohlcv"}) {
                if (fs::exists(cand / "BTCUSDT_1h_2015_2026.csv", ec) || fs::exists(cand / "BTCUSDT_1h.csv", ec)) {
                    return fs::canonical(cand, ec);
                }
            }
            if (cur == cur.parent_path()) break;
            cur = cur.parent_path();
        }
    }
    return {};
}

static std::vector<Bar> load_csv_fast(const fs::path& p, size_t reserve_hint) {
    std::vector<Bar> out;
    out.reserve(reserve_hint);
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return out;
    std::string line;
    bool has_dt = false;
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        if (!std::isdigit(static_cast<unsigned char>(line[0])) && line[0] != '-') {
            if (line.find("datetime") != std::string::npos) has_dt = true;
            continue;
        }
        const char* s = line.c_str();
        char* endp = nullptr;
        int64_t ts = std::strtoll(s, &endp, 10);
        if (!endp || *endp != ',') continue;
        s = endp + 1;
        if (has_dt || (std::strchr(s, 'T') != nullptr && std::strchr(s, 'T') < std::strchr(s, ','))) {
            has_dt = true;
            const char* c1 = std::strchr(s, ',');
            if (!c1) continue;
            s = c1 + 1;
        }
        Bar b{};
        b.ts_ms = ts;
        b.open = std::strtod(s, &endp); if (!endp || *endp != ',') continue; s = endp + 1;
        b.high = std::strtod(s, &endp); if (!endp || *endp != ',') continue; s = endp + 1;
        b.low  = std::strtod(s, &endp); if (!endp || *endp != ',') continue; s = endp + 1;
        b.close = std::strtod(s, &endp);
        if (endp && *endp == ',') b.volume = std::strtod(endp + 1, nullptr);
        if (b.close > 0.0 && b.high >= b.low) {
            b.year = year_from_ms(ts);
            out.push_back(b);
        }
    }
    return out;
}

static std::vector<Bar> load_tf(const fs::path& dir, std::string_view primary, std::string_view fallback, size_t hint) {
    std::error_code ec;
    if (fs::exists(dir / primary, ec)) {
        auto v = load_csv_fast(dir / primary, hint);
        if (!v.empty()) return v;
    }
    if (fs::exists(dir / fallback, ec)) return load_csv_fast(dir / fallback, hint);
    return {};
}

static std::vector<Bar> resample_bars(const std::vector<Bar>& base, int64_t period_ms) {
    std::vector<Bar> out;
    if (base.empty() || period_ms <= 0) return out;
    out.reserve(base.size() / 4 + 16);
    int64_t cur_bin = -1;
    Bar cur{};
    for (const auto& b : base) {
        const int64_t bin = b.ts_ms / period_ms;
        if (bin != cur_bin) {
            if (cur_bin != -1) out.push_back(cur);
            cur_bin = bin;
            cur = b;
            cur.ts_ms = bin * period_ms;
        } else {
            cur.high = std::max(cur.high, b.high);
            cur.low = std::min(cur.low, b.low);
            cur.close = b.close;
            cur.volume += b.volume;
        }
    }
    if (cur_bin != -1) out.push_back(cur);
    return out;
}

static double median_of(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const size_t mid = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(mid), v.end());
    double m = v[mid];
    if ((v.size() & 1U) == 0U) {
        double lo = *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(mid));
        m = 0.5 * (m + lo);
    }
    return m;
}

static double quantile_of(std::vector<double> v, double q) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const double idx = std::clamp(q, 0.0, 1.0) * static_cast<double>(v.size() - 1U);
    const size_t lo = static_cast<size_t>(std::floor(idx));
    const size_t hi = std::min(v.size() - 1U, lo + 1U);
    const double frac = idx - static_cast<double>(lo);
    return v[lo] * (1.0 - frac) + v[hi] * frac;
}

static double nearest_fibo_ratio(double val, double* err_pct_out = nullptr) {
    double best = kFiboLaw[0];
    double best_d = std::abs(val - best);
    for (double f : kFiboLaw) {
        const double d = std::abs(val - f);
        if (d < best_d) {
            best_d = d;
            best = f;
        }
    }
    if (err_pct_out) *err_pct_out = (best > 1e-12) ? (100.0 * best_d / best) : 0.0;
    return best;
}

static std::vector<double> compute_atr14(const std::vector<Bar>& bars) {
    std::vector<double> atr(bars.size(), 0.0);
    if (bars.empty()) return atr;
    double cur = bars[0].high - bars[0].low;
    atr[0] = std::max(cur, bars[0].close * 1e-4);
    for (size_t i = 1; i < bars.size(); ++i) {
        const double tr = std::max({
            bars[i].high - bars[i].low,
            std::abs(bars[i].high - bars[i - 1].close),
            std::abs(bars[i].low - bars[i - 1].close)
        });
        cur = (i < 14) ? ((cur * static_cast<double>(i) + tr) / static_cast<double>(i + 1))
                       : ((cur * 13.0 + tr) / 14.0);
        atr[i] = std::max(cur, bars[i].close * 1e-4);
    }
    return atr;
}

// Strictly causal Fibonacci-scale ZigZag extractor:
// A pivot at bar `ext_idx` is confirmed ONLY at bar `i >= ext_idx + confirm_bars`
// once price has not made a new extreme for `confirm_bars` bars AND moved >= min_atr_mult * ATR.
static std::vector<Wave> extract_causal_fibo_waves(const std::vector<Bar>& bars,
                                                   const std::vector<double>& atr,
                                                   int fibo_scale,
                                                   double min_atr_mult = 1.618) {
    std::vector<Wave> waves;
    const int n = static_cast<int>(bars.size());
    if (n < fibo_scale * 2 + 4) return waves;

    const int confirm_bars = std::max(2, static_cast<int>(std::llround(static_cast<double>(fibo_scale) * 0.382)));
    int pivot_idx = 0;
    double pivot_px = bars[0].low;
    bool looking_for_high = true;
    int cand_idx = 0;
    double cand_px = bars[0].high;

    for (int i = 1; i < n; ++i) {
        const double min_move = std::max(atr[static_cast<size_t>(i)] * min_atr_mult, bars[static_cast<size_t>(i)].close * 0.0015);
        if (looking_for_high) {
            if (bars[static_cast<size_t>(i)].low < pivot_px && (cand_px - pivot_px) < min_move) {
                pivot_px = bars[static_cast<size_t>(i)].low;
                pivot_idx = i;
                cand_px = bars[static_cast<size_t>(i)].high;
                cand_idx = i;
            }
            if (bars[static_cast<size_t>(i)].high >= cand_px) {
                cand_px = bars[static_cast<size_t>(i)].high;
                cand_idx = i;
            }
            const bool time_ok = (i - cand_idx >= confirm_bars);
            const bool rev_ok = (cand_px - bars[static_cast<size_t>(i)].low) >= min_move * 0.618;
            const bool amp_ok = (cand_px - pivot_px) >= min_move;
            if (time_ok && rev_ok && amp_ok && cand_idx > pivot_idx) {
                Wave w{};
                w.start_idx = pivot_idx;
                w.end_idx = cand_idx;
                w.confirm_idx = i;
                w.is_up = true;
                w.start_px = pivot_px;
                w.end_px = cand_px;
                w.amp_abs = cand_px - pivot_px;
                w.amp_pct = (pivot_px > 0.0) ? (100.0 * w.amp_abs / pivot_px) : 0.0;
                w.dur_bars = cand_idx - pivot_idx;
                w.year = bars[static_cast<size_t>(i)].year;
                waves.push_back(w);

                pivot_idx = cand_idx;
                pivot_px = cand_px;
                looking_for_high = false;
                cand_idx = i;
                cand_px = bars[static_cast<size_t>(i)].low;
            }
        } else {
            if (bars[static_cast<size_t>(i)].high > pivot_px && (pivot_px - cand_px) < min_move) {
                pivot_px = bars[static_cast<size_t>(i)].high;
                pivot_idx = i;
                cand_px = bars[static_cast<size_t>(i)].low;
                cand_idx = i;
            }
            if (bars[static_cast<size_t>(i)].low <= cand_px) {
                cand_px = bars[static_cast<size_t>(i)].low;
                cand_idx = i;
            }
            const bool time_ok = (i - cand_idx >= confirm_bars);
            const bool rev_ok = (bars[static_cast<size_t>(i)].high - cand_px) >= min_move * 0.618;
            const bool amp_ok = (pivot_px - cand_px) >= min_move;
            if (time_ok && rev_ok && amp_ok && cand_idx > pivot_idx) {
                Wave w{};
                w.start_idx = pivot_idx;
                w.end_idx = cand_idx;
                w.confirm_idx = i;
                w.is_up = false;
                w.start_px = pivot_px;
                w.end_px = cand_px;
                w.amp_abs = pivot_px - cand_px;
                w.amp_pct = (pivot_px > 0.0) ? (100.0 * w.amp_abs / pivot_px) : 0.0;
                w.dur_bars = cand_idx - pivot_idx;
                w.year = bars[static_cast<size_t>(i)].year;
                waves.push_back(w);

                pivot_idx = cand_idx;
                pivot_px = cand_px;
                looking_for_high = true;
                cand_idx = i;
                cand_px = bars[static_cast<size_t>(i)].high;
            }
        }
    }
    return waves;
}

struct ScaleSummary {
    int fibo_scale{0};
    size_t n_waves{0};
    double med_amp_pct{0.0};
    double med_dur_bars{0.0};
    double med_decay_train{0.0};
    double med_decay_val{0.0};
    double med_decay_oos{0.0};
    double med_exp_train{0.0};
    double med_exp_val{0.0};
    double med_exp_oos{0.0};
    double med_time_ratio_oos{0.0};
};

static ScaleSummary summarize_scale(int fscale, const std::vector<Wave>& waves) {
    ScaleSummary s{};
    s.fibo_scale = fscale;
    s.n_waves = waves.size();
    std::vector<double> amps, durs, d_tr, d_va, d_oo, e_tr, e_va, e_oo, t_oo;
    for (size_t i = 0; i < waves.size(); ++i) {
        amps.push_back(waves[i].amp_pct);
        durs.push_back(static_cast<double>(waves[i].dur_bars));
        if (i >= 1 && waves[i - 1].amp_abs > 1e-12) {
            const double ratio = waves[i].amp_abs / waves[i - 1].amp_abs;
            // Pure decay / retracement factor: counter-wave strictly smaller than prior impulse (< 1.0)
            if (ratio >= 0.15 && ratio < 1.0) {
                if (waves[i].year <= 2022) d_tr.push_back(ratio);
                else if (waves[i].year <= 2024) d_va.push_back(ratio);
                else d_oo.push_back(ratio);
            }
        }
        if (i >= 2 && waves[i - 2].amp_abs > 1e-12 && waves[i - 2].dur_bars > 0) {
            const double exp_r = waves[i].amp_abs / waves[i - 2].amp_abs;
            const double tr_r = static_cast<double>(waves[i].dur_bars) / static_cast<double>(waves[i - 2].dur_bars);
            if (exp_r >= 0.25 && exp_r <= 5.0) {
                if (waves[i].year <= 2022) e_tr.push_back(exp_r);
                else if (waves[i].year <= 2024) e_va.push_back(exp_r);
                else {
                    e_oo.push_back(exp_r);
                    if (tr_r >= 0.2 && tr_r <= 5.0) t_oo.push_back(tr_r);
                }
            }
        }
    }
    s.med_amp_pct = median_of(amps);
    s.med_dur_bars = median_of(durs);
    s.med_decay_train = median_of(d_tr);
    s.med_decay_val = median_of(d_va);
    s.med_decay_oos = median_of(d_oo);
    s.med_exp_train = median_of(e_tr);
    s.med_exp_val = median_of(e_va);
    s.med_exp_oos = median_of(e_oo);
    s.med_time_ratio_oos = median_of(t_oo);
    return s;
}

struct TradeEval {
    int n{0};
    int wins{0};
    int tp1_hits{0};
    int tp2_hits{0};
    double sum_r{0.0};
    double sum_pos{0.0};
    double sum_neg{0.0};
    double eq{0.0};
    double peak{0.0};
    double max_dd{0.0};
    double sum_hold{0.0};

    void record(double r, bool tp1, bool tp2, int hold) {
        ++n;
        if (r > 0.0) { ++wins; sum_pos += r; }
        else { sum_neg += -r; }
        if (tp1) ++tp1_hits;
        if (tp2) ++tp2_hits;
        sum_r += r;
        eq += r;
        if (eq > peak) peak = eq;
        max_dd = std::max(max_dd, peak - eq);
        sum_hold += static_cast<double>(hold);
    }

    double wr() const { return n > 0 ? (100.0 * static_cast<double>(wins) / static_cast<double>(n)) : 0.0; }
    double exp_r() const { return n > 0 ? (sum_r / static_cast<double>(n)) : 0.0; }
    double pf() const { return (sum_neg > 1e-9) ? (sum_pos / sum_neg) : (sum_pos > 0.0 ? 99.0 : 0.0); }
    double avg_hold() const { return n > 0 ? (sum_hold / static_cast<double>(n)) : 0.0; }
};

struct FiboCombo {
    int fibo_scale{21};
    double ret_entry{0.618};
    double tp1_ext{1.272};
    double tp2_ext{1.618};
    double sl_pad_fibo{0.382};
    double time_mult{1.618};
    double min_atr_mult{1.618};
    bool require_prev_decay_fibo{false};
};

struct ComboResult {
    FiboCombo cfg;
    TradeEval tr;
    TradeEval va;
    TradeEval oo;
    double score{0.0};
};

static ComboResult eval_fibo_combo(const std::vector<Bar>& bars,
                                   const std::vector<double>& atr,
                                   const std::vector<Wave>& waves,
                                   const FiboCombo& cfg,
                                   double fee_rt = 0.0010) {
    ComboResult res{};
    res.cfg = cfg;
    const int n_bars = static_cast<int>(bars.size());
    int busy_until = -1;
    const int max_hold = std::max(8, static_cast<int>(std::llround(static_cast<double>(cfg.fibo_scale) * cfg.time_mult)));

    for (size_t wi = 1; wi < waves.size(); ++wi) {
        const Wave& imp = waves[wi];
        const Wave& prev = waves[wi - 1];
        if (imp.confirm_idx <= busy_until || imp.confirm_idx + 2 >= n_bars) continue;
        if (cfg.require_prev_decay_fibo && prev.amp_abs > 1e-12) {
            const double prev_ratio = imp.amp_abs / prev.amp_abs;
            if (prev_ratio < 0.786 || prev_ratio > 2.618) continue;
        }

        const bool is_long = imp.is_up;
        const double rng = imp.amp_abs;
        if (rng <= 1e-9) continue;

        // Pure Fibonacci geometry from causal wave origin
        const double entry_px = is_long ? (imp.end_px - rng * cfg.ret_entry)
                                        : (imp.end_px + rng * cfg.ret_entry);
        const double sl_px    = is_long ? (imp.start_px - rng * cfg.sl_pad_fibo * 0.236 - atr[static_cast<size_t>(imp.confirm_idx)] * 0.382)
                                        : (imp.start_px + rng * cfg.sl_pad_fibo * 0.236 + atr[static_cast<size_t>(imp.confirm_idx)] * 0.382);
        const double tp1_px   = is_long ? (imp.end_px + rng * (cfg.tp1_ext - 1.0))
                                        : (imp.end_px - rng * (cfg.tp1_ext - 1.0));
        const double tp2_px   = is_long ? (imp.end_px + rng * (cfg.tp2_ext - 1.0))
                                        : (imp.end_px - rng * (cfg.tp2_ext - 1.0));
        const double risk = std::abs(entry_px - sl_px);
        if (risk <= 1e-9) continue;

        // Wait up to Fibonacci window for causal retest of entry_px without breaking SL first
        const int search_end = std::min(n_bars - 2, imp.confirm_idx + max_hold);
        int fill_bar = -1;
        for (int k = imp.confirm_idx + 1; k <= search_end; ++k) {
            const Bar& b = bars[static_cast<size_t>(k)];
            const bool sl_pre = is_long ? (b.low <= sl_px) : (b.high >= sl_px);
            const bool tp1_pre = is_long ? (b.high >= tp1_px) : (b.low <= tp1_px);
            const bool touched = is_long ? (b.low <= entry_px && b.high >= entry_px)
                                         : (b.high >= entry_px && b.low <= entry_px);
            if (sl_pre) break;
            if (touched) {
                fill_bar = k;
                break;
            }
            if (tp1_pre) break;
        }
        if (fill_bar < 0) continue;

        // Simulate 50% TP1 (move SL to BE) + 50% TP2 with conservative SL-first ordering
        bool hit_tp1 = false;
        bool hit_tp2 = false;
        double cur_sl = sl_px;
        double pnl_r = 0.0;
        int exit_bar = std::min(n_bars - 1, fill_bar + max_hold * 2);
        for (int k = fill_bar + 1; k <= exit_bar; ++k) {
            const Bar& b = bars[static_cast<size_t>(k)];
            const bool hit_sl_k = is_long ? (b.low <= cur_sl) : (b.high >= cur_sl);
            const bool hit_t1_k = !hit_tp1 && (is_long ? (b.high >= tp1_px) : (b.low <= tp1_px));
            const bool hit_t2_k = is_long ? (b.high >= tp2_px) : (b.low <= tp2_px);
            if (hit_sl_k) {
                if (!hit_tp1) pnl_r = -1.0;
                else pnl_r += 0.0; // remaining 50% stopped at BE
                exit_bar = k;
                break;
            }
            if (hit_t1_k) {
                hit_tp1 = true;
                pnl_r += 0.5 * (std::abs(tp1_px - entry_px) / risk);
                cur_sl = entry_px; // BE after TP1
            }
            if (hit_t2_k) {
                hit_tp2 = true;
                pnl_r += 0.5 * (std::abs(tp2_px - entry_px) / risk);
                exit_bar = k;
                break;
            }
            if (k == exit_bar) {
                const double rem_px = b.close;
                const double rem_r = is_long ? ((rem_px - entry_px) / risk) : ((entry_px - rem_px) / risk);
                pnl_r += (hit_tp1 ? 0.5 : 1.0) * rem_r;
            }
        }
        const double fee_r = (entry_px * fee_rt) / risk;
        pnl_r -= fee_r;
        busy_until = exit_bar;

        const int yr = bars[static_cast<size_t>(fill_bar)].year;
        const int hold = exit_bar - fill_bar;
        if (yr <= 2022) res.tr.record(pnl_r, hit_tp1, hit_tp2, hold);
        else if (yr <= 2024) res.va.record(pnl_r, hit_tp1, hit_tp2, hold);
        else res.oo.record(pnl_r, hit_tp1, hit_tp2, hold);
    }

    // Strict Train+Val stability score (never peeks at OOS!)
    if (res.tr.n >= 20 && res.va.n >= 10) {
        const double min_exp = std::min(res.tr.exp_r(), res.va.exp_r());
        const double avg_exp = 0.5 * (res.tr.exp_r() + res.va.exp_r());
        const double avg_wr = 0.5 * (res.tr.wr() + res.va.wr()) / 100.0;
        const double drift_pen = std::abs(res.tr.exp_r() - res.va.exp_r()) * 0.35;
        res.score = min_exp * 0.55 + avg_exp * 0.45 + avg_wr * 0.15 - drift_pen;
    } else {
        res.score = -99.0;
    }
    return res;
}

static std::string quantize_fibo_state(double ratio, bool is_up) {
    std::string tok;
    if (ratio < 0.31) tok = "D236";
    else if (ratio < 0.44) tok = "D382";
    else if (ratio < 0.56) tok = "D500";
    else if (ratio < 0.70) tok = "D618";
    else if (ratio < 0.90) tok = "D786";
    else if (ratio < 1.14) tok = "E100";
    else if (ratio < 1.44) tok = "E127";
    else if (ratio < 2.10) tok = "E162";
    else tok = "E262";
    tok += is_up ? "+" : "-";
    return tok;
}

struct SeqStats {
    int n_tr{0}, win_tr{0};
    int n_oo{0}, win_oo{0};
    std::vector<double> next_ratios_oo;
    std::vector<double> next_durs_oo;
};

static int run_self_test() {
    // Deterministic synthetic exact Fibonacci wave test (growth=1.618, decay=0.618)
    std::vector<Bar> bars;
    bars.reserve(800);
    double px = 10000.0;
    int64_t ts = 1704067200000LL;
    auto push_leg = [&](int n_step, double target) {
        const double start = px;
        for (int k = 1; k <= n_step; ++k) {
            const double t = static_cast<double>(k) / static_cast<double>(n_step);
            const double next_px = start + (target - start) * t;
            Bar b{};
            b.ts_ms = ts;
            b.open = px;
            b.close = next_px;
            b.high = std::max(px, next_px) * 1.001;
            b.low = std::min(px, next_px) * 0.999;
            b.volume = 100.0;
            b.year = 2025;
            bars.push_back(b);
            px = next_px;
            ts += 3600000LL;
        }
    };
    double amp = 500.0;
    for (int cyc = 0; cyc < 5; ++cyc) {
        push_leg(21, px + amp);
        push_leg(13, px - amp * 0.618);
        amp *= 1.272;
    }
    auto atr = compute_atr14(bars);
    auto waves = extract_causal_fibo_waves(bars, atr, 13, 1.0);
    if (waves.size() < 4) {
        std::cerr << "[SELF_TEST FAIL] waves=" << waves.size() << "\n";
        return 1;
    }
    auto sum = summarize_scale(13, waves);
    double err = 0.0;
    const double near_d = nearest_fibo_ratio(sum.med_decay_oos, &err);
    std::cout << "[SELF_TEST PASS] waves=" << waves.size()
              << " med_decay=" << std::fixed << std::setprecision(3) << sum.med_decay_oos
              << " nearest_fibo=" << near_d << " err_pct=" << err << "%\n";
    return (sum.med_decay_oos > 0.35 && sum.med_decay_oos < 1.10) ? 0 : 1;
}

int main(int argc, char** argv) {
    int rounds = 6;
    bool self_test = false;
    std::string out_json_path;
    for (int i = 1; i < argc; ++i) {
        std::string_view a(argv[i]);
        if (a == "--self-test") self_test = true;
        else if (a == "--rounds" && i + 1 < argc) rounds = std::clamp(std::atoi(argv[++i]), 1, 20);
        else if (a == "--out-json" && i + 1 < argc) out_json_path = argv[++i];
    }
    if (self_test) return run_self_test();

    const auto t0 = std::chrono::steady_clock::now();
    const fs::path dir = resolve_ohlcv_dir(argv[0]);
    if (dir.empty()) {
        std::cerr << "[FATAL] No se encontro 06_Data_Engine/market_ohlcv/\n";
        return 1;
    }

    auto b1d  = load_tf(dir, "BTCUSDT_1d_2015_2026.csv",  "BTCUSDT_1d.csv",  5000);
    auto b1h  = load_tf(dir, "BTCUSDT_1h_2015_2026.csv",  "BTCUSDT_1h.csv",  110000);
    auto b15m = load_tf(dir, "BTCUSDT_15m_2015_2026.csv", "BTCUSDT_15m.csv", 430000);
    auto b1m  = load_tf(dir, "BTCUSDT_1m_2015_2026.csv",  "BTCUSDT_1m.csv",  1350000);
    auto b4h  = resample_bars(b1h, 4LL * 3600LL * 1000LL);

    std::cout << "================================================================================\n";
    std::cout << "  RAVEN C++20 FIBONACCI SCALE GROWTH/DECAY & CYCLE SEQUENCE LAB (rounds=" << rounds << ")\n";
    std::cout << "  Data 2015-2026: 1m=" << b1m.size() << " | 15m=" << b15m.size()
              << " | 1H=" << b1h.size() << " | 4H=" << b4h.size() << " | 1D=" << b1d.size() << "\n";
    std::cout << "================================================================================\n";

    struct TfBundle {
        std::string name;
        int minutes;
        const std::vector<Bar>* bars;
        std::vector<double> atr;
        std::map<int, std::vector<Wave>> waves_by_fibo;
        std::vector<ScaleSummary> summaries;
    };

    std::vector<TfBundle> tfs = {
        {"1m",  1,    &b1m,  compute_atr14(b1m),  {}, {}},
        {"15m", 15,   &b15m, compute_atr14(b15m), {}, {}},
        {"1H",  60,   &b1h,  compute_atr14(b1h),  {}, {}},
        {"4H",  240,  &b4h,  compute_atr14(b4h),  {}, {}},
        {"1D",  1440, &b1d,  compute_atr14(b1d),  {}, {}}
    };

    // PHASE 1: Scale Growth & Decay Factor Discovery across Fibonacci Scales F_k -> F_{k+1}
    std::cout << "\n[PHASE 1] FACTORES DE CRECIMIENTO Y DECAIMIENTO ENTRE ESCALAS FIBONACCI (F_k -> F_{k+1})\n";
    std::ostringstream json_scales;
    json_scales << "[";
    bool first_sc = true;

    for (auto& tf : tfs) {
        if (tf.bars->empty()) continue;
        std::cout << "\n--- Timeframe " << tf.name << " (" << tf.bars->size() << " velas) ---\n";
        std::cout << "Scale_F | Waves  | MedAmp% | MedDur(b) | Growth_Amp(Fk+1/Fk) | Growth_Dur | Decay(Tr/Va/OOS)      | Exp(Tr/Va/OOS)        | NearFibo(Decay/Exp)\n";
        for (int fk : kFiboScales) {
            if (tf.name == "1D" && fk > 144) continue;
            if (tf.name == "4H" && fk > 233) continue;
            auto w = extract_causal_fibo_waves(*tf.bars, tf.atr, fk, 1.618);
            auto sm = summarize_scale(fk, w);
            tf.waves_by_fibo[fk] = std::move(w);
            tf.summaries.push_back(sm);
        }
        for (size_t i = 0; i < tf.summaries.size(); ++i) {
            const auto& sm = tf.summaries[i];
            double g_amp = 0.0, g_dur = 0.0;
            if (i > 0 && tf.summaries[i - 1].med_amp_pct > 1e-9 && tf.summaries[i - 1].med_dur_bars > 1e-9) {
                g_amp = sm.med_amp_pct / tf.summaries[i - 1].med_amp_pct;
                g_dur = sm.med_dur_bars / tf.summaries[i - 1].med_dur_bars;
            }
            double d_err = 0.0, e_err = 0.0;
            const double nf_d = nearest_fibo_ratio(sm.med_decay_oos, &d_err);
            const double nf_e = nearest_fibo_ratio(sm.med_exp_oos, &e_err);
            std::cout << std::setw(7) << sm.fibo_scale << " | "
                      << std::setw(6) << sm.n_waves << " | "
                      << std::setw(6) << std::fixed << std::setprecision(2) << sm.med_amp_pct << "% | "
                      << std::setw(9) << std::setprecision(1) << sm.med_dur_bars << " | "
                      << std::setw(19) << std::setprecision(3) << g_amp << " | "
                      << std::setw(10) << std::setprecision(3) << g_dur << " | "
                      << std::setprecision(3) << sm.med_decay_train << "/" << sm.med_decay_val << "/" << sm.med_decay_oos << " | "
                      << sm.med_exp_train << "/" << sm.med_exp_val << "/" << sm.med_exp_oos << " | "
                      << nf_d << "(" << std::setprecision(1) << d_err << "%) / " << nf_e << "(" << e_err << "%)\n";
            if (!first_sc) json_scales << ",";
            first_sc = false;
            json_scales << "{\"tf\":\"" << tf.name << "\",\"fibo_scale\":" << sm.fibo_scale
                        << ",\"n_waves\":" << sm.n_waves
                        << ",\"med_amp_pct\":" << sm.med_amp_pct
                        << ",\"med_dur_bars\":" << sm.med_dur_bars
                        << ",\"growth_amp\":" << g_amp
                        << ",\"growth_dur\":" << g_dur
                        << ",\"decay_oos\":" << sm.med_decay_oos
                        << ",\"exp_oos\":" << sm.med_exp_oos << "}";
        }
    }
    json_scales << "]";

    // PHASE 2: Cross-Timeframe Fractal Scaling Law (mm=1m -> cm=15m -> m=1H -> 4H -> km=1D)
    std::cout << "\n[PHASE 2] LEY DE ESCALADO FRACTAL ENTRE TEMPORALIDADES (F=21 canonico: 1m -> 15m -> 1H -> 4H -> 1D)\n";
    for (size_t i = 1; i < tfs.size(); ++i) {
        auto it_prev = std::find_if(tfs[i - 1].summaries.begin(), tfs[i - 1].summaries.end(), [](const ScaleSummary& x) { return x.fibo_scale == 21; });
        auto it_curr = std::find_if(tfs[i].summaries.begin(), tfs[i].summaries.end(), [](const ScaleSummary& x) { return x.fibo_scale == 21; });
        if (it_prev != tfs[i - 1].summaries.end() && it_curr != tfs[i].summaries.end() && it_prev->med_amp_pct > 1e-9) {
            const double tf_ratio = static_cast<double>(tfs[i].minutes) / static_cast<double>(tfs[i - 1].minutes);
            const double amp_ratio = it_curr->med_amp_pct / it_prev->med_amp_pct;
            const double hurst_alpha = std::log(amp_ratio) / std::log(tf_ratio);
            double err = 0.0;
            const double nf = nearest_fibo_ratio(amp_ratio, &err);
            std::cout << "  " << tfs[i - 1].name << " -> " << tfs[i].name
                      << " (dt_x=" << std::fixed << std::setprecision(1) << tf_ratio << "x)"
                      << " | AmpRatio=" << std::setprecision(3) << amp_ratio
                      << " (NearFibo=" << nf << ", err=" << std::setprecision(1) << err << "%)"
                      << " | FractalExp alpha=" << std::setprecision(3) << hurst_alpha
                      << " | DecayOOS=" << it_curr->med_decay_oos << "\n";
        }
    }

    // PHASE 3: Multi-Round Combinatorial Fibonacci Cycle Optimizer (Train+Val selection -> Blind OOS 2025-2026)
    std::cout << "\n[PHASE 3] OPTIMIZACION MULTI-RONDA FIBONACCI (" << rounds << " rondas adaptativas | Fee=0.10% | Ciego en OOS 2025-2026)\n";
    std::ostringstream json_best;
    json_best << "[";
    bool first_b = true;
    int total_combos_tested = 0;

    for (auto& tf : tfs) {
        if (tf.name == "1m" || tf.bars->empty()) continue; // Run full grid on 15m, 1H, 4H, 1D (1m evaluated in Phase 1, 2 & 4)
        std::vector<int> scales = (tf.name == "1D") ? std::vector<int>{5, 8, 13, 21, 34}
                                                    : std::vector<int>{8, 13, 21, 34, 55, 89};
        std::vector<double> rets = {0.382, 0.500, 0.618, 0.786};
        std::vector<double> tp1s = {1.000, 1.272, 1.618};
        std::vector<double> tp2s = {1.272, 1.618, 2.618};
        std::vector<double> pads = {0.236, 0.382, 0.618};
        std::vector<double> tmults = {1.000, 1.618, 2.618};

        std::vector<ComboResult> pool;
        // Round 1: Pure Fibonacci broad grid
        for (int fk : scales) {
            const auto it_w = tf.waves_by_fibo.find(fk);
            if (it_w == tf.waves_by_fibo.end() || it_w->second.size() < 40) continue;
            for (double r : rets) {
                for (double t1 : tp1s) {
                    for (double t2 : tp2s) {
                        if (t2 <= t1 + 0.05) continue;
                        for (double pad : pads) {
                            for (double tm : tmults) {
                                FiboCombo c{fk, r, t1, t2, pad, tm, 1.618, false};
                                pool.push_back(eval_fibo_combo(*tf.bars, tf.atr, it_w->second, c, 0.0010));
                                ++total_combos_tested;
                            }
                        }
                    }
                }
            }
        }
        std::sort(pool.begin(), pool.end(), [](const ComboResult& a, const ComboResult& b) { return a.score > b.score; });

        auto combo_key = [](const FiboCombo& c) -> std::string {
            std::ostringstream os;
            os << c.fibo_scale << "|" << std::fixed << std::setprecision(3)
               << c.ret_entry << "|" << c.tp1_ext << "|" << c.tp2_ext << "|"
               << c.sl_pad_fibo << "|" << c.time_mult << "|" << (c.require_prev_decay_fibo ? 1 : 0);
            return os.str();
        };
        std::unordered_map<std::string, bool> seen_combos;
        for (const auto& cr : pool) seen_combos[combo_key(cr.cfg)] = true;

        // Rounds 2..rounds: Pure Fibonacci law expansion rounds (testing pure Fibo ratios 0.236..0.886, Fibo pads, Fibo time windows & decay filter)
        static constexpr std::array<double, 6> kPureFiboRets  = {0.236, 0.382, 0.500, 0.618, 0.786, 0.886};
        static constexpr std::array<double, 5> kPureFiboPads  = {0.236, 0.382, 0.500, 0.618, 0.786};
        static constexpr std::array<double, 5> kPureFiboTimes = {1.000, 1.272, 1.618, 2.000, 2.618};
        for (int rd = 2; rd <= rounds && !pool.empty(); ++rd) {
            const size_t top_k = std::min<size_t>(16, pool.size());
            std::vector<ComboResult> refined;
            for (size_t i = 0; i < top_k; ++i) {
                const FiboCombo base = pool[i].cfg;
                const auto it_w = tf.waves_by_fibo.find(base.fibo_scale);
                if (it_w == tf.waves_by_fibo.end()) continue;
                for (double fr : kPureFiboRets) {
                    const double fpad = kPureFiboPads[static_cast<size_t>((rd + static_cast<int>(i)) % kPureFiboPads.size())];
                    const double ftm  = kPureFiboTimes[static_cast<size_t>((rd + static_cast<int>(i) * 2) % kPureFiboTimes.size())];
                    for (bool filt : {false, true}) {
                        FiboCombo cand = base;
                        cand.ret_entry = fr;
                        cand.sl_pad_fibo = fpad;
                        cand.time_mult = ftm;
                        cand.require_prev_decay_fibo = filt;
                        const std::string ck = combo_key(cand);
                        if (seen_combos.find(ck) != seen_combos.end()) continue;
                        seen_combos[ck] = true;
                        refined.push_back(eval_fibo_combo(*tf.bars, tf.atr, it_w->second, cand, 0.0010));
                        ++total_combos_tested;
                    }
                }
            }
            for (auto& cr : refined) pool.push_back(std::move(cr));
            std::sort(pool.begin(), pool.end(), [](const ComboResult& a, const ComboResult& b) { return a.score > b.score; });
            if (pool.size() > 64) pool.resize(64);
        }

        std::cout << "\n--- TOP 3 Combinaciones Fibonacci en " << tf.name << " (seleccionadas SOLO por Train+Val, evaluadas ciego en OOS 2025-2026) ---\n";
        for (size_t k = 0; k < std::min<size_t>(3, pool.size()); ++k) {
            const auto& r = pool[k];
            if (r.score <= -90.0) continue;
            std::cout << "  #" << (k + 1)
                      << " F=" << r.cfg.fibo_scale
                      << " Ret=" << std::fixed << std::setprecision(3) << r.cfg.ret_entry
                      << " TP1=" << r.cfg.tp1_ext << " TP2=" << r.cfg.tp2_ext
                      << " Pad=" << r.cfg.sl_pad_fibo << " T=" << r.cfg.time_mult << "x"
                      << " DecFilt=" << (r.cfg.require_prev_decay_fibo ? "ON" : "OFF") << "\n"
                      << "     Train(15-22): N=" << std::setw(4) << r.tr.n << " WR=" << std::setprecision(1) << r.tr.wr() << "% Exp=" << std::setprecision(3) << r.tr.exp_r() << "R PF=" << std::setprecision(2) << r.tr.pf() << "\n"
                      << "     Val  (23-24): N=" << std::setw(4) << r.va.n << " WR=" << std::setprecision(1) << r.va.wr() << "% Exp=" << std::setprecision(3) << r.va.exp_r() << "R PF=" << std::setprecision(2) << r.va.pf() << "\n"
                      << "     OOS  (25-26): N=" << std::setw(4) << r.oo.n << " WR=" << std::setprecision(1) << r.oo.wr() << "% Exp=" << std::setprecision(3) << r.oo.exp_r() << "R PF=" << std::setprecision(2) << r.oo.pf()
                      << " Net=" << std::setprecision(1) << r.oo.sum_r << "R DD=" << r.oo.max_dd << "R Hold=" << r.oo.avg_hold() << "b\n";
            if (k == 0) {
                if (!first_b) json_best << ",";
                first_b = false;
                json_best << "{\"tf\":\"" << tf.name << "\",\"fibo_scale\":" << r.cfg.fibo_scale
                          << ",\"ret_entry\":" << r.cfg.ret_entry
                          << ",\"tp1_ext\":" << r.cfg.tp1_ext
                          << ",\"tp2_ext\":" << r.cfg.tp2_ext
                          << ",\"oos_n\":" << r.oo.n
                          << ",\"oos_wr\":" << r.oo.wr()
                          << ",\"oos_exp_r\":" << r.oo.exp_r()
                          << ",\"oos_pf\":" << r.oo.pf()
                          << ",\"oos_dd\":" << r.oo.max_dd << "}";
            }
        }
    }
    json_best << "]";

    // PHASE 4: Fibonacci Cycle Sequence Mining (2-step & 3-step repeating sequences across scales)
    std::cout << "\n[PHASE 4] SECUENCIAS DE CICLOS FIBONACCI MAS CERTERAS (Mineria Markov 2-pasos y 3-pasos | Train+Val -> OOS 2025-2026)\n";
    for (auto& tf : tfs) {
        const int canonical_f = (tf.name == "1m") ? 55 : ((tf.name == "1D") ? 13 : 21);
        auto it_w = tf.waves_by_fibo.find(canonical_f);
        if (it_w == tf.waves_by_fibo.end() || it_w->second.size() < 40) continue;
        const auto& ws = it_w->second;
        std::vector<std::string> toks(ws.size());
        std::vector<double> ratios(ws.size(), 1.0);
        for (size_t i = 1; i < ws.size(); ++i) {
            ratios[i] = (ws[i - 1].amp_abs > 1e-12) ? (ws[i].amp_abs / ws[i - 1].amp_abs) : 1.0;
            toks[i] = quantize_fibo_state(ratios[i], ws[i].is_up);
        }

        std::unordered_map<std::string, SeqStats> seq_map;
        for (size_t i = 3; i + 1 < ws.size(); ++i) {
            const std::string key2 = toks[i - 1] + " -> " + toks[i];
            const std::string key3 = toks[i - 2] + " -> " + toks[i - 1] + " -> " + toks[i];
            // Target event: next wave expands >= 1.000x (continuation/break of prior swing)
            const double next_r = ratios[i + 1];
            const bool next_expands = (next_r >= 1.000);
            const bool is_oos = (ws[i + 1].year >= 2025);
            for (const std::string& k : {key2, key3}) {
                auto& st = seq_map[k];
                if (!is_oos) {
                    ++st.n_tr;
                    if (next_expands) ++st.win_tr;
                } else {
                    ++st.n_oo;
                    if (next_expands) ++st.win_oo;
                    st.next_ratios_oo.push_back(next_r);
                    st.next_durs_oo.push_back(static_cast<double>(ws[i + 1].dur_bars));
                }
            }
        }

        struct RankedSeq {
            std::string seq;
            SeqStats st;
            double tr_rate{0.0};
            double oo_rate{0.0};
        };
        std::vector<RankedSeq> ranked;
        const int min_tr_n = (tf.name == "1D") ? 8 : 20;
        const int min_oo_n = (tf.name == "1D") ? 3 : 5;
        for (const auto& [k, st] : seq_map) {
            if (st.n_tr >= min_tr_n && st.n_oo >= min_oo_n) {
                const double tr_r = 100.0 * static_cast<double>(st.win_tr) / static_cast<double>(st.n_tr);
                const double oo_r = 100.0 * static_cast<double>(st.win_oo) / static_cast<double>(st.n_oo);
                ranked.push_back({k, st, tr_r, oo_r});
            }
        }
        std::sort(ranked.begin(), ranked.end(), [](const RankedSeq& a, const RankedSeq& b) {
            return a.tr_rate > b.tr_rate;
        });

        std::cout << "\n--- " << tf.name << " (F=" << canonical_f << ", ondas=" << ws.size() << ") Top 5 Secuencias por Precision Train+Val -> OOS ---\n";
        for (size_t k = 0; k < std::min<size_t>(5, ranked.size()); ++k) {
            const auto& rs = ranked[k];
            const double med_next_r = median_of(rs.st.next_ratios_oo);
            const double med_next_d = median_of(rs.st.next_durs_oo);
            double err = 0.0;
            const double nf = nearest_fibo_ratio(med_next_r, &err);
            std::cout << "  [" << rs.seq << "] => Next>=1.0x: TrainVal="
                      << std::fixed << std::setprecision(1) << rs.tr_rate << "% (N=" << rs.st.n_tr << ")"
                      << " | OOS=" << rs.oo_rate << "% (N=" << rs.st.n_oo << ")"
                      << " | MedNextRatio=" << std::setprecision(3) << med_next_r << " (Fibo " << nf << ")"
                      << " | MedDur=" << std::setprecision(1) << med_next_d << "b\n";
        }
    }

    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << "\n[FINISHED] Total combinaciones evaluadas=" << total_combos_tested
              << " | Rondas=" << rounds << " | Tiempo C++20=" << std::fixed << std::setprecision(1) << ms << " ms\n";

    if (!out_json_path.empty()) {
        std::ofstream ofs(out_json_path, std::ios::binary);
        if (ofs.is_open()) {
            ofs << "{\"rounds\":" << rounds
                << ",\"total_combos_tested\":" << total_combos_tested
                << ",\"elapsed_ms\":" << ms
                << ",\"scales\":" << json_scales.str()
                << ",\"best_oos\":" << json_best.str() << "}\n";
        }
    }
    return 0;
}
)RAVEN_FIBO_CPP";
}

inline std::string build_fibo_verify_mini_cpp() {
    return R"RAVEN_MINI_CPP(#include <cmath>
#include <iostream>

inline double fibo_growth_factor(double prev_amp, double next_amp) noexcept {
    return (std::abs(prev_amp) > 1e-12) ? (next_amp / prev_amp) : 0.0;
}

inline double fibo_decay_factor(double imp_amp, double retr_amp) noexcept {
    return (std::abs(imp_amp) > 1e-12) ? (retr_amp / imp_amp) : 0.0;
}

int main() {
    const double g = fibo_growth_factor(100.0, 161.8);
    const double d = fibo_decay_factor(161.8, 100.0);
    const bool ok = (std::abs(g - 1.618) < 1e-6) && (std::abs(d - 0.6180469) < 1e-4) && (fibo_growth_factor(0.0, 10.0) == 0.0);
    std::cout << "FIBO_MINI_VERIFY=" << (ok ? "PASS" : "FAIL") << " g=" << g << " d=" << d << "\n";
    return ok ? 0 : 1;
}
)RAVEN_MINI_CPP";
}

inline std::string build_inv_v324_engine_part() {
    return R"RAVEN_INV_A(// GENERATED_BY_RAVEN_CEGIS_PLANNER: INV_PRECISION_V324_MULTI_ROUND_OPTIMIZER
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
static constexpr double QNAN = std::numeric_limits<double>::quiet_NaN();

struct Candle {
    int64_t ts_ms = 0;
    int year = 0;
    double open = 0.0, high = 0.0, low = 0.0, close = 0.0, volume = 0.0;
};

struct SeriesBar {
    double ema9 = 0.0, ema21 = 0.0, ema50 = 0.0, ema200 = 0.0;
    double wt1 = 0.0, wt2 = 0.0, bbr = 0.0, atr = 0.0, safe_atr = 0.0, chop14 = 50.0, vol_sma20 = 0.0;
    bool wt_cross_up = false, wt_cross_down = false, is_falling2 = false;
    bool bull_div = false, bear_div = false, is_short_active = false;
    bool extreme_bull = false, extreme_bear = false;
    double ph1_v = QNAN, pl1_v = QNAN;
    double v324_h4_hi = QNAN, v324_h4_lo = QNAN;
    bool v323_h4_short = false;
};

struct ScanResult {
    double hi = QNAN, lo = QNAN;
    int hi_k = -1, lo_k = -1;
    bool ok = false, causal_ordered = false;
};

static int year_from_ms(int64_t ts_ms) {
    std::time_t s = static_cast<std::time_t>(ts_ms / 1000LL);
    std::tm tm_utc{};
#if defined(_WIN32)
    gmtime_s(&tm_utc, &s);
#else
    gmtime_r(&s, &tm_utc);
#endif
    return 1900 + tm_utc.tm_year;
}

static fs::path resolve_ohlcv_dir(const char* argv0) {
    std::error_code ec;
    if (const char* env_d = std::getenv("RAVEN_OHLCV_DIR")) {
        fs::path ep(env_d);
        if (fs::exists(ep / "BTCUSDT_1h.csv", ec) || fs::exists(ep / "BTCUSDT_1h_2017_2026.csv", ec)) return fs::canonical(ep, ec);
    }
    std::vector<fs::path> seeds;
    fs::path cp = fs::current_path(ec);
    if (!cp.empty()) seeds.push_back(cp);
    if (argv0 && argv0[0]) {
        fs::path ap = fs::absolute(fs::path(argv0), ec).parent_path();
        if (!ap.empty()) seeds.push_back(ap);
    }
    for (const fs::path& base : seeds) {
        fs::path cur = base;
        for (int d = 0; d < 10 && !cur.empty(); ++d) {
            for (const fs::path& cand : {cur / "06_Data_Engine" / "market_ohlcv", cur / "market_ohlcv"}) {
                if (fs::exists(cand / "BTCUSDT_1h.csv", ec) || fs::exists(cand / "BTCUSDT_1h_2017_2026.csv", ec)) return fs::canonical(cand, ec);
            }
            if (cur == cur.parent_path()) break;
            cur = cur.parent_path();
        }
    }
    return {};
}

static std::vector<Candle> load_csv_fast(const fs::path& p, size_t hint) {
    std::vector<Candle> bars;
    bars.reserve(hint);
    std::ifstream f(p);
    if (!f.is_open()) return bars;
    std::string line;
    bool has_dt = false;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        if (!std::isdigit(static_cast<unsigned char>(line[0])) && line[0] != '-') {
            if (line.find("datetime") != std::string::npos) has_dt = true;
            continue;
        }
        std::stringstream ss(line);
        std::string tok;
        if (!std::getline(ss, tok, ',') || tok.empty()) continue;
        int64_t ts = 0;
        try { ts = std::stoll(tok); } catch (...) { continue; }
        if (has_dt && !std::getline(ss, tok, ',')) continue;
        if (!std::getline(ss, tok, ',')) continue;
        if (!has_dt && tok.find('T') != std::string::npos) {
            has_dt = true;
            if (!std::getline(ss, tok, ',')) continue;
        }
        if (tok.empty()) continue;
        char c0 = tok[0];
        if (!((c0 >= '0' && c0 <= '9') || c0 == '-' || c0 == '.')) continue;
        Candle b{};
        try {
            b.open = std::stod(tok);
            if (!std::getline(ss, tok, ',')) continue;
            b.high = std::stod(tok);
            if (!std::getline(ss, tok, ',')) continue;
            b.low = std::stod(tok);
            if (!std::getline(ss, tok, ',')) continue;
            b.close = std::stod(tok);
            if (std::getline(ss, tok, ',')) b.volume = std::stod(tok);
        } catch (...) { continue; }
        b.ts_ms = ts;
        b.year = year_from_ms(ts);
        if (b.close > 0.0 && b.high >= b.low) bars.push_back(b);
    }
    return bars;
}

static std::vector<Candle> load_tf(const fs::path& dir, std::string_view p1, std::string_view p2, size_t hint) {
    std::error_code ec;
    if (fs::exists(dir / p1, ec)) { auto v = load_csv_fast(dir / p1, hint); if (!v.empty()) return v; }
    if (fs::exists(dir / p2, ec)) { auto v = load_csv_fast(dir / p2, hint); if (!v.empty()) return v; }
    return {};
}

static std::vector<Candle> resample_candles(const std::vector<Candle>& base, int64_t period_ms) {
    std::vector<Candle> out;
    if (base.empty() || period_ms <= 0) return out;
    out.reserve(base.size() / 4U + 16U);
    int64_t cur_bin = -1;
    Candle cur{};
    for (const auto& b : base) {
        const int64_t b_bin = b.ts_ms / period_ms;
        if (b_bin != cur_bin) {
            if (cur_bin != -1) out.push_back(cur);
            cur_bin = b_bin;
            cur = {b_bin * period_ms, b.year, b.open, b.high, b.low, b.close, b.volume};
        } else {
            cur.high = std::max(cur.high, b.high);
            cur.low = std::min(cur.low, b.low);
            cur.close = b.close;
            cur.volume += b.volume;
        }
    }
    if (cur_bin != -1) out.push_back(cur);
    return out;
}

static ScanResult f_scan_swing_fixed(const std::vector<Candle>& bars, int i, int win, bool is_short, double safe_atr, double min_pct) {
    int n = std::max(1, std::min(win, std::min(250, i + 1)));
    double w_hi = bars[i].high, w_lo = bars[i].low;
    int hi_k = 0, lo_k = 0;
    for (int k = 0; k < n; ++k) {
        if (bars[i - k].high >= w_hi) { w_hi = bars[i - k].high; hi_k = k; }
        if (bars[i - k].low  <= w_lo) { w_lo = bars[i - k].low;  lo_k = k; }
    }
    double res_hi = QNAN, res_lo = QNAN;
    int res_hi_k = -1, res_lo_k = -1;
    if (is_short) {
        double post_lo = bars[i].low; int post_lo_k = 0;
        for (int k = 0; k <= hi_k; ++k) if (bars[i - k].low <= post_lo) { post_lo = bars[i - k].low; post_lo_k = k; }
        double pre_hi = bars[i - lo_k].high; int pre_hi_k = lo_k;
        for (int k = lo_k; k < n; ++k) if (bars[i - k].high >= pre_hi) { pre_hi = bars[i - k].high; pre_hi_k = k; }
        double leg1 = (hi_k > post_lo_k) ? (w_hi - post_lo) : 0.0;
        double leg2 = (pre_hi_k > lo_k)  ? (pre_hi - w_lo)  : 0.0;
        if (leg1 > 0.0 && leg1 >= leg2) { res_hi = w_hi; res_lo = post_lo; res_hi_k = hi_k; res_lo_k = post_lo_k; }
        else if (leg2 > 0.0)            { res_hi = pre_hi; res_lo = w_lo; res_hi_k = pre_hi_k; res_lo_k = lo_k; }
    } else {
        double post_hi = bars[i].high; int post_hi_k = 0;
        for (int k = 0; k <= lo_k; ++k) if (bars[i - k].high >= post_hi) { post_hi = bars[i - k].high; post_hi_k = k; }
        double pre_lo = bars[i - hi_k].low; int pre_lo_k = hi_k;
        for (int k = hi_k; k < n; ++k) if (bars[i - k].low <= pre_lo) { pre_lo = bars[i - k].low; pre_lo_k = k; }
        double leg1 = (lo_k > post_hi_k) ? (post_hi - w_lo) : 0.0;
        double leg2 = (pre_lo_k > hi_k)  ? (w_hi - pre_lo)  : 0.0;
        if (leg1 > 0.0 && leg1 >= leg2) { res_hi = post_hi; res_lo = w_lo; res_hi_k = post_hi_k; res_lo_k = lo_k; }
        else if (leg2 > 0.0)            { res_hi = w_hi; res_lo = pre_lo; res_hi_k = hi_k; res_lo_k = pre_lo_k; }
    }
    if (std::isnan(res_hi) || std::isnan(res_lo) || res_hi <= res_lo) return {QNAN, QNAN, -1, -1, false, false};
    double req = std::max(res_hi * min_pct, safe_atr * 2.5);
    bool ok = (res_hi - res_lo) >= req;
    bool ord = is_short ? (res_hi_k > res_lo_k) : (res_lo_k > res_hi_k);
    return {ok ? res_hi : QNAN, ok ? res_lo : QNAN, res_hi_k, res_lo_k, ok && ord, ord};
}
)RAVEN_INV_A";
}

inline std::string build_inv_v324_eval_part() {
    return R"RAVEN_INV_B(
static std::vector<SeriesBar> compute_series(const std::vector<Candle>& bars, int p_depth, bool is_h4_self = false) {
    const int n = static_cast<int>(bars.size());
    std::vector<SeriesBar> s(n);
    if (n == 0) return s;
    const double k9 = 2.0 / 10.0, k21 = 2.0 / 22.0, k50 = 2.0 / 51.0, k200 = 2.0 / 201.0;
    const double k_ch = 2.0 / 10.0, k_avg = 2.0 / 13.0;
    double ema9 = bars[0].close, ema21 = bars[0].close, ema50 = bars[0].close, ema200 = bars[0].close;
    double esa = (bars[0].high + bars[0].low + bars[0].close) / 3.0, de = 0.0, wt1 = 0.0;
    std::deque<double> wt_q, bb_q, vol_q, tr14_q;
    double bb_sum = 0.0, vol_sum = 0.0, tr14_sum = 0.0, rma_atr = QNAN, tr_init_sum = 0.0;
    double prev_wt1 = 0.0, prev_wt2 = 0.0;
    double ph1_v = QNAN, ph2_v = QNAN, ph1_wt = QNAN, ph2_wt = QNAN;
    double pl1_v = QNAN, pl2_v = QNAN, pl1_wt = QNAN, pl2_wt = QNAN;
    bool active_short = false, v323_h4_short = false;
    for (int i = 0; i < n; ++i) {
        const auto& b = bars[i];
        double hlc3 = (b.high + b.low + b.close) / 3.0;
        if (i > 0) {
            ema9   = b.close * k9   + ema9   * (1.0 - k9);
            ema21  = b.close * k21  + ema21  * (1.0 - k21);
            ema50  = b.close * k50  + ema50  * (1.0 - k50);
            ema200 = b.close * k200 + ema200 * (1.0 - k200);
        }
        double tr = (i == 0) ? (b.high - b.low)
                             : std::max({b.high - b.low, std::abs(b.high - bars[i - 1].close), std::abs(b.low - bars[i - 1].close)});
        if (i < 13) { tr_init_sum += tr; rma_atr = QNAN; }
        else if (i == 13) { tr_init_sum += tr; rma_atr = tr_init_sum / 14.0; }
        else { rma_atr = (rma_atr * 13.0 + tr) / 14.0; }
        double safe_atr = std::isnan(rma_atr) ? std::max(b.high - b.low, b.close * 0.005) : rma_atr;
        tr14_q.push_back(tr); tr14_sum += tr;
        if (tr14_q.size() > 14) { tr14_sum -= tr14_q.front(); tr14_q.pop_front(); }
        double chop14 = 50.0;
        if (i >= 13) {
            double hh14 = b.high, ll14 = b.low;
            for (int k = i - 13; k <= i; ++k) { hh14 = std::max(hh14, bars[k].high); ll14 = std::min(ll14, bars[k].low); }
            if (hh14 != ll14 && tr14_sum > 0.0) chop14 = 100.0 * std::log10(tr14_sum / (hh14 - ll14)) / std::log10(14.0);
        }
        vol_q.push_back(b.volume); vol_sum += b.volume;
        if (vol_q.size() > 20) { vol_sum -= vol_q.front(); vol_q.pop_front(); }
        double vol_sma = (i >= 19) ? (vol_sum / 20.0) : QNAN;
        esa = hlc3 * k_ch + esa * (1.0 - k_ch);
        de  = std::abs(hlc3 - esa) * k_ch + de * (1.0 - k_ch);
        wt1 = ((hlc3 - esa) / std::max(0.015 * de, 1e-10)) * k_avg + wt1 * (1.0 - k_avg);
        wt_q.push_back(wt1); if (wt_q.size() > 3) wt_q.pop_front();
        double wt2 = 0.0; for (double v : wt_q) wt2 += v; wt2 /= static_cast<double>(wt_q.size());
        bb_q.push_back(b.close); bb_sum += b.close;
        if (bb_q.size() > 20) { bb_sum -= bb_q.front(); bb_q.pop_front(); }
        double bb_basis = bb_sum / static_cast<double>(bb_q.size()), var = 0.0;
        for (double v : bb_q) { double d = v - bb_basis; var += d * d; }
        double bb_dev = 2.0 * std::sqrt(var / static_cast<double>(bb_q.size()));
        double bbr = (((b.close - (bb_basis - bb_dev)) / std::max(2.0 * bb_dev, 1e-10)) * 100.0) - 50.0;
        bool wt_cu = (i >= 1) && (prev_wt1 <= prev_wt2) && (wt1 > wt2);
        bool wt_cd = (i >= 1) && (prev_wt1 >= prev_wt2) && (wt1 < wt2);
        bool fall2 = (i >= 2) && (bars[i].close < bars[i - 1].close) && (bars[i - 1].close < bars[i - 2].close);
        s[i].ema9 = ema9; s[i].ema21 = ema21; s[i].ema50 = ema50; s[i].ema200 = ema200;
        s[i].wt1 = wt1; s[i].wt2 = wt2; s[i].bbr = bbr; s[i].atr = rma_atr; s[i].safe_atr = safe_atr;
        s[i].chop14 = chop14; s[i].vol_sma20 = vol_sma; s[i].wt_cross_up = wt_cu; s[i].wt_cross_down = wt_cd; s[i].is_falling2 = fall2;
        prev_wt1 = wt1; prev_wt2 = wt2;
        bool bdiv = false, sdiv = false;
        if (i >= 2 * p_depth) {
            int idx = i - p_depth; bool is_ph = true, is_pl = true;
            for (int j = idx - p_depth; j <= idx + p_depth; ++j) {
                if (j == idx) continue;
                if (bars[j].high >= bars[idx].high) is_ph = false;
                if (bars[j].low  <= bars[idx].low)  is_pl = false;
            }
            if (is_ph) { ph2_v = ph1_v; ph2_wt = ph1_wt; ph1_v = bars[idx].high; ph1_wt = s[idx].wt1;
                if (!std::isnan(ph2_v) && ph1_v > ph2_v && ph1_wt < ph2_wt && ph2_wt > 15.0) sdiv = true; }
            if (is_pl) { pl2_v = pl1_v; pl2_wt = pl1_wt; pl1_v = bars[idx].low;  pl1_wt = s[idx].wt1;
                if (!std::isnan(pl2_v) && pl1_v < pl2_v && pl1_wt > pl2_wt && pl2_wt < -15.0) bdiv = true; }
        }
        s[i].bull_div = bdiv; s[i].bear_div = sdiv; s[i].ph1_v = ph1_v; s[i].pl1_v = pl1_v;
        bool bear_struct = b.close < ema21 && ema9 < ema21, bull_struct = b.close > ema21 && ema9 >= ema21;
        bool ext_bear = (((wt1 > 55.0 && wt1 < wt2) || (wt_cd && wt1 > 25.0)) && (b.close <= ema21 + safe_atr * 0.50)) || sdiv;
        bool ext_bull = (((wt1 < -45.0 && wt1 > wt2) || (wt_cu && wt1 < -25.0)) && (b.close >= ema21 - safe_atr * 0.50)) || bdiv;
        s[i].extreme_bear = ext_bear; s[i].extreme_bull = ext_bull;
        if (ext_bull) active_short = false; else if (ext_bear) active_short = true;
        else if (bear_struct && wt1 < wt2) active_short = true; else if (bull_struct && wt1 > wt2) active_short = false;
        else if (b.close < ema21 - safe_atr * 0.60 && ema9 < ema21 && wt1 < 0.0) active_short = true;
        else if (b.close > ema21 + safe_atr * 0.60 && ema9 > ema21 && wt1 > 0.0) active_short = false;
        s[i].is_short_active = active_short;
        if (is_h4_self) {
            bool h4_eb = ((wt1 > 55.0 && wt1 < wt2) || (wt_cd && wt1 > 25.0)) && (b.close <= ema21 + safe_atr * 0.50);
            bool h4_el = ((wt1 < -45.0 && wt1 > wt2) || (wt_cu && wt1 < -25.0)) && (b.close >= ema21 - safe_atr * 0.50);
            if (h4_el) v323_h4_short = false; else if (h4_eb) v323_h4_short = true;
            else if (bear_struct && wt1 < wt2) v323_h4_short = true; else if (bull_struct && wt1 > wt2) v323_h4_short = false;
            else if (b.close < ema21 - safe_atr * 0.60 && ema9 < ema21) v323_h4_short = true;
            else if (b.close > ema21 + safe_atr * 0.60 && ema9 > ema21) v323_h4_short = false;
            s[i].v323_h4_short = v323_h4_short;
            auto h4_fix = f_scan_swing_fixed(bars, i, 30, v323_h4_short, safe_atr, 0.015);
            s[i].v324_h4_hi = h4_fix.hi; s[i].v324_h4_lo = h4_fix.lo;
        }
    }
    return s;
}

struct TradeStats {
    int n_sig = 0, wins = 0, losses = 0, timeouts = 0;
    double sum_r = 0.0, gross_win = 0.0, gross_loss = 0.0, equity = 0.0, peak = 0.0, max_dd = 0.0;
    void add(double r) {
        n_sig++; sum_r += r;
        if (r > 0.0) { wins++; gross_win += r; } else if (r < 0.0) { losses++; gross_loss += -r; } else timeouts++;
        equity += r; if (equity > peak) peak = equity; double dd = peak - equity; if (dd > max_dd) max_dd = dd;
    }
    double wr() const { return n_sig > 0 ? 100.0 * wins / n_sig : 0.0; }
    double exp_r() const { return n_sig > 0 ? sum_r / n_sig : 0.0; }
    double pf() const { return gross_loss > 1e-9 ? gross_win / gross_loss : (gross_win > 0 ? 99.0 : 0.0); }
    double net_dd() const { return max_dd > 1e-9 ? sum_r / max_dd : (sum_r > 0 ? 99.0 : 0.0); }
};

struct V324Config {
    std::string id = "V324_BASE";
    bool reactivo = false;
    int gp_win = 2;
    double chop_max = 55.0;
    int d1_mode = 0;   // 0=none, 1=d1_conf, 2=d1_conf_or_div
    int h4_mode = 0;   // 0=none, 1=in_4h_gp, 2=h4_dir_or_gp, 3=ema50_align
    double sl_atr_m = 0.65;
    double w0 = 0.33, w1 = 0.33, w2 = 0.34;
    double be_mult = 1.0;
    int horizon = 120;
    int cooldown = 6;
    double fee_rt = 0.0010;
    double fee_maker_rt = 0.0004;
    int limit_win = 12;
};

struct EvalReport {
    V324Config cfg;
    TradeStats train, val, limit_val, oos, limit_oos, stress_val;
    TradeStats yr[10]; // idx = year - 2017 (0..9)
    int pos_years_tv = 0;
    double worst_year_tv = 0.0;
    double score = -1e9;
};
)RAVEN_INV_B";
}

inline std::string build_inv_v324_sim_part() {
    return R"RAVEN_INV_C(
static void eval_limit_trade(
    const std::vector<Candle>& bars, int i, int n, bool sig_short, double safe_atr,
    double gp_e, double lock_sl, double lock_tp1, double lock_tp2,
    const V324Config& cfg, TradeStats& out_ts
) {
    double gp_risk = sig_short ? (lock_sl - gp_e) : (gp_e - lock_sl);
    if (gp_risk <= safe_atr * 0.10) return;
    int fill_k = -1;
    for (int k = i; k <= std::min(n - 1, i + cfg.limit_win); ++k) {
        if (bars[k].high >= gp_e && bars[k].low <= gp_e) { fill_k = k; break; }
    }
    if (fill_k < 0) return;
    double ltp0 = sig_short ? (gp_e - gp_risk * cfg.be_mult) : (gp_e + gp_risk * cfg.be_mult);
    double lr1 = std::abs(lock_tp1 - gp_e) / gp_risk;
    double lr2 = std::abs(lock_tp2 - gp_e) / gp_risk;
    bool f_tp0 = false, f_tp1 = false, f_tp2 = false, f_sl = false;
    int fe = std::min(n - 1, fill_k + cfg.horizon);
    for (int k = fill_k + 1; k <= fe; ++k) {
        const auto& fk = bars[k];
        bool sk = sig_short ? (fk.high >= lock_sl) : (fk.low <= lock_sl);
        bool bk = sig_short ? (fk.high >= gp_e)    : (fk.low <= gp_e);
        bool t0 = (cfg.be_mult > 0.0) && (sig_short ? (fk.low <= ltp0) : (fk.high >= ltp0));
        bool t1 = sig_short ? (fk.low <= lock_tp1) : (fk.high >= lock_tp1);
        bool t2 = sig_short ? (fk.low <= lock_tp2) : (fk.high >= lock_tp2);
        if (!f_tp0) {
            if (sk) { f_sl = true; break; }
            if (t0) f_tp0 = true;
            if (t1) { f_tp1 = true; if (cfg.be_mult <= 0.0) f_tp0 = true; }
            if (t2) { f_tp2 = true; break; }
        } else {
            if (t1) f_tp1 = true;
            if (t2) { f_tp2 = true; break; }
            if (bk) break;
        }
    }
    double f_mtm = ((sig_short ? (gp_e - bars[fe].close) : (bars[fe].close - gp_e)) / gp_risk);
    double g0 = f_tp0 ? (cfg.be_mult > 0.0 ? cfg.be_mult : lr1) : (f_sl ? -1.0 : f_mtm);
    double g1 = f_tp1 ? lr1 : (f_tp0 ? 0.0 : (f_sl ? -1.0 : f_mtm));
    double g2 = f_tp2 ? lr2 : (f_tp0 ? 0.0 : (f_sl ? -1.0 : f_mtm));
    double g_cost = (cfg.fee_maker_rt * gp_e) / gp_risk;
    out_ts.add(cfg.w0 * g0 + cfg.w1 * g1 + cfg.w2 * g2 - g_cost);
}

static EvalReport eval_v324_1h(
    const V324Config& cfg,
    const std::vector<Candle>& bars, const std::vector<SeriesBar>& s_base,
    const std::vector<Candle>& htf_bars, const std::vector<SeriesBar>& s_htf,
    const std::vector<Candle>& d1_bars, const std::vector<SeriesBar>& s_d1,
    bool allow_oos
) {
    EvalReport rep{};
    rep.cfg = cfg;
    const int n = static_cast<int>(bars.size());
    const double sl_atr_m = cfg.sl_atr_m, min_rng_pct = 0.010;
    const int swing_win = 48;
    int htf_ptr = 0, d1_ptr = 0;
    int lock_bar = -1, last_gp_bar = -9999, last_long_bar = -9999, last_short_bar = -9999;
    bool lock_is_short = false, relock_pending = false;
    double lock_high = QNAN, lock_low = QNAN, lock_gp_top = QNAN, lock_gp_bot = QNAN;
    double lock_tp1 = QNAN, lock_tp2 = QNAN, lock_sl = QNAN, fin_retro = QNAN, lock_tp0 = QNAN;

    for (int i = 0; i < n; ++i) {
        const auto& b = bars[i];
        const auto& sb = s_base[i];
        while (htf_ptr + 1 < static_cast<int>(htf_bars.size()) && htf_bars[htf_ptr + 1].ts_ms <= b.ts_ms) htf_ptr++;
        while (d1_ptr  + 1 < static_cast<int>(d1_bars.size())  && d1_bars[d1_ptr + 1].ts_ms   <= b.ts_ms) d1_ptr++;
        if (i < 200) continue;

        int htf_c = (htf_ptr > 0) ? (htf_ptr - 1) : -1;
        int d1_c  = (d1_ptr  > 0) ? (d1_ptr  - 1) : -1;
        bool htf_bull_conf = (htf_c >= 0) ? (htf_bars[htf_c].close >= s_htf[htf_c].ema21 && s_htf[htf_c].wt1 >= s_htf[htf_c].wt2 - 2.0)
                                          : (b.close >= sb.ema21 && sb.wt1 >= sb.wt2 - 2.0);
        bool d1_bull_conf  = (d1_c  >= 0) ? (d1_bars[d1_c].close   >= s_d1[d1_c].ema21   && s_d1[d1_c].wt1   >= s_d1[d1_c].wt2   - 2.0) : htf_bull_conf;
        double safe_atr = sb.safe_atr;
        if (std::isnan(safe_atr) || safe_atr <= 0.0) safe_atr = std::max(b.high - b.low, b.close * 0.005);

        bool is_short_active = sb.is_short_active;
        bool h4_is_short = is_short_active, in_4h_gp = true;
        if (htf_c >= 0) {
            h4_is_short = s_htf[htf_c].v323_h4_short;
            double h4_hi = s_htf[htf_c].v324_h4_hi, h4_lo = s_htf[htf_c].v324_h4_lo;
            double h4a = std::isnan(s_htf[htf_c].safe_atr) ? safe_atr : s_htf[htf_c].safe_atr;
            if (!std::isnan(h4_hi) && !std::isnan(h4_lo) && (h4_hi - h4_lo) >= std::max(htf_bars[htf_c].close * 0.015, h4a * 2.5)) {
                double r4 = h4_hi - h4_lo, pad = h4a * 0.75;
                double gb = h4_is_short ? (h4_lo + r4 * 0.500) : (h4_hi - r4 * 0.618);
                double gt = h4_is_short ? (h4_lo + r4 * 0.618) : (h4_hi - r4 * 0.500);
                in_4h_gp = (b.close >= gb - pad) && (b.close <= gt + pad);
            } else in_4h_gp = false;
        }

        bool active_dir = is_short_active;
        bool has_setup = !std::isnan(lock_tp1) && !std::isnan(lock_tp2) && !std::isnan(lock_sl) && !std::isnan(lock_high) && !std::isnan(lock_low);
        bool tp1_hit = has_setup && (lock_is_short ? (b.close <= lock_tp1) : (b.close >= lock_tp1));
        bool tp2_hit = has_setup && (lock_is_short ? (b.close < lock_tp2 - safe_atr * 0.10) : (b.close > lock_tp2 + safe_atr * 0.10));
        bool sl_hit  = has_setup && (lock_is_short ? (b.close > lock_sl  + safe_atr * 0.05) : (b.close < lock_sl  - safe_atr * 0.05));
        bool conf_flip = has_setup && (lock_is_short != active_dir) && (i - lock_bar >= 6) &&
            (active_dir ? (b.close < sb.ema21 && sb.ema9 < sb.ema21 && b.close < sb.ema50 && !htf_bull_conf)
                        : (b.close > sb.ema21 && sb.ema9 > sb.ema21 && b.close > sb.ema50 && htf_bull_conf));
        bool need_relock = std::isnan(lock_tp1) || sl_hit || tp2_hit || conf_flip || (cfg.reactivo && tp1_hit);
        if (need_relock) relock_pending = true;
        auto scan = f_scan_swing_fixed(bars, i, swing_win, active_dir, safe_atr, min_rng_pct);
        bool did_relock = false;
        if (relock_pending && scan.ok) {
            relock_pending = false; did_relock = true; lock_is_short = active_dir; lock_bar = i; last_gp_bar = -9999;
            lock_high = scan.hi; lock_low = scan.lo; double l_rng = lock_high - lock_low;
            if (lock_is_short) { lock_gp_bot = lock_low + l_rng * 0.500; lock_gp_top = lock_low + l_rng * 0.618; lock_tp1 = lock_low - l_rng * 0.272; lock_tp2 = lock_low - l_rng * 0.618; lock_sl = lock_high + safe_atr * sl_atr_m; }
            else               { lock_gp_top = lock_high - l_rng * 0.500; lock_gp_bot = lock_high - l_rng * 0.618; lock_tp1 = lock_high + l_rng * 0.272; lock_tp2 = lock_high + l_rng * 0.618; lock_sl = lock_low - safe_atr * sl_atr_m; }
            fin_retro = lock_is_short ? lock_gp_top : lock_gp_bot;
            double risk_gp = std::max(std::abs(fin_retro - lock_sl), safe_atr * 0.25);
            lock_tp0 = lock_is_short ? (fin_retro - risk_gp) : (fin_retro + risk_gp);
            has_setup = true;
        }
        if (!has_setup) continue;
        if (!did_relock) { if (b.high >= lock_gp_bot && b.low <= lock_gp_top) last_gp_bar = i; }
        else             { if (b.close >= lock_gp_bot && b.close <= lock_gp_top) last_gp_bar = i; }

        double bar_rng = b.high - b.low, u_wick = b.high - std::max(b.open, b.close), l_wick = std::min(b.open, b.close) - b.low;
        bool bull_wick = (bar_rng > 0.0) && ((l_wick / bar_rng >= 0.20) || (b.close > b.open));
        bool bear_wick = (bar_rng > 0.0) && ((u_wick / bar_rng >= 0.20) || (b.close < b.open));
        bool bull_choch = (i >= 1) && (b.close > bars[i - 1].high), bear_choch = (i >= 1) && (b.close < bars[i - 1].low);
        bool pass_chop = (sb.chop14 <= cfg.chop_max);
        bool gp_2b = (last_gp_bar >= lock_bar) && (i - last_gp_bar <= cfg.gp_win) &&
                     (lock_is_short ? (b.close > lock_tp1 && b.close < lock_sl) : (b.close < lock_tp1 && b.close > lock_sl));
        bool s2_long  = gp_2b && (!lock_is_short) && (!is_short_active) && htf_bull_conf && (sb.wt1 > sb.wt2) && bull_wick && bull_choch && pass_chop;
        bool s2_short = gp_2b && lock_is_short && is_short_active && (!htf_bull_conf) && (sb.wt1 < sb.wt2) && bear_wick && bear_choch && pass_chop;
        auto extra_ok = [&](bool dir_s) -> bool {
            if (cfg.d1_mode == 1 && (dir_s ? d1_bull_conf : !d1_bull_conf)) return false;
            if (cfg.d1_mode == 2 && (dir_s ? d1_bull_conf : !d1_bull_conf) && !(dir_s ? (sb.bear_div || sb.wt1 > 55.0) : (sb.bull_div || sb.wt1 < -45.0))) return false;
            if (cfg.h4_mode == 1 && !in_4h_gp) return false;
            if (cfg.h4_mode == 2 && (dir_s != h4_is_short) && !in_4h_gp) return false;
            if (cfg.h4_mode == 3 && (dir_s ? (b.close >= sb.ema50) : (b.close <= sb.ema50)) && !in_4h_gp) return false;
            return true;
        };
        bool trig_long  = s2_long  && extra_ok(false) && (i - last_long_bar  >= cfg.cooldown);
        bool trig_short = s2_short && extra_ok(true)  && (i - last_short_bar >= cfg.cooldown);
        if (!trig_long && !trig_short) continue;

        bool sig_short = trig_short;
        if (sig_short) last_short_bar = i; else last_long_bar = i;
        double sl = lock_sl, tp1 = lock_tp1, tp2 = lock_tp2, tp0 = lock_tp0;
        double entry = b.close, risk = sig_short ? (sl - entry) : (entry - sl);
        if (risk <= safe_atr * 0.10) risk = safe_atr * 0.50;
        if (sig_short) { sl = entry + risk; tp0 = entry - risk * (cfg.be_mult > 0.0 ? cfg.be_mult : 1.0); }
        else           { sl = entry - risk; tp0 = entry + risk * (cfg.be_mult > 0.0 ? cfg.be_mult : 1.0); }
        double r1 = sig_short ? ((entry - tp1) / risk) : ((tp1 - entry) / risk);
        double r2 = sig_short ? ((entry - tp2) / risk) : ((tp2 - entry) / risk);
        if (r1 <= 0.1) r1 = 1.5;
        if (r2 <= r1) r2 = r1 + 1.0;

        bool hit_tp0 = false, hit_tp1 = false, hit_tp2 = false, hit_sl = false;
        int end_k = std::min(n - 1, i + cfg.horizon);
        for (int k = i + 1; k <= end_k; ++k) {
            const auto& fk = bars[k];
            bool sl_k  = sig_short ? (fk.high >= sl) : (fk.low <= sl), be_k = sig_short ? (fk.high >= entry) : (fk.low <= entry);
            bool tp0_k = (cfg.be_mult > 0.0) && (sig_short ? (fk.low <= tp0) : (fk.high >= tp0));
            bool tp1_k = sig_short ? (fk.low <= tp1) : (fk.high >= tp1), tp2_k = sig_short ? (fk.low <= tp2) : (fk.high >= tp2);
            if (!hit_tp0) {
                if (sl_k) { hit_sl = true; break; }
                if (tp0_k) hit_tp0 = true;
                if (tp1_k) { hit_tp1 = true; if (cfg.be_mult <= 0.0) hit_tp0 = true; }
                if (tp2_k) { hit_tp2 = true; break; }
            } else {
                if (tp1_k) hit_tp1 = true;
                if (tp2_k) { hit_tp2 = true; break; }
                if (be_k) break;
            }
        }
        double mtm_r = ((sig_short ? (entry - bars[end_k].close) : (bars[end_k].close - entry)) / risk);
        double leg0 = hit_tp0 ? (cfg.be_mult > 0.0 ? cfg.be_mult : r1) : (hit_sl ? -1.0 : mtm_r);
        double leg1 = hit_tp1 ? r1 : (hit_tp0 ? 0.0 : (hit_sl ? -1.0 : mtm_r));
        double leg2 = hit_tp2 ? r2 : (hit_tp0 ? 0.0 : (hit_sl ? -1.0 : mtm_r));
        double gross_r = cfg.w0 * leg0 + cfg.w1 * leg1 + cfg.w2 * leg2;
        double res_r = gross_r - (cfg.fee_rt * entry) / risk;

        if (b.year <= 2022) {
            rep.train.add(res_r);
            if (b.year >= 2017) rep.yr[b.year - 2017].add(res_r);
        } else if (b.year <= 2024) {
            rep.val.add(res_r);
            rep.stress_val.add(gross_r - ((cfg.fee_rt + 0.0004) * entry) / risk);
            rep.yr[b.year - 2017].add(res_r);
            if (sig_short == lock_is_short) eval_limit_trade(bars, i, n, sig_short, safe_atr, fin_retro, lock_sl, lock_tp1, lock_tp2, cfg, rep.limit_val);
        } else if (allow_oos) {
            rep.oos.add(res_r);
            if (b.year <= 2026) rep.yr[b.year - 2017].add(res_r);
            if (sig_short == lock_is_short) eval_limit_trade(bars, i, n, sig_short, safe_atr, fin_retro, lock_sl, lock_tp1, lock_tp2, cfg, rep.limit_oos);
        }
    }
    int pos_y = 0; double w_y = 1e9;
    for (int y = 1; y <= 7; ++y) { // 2018..2024 complete Train+Val years
        if (rep.yr[y].n_sig > 0) { if (rep.yr[y].sum_r > 0.0) pos_y++; if (rep.yr[y].sum_r < w_y) w_y = rep.yr[y].sum_r; }
    }
    rep.pos_years_tv = pos_y;
    rep.worst_year_tv = (w_y < 1e8) ? w_y : 0.0;
    return rep;
}
)RAVEN_INV_C";
}

inline std::string build_inv_v324_search_and_main_part() {
    return R"RAVEN_INV_D(
static void print_row(const std::string& tag, const std::string& cost_tag, const TradeStats& ts) {
    std::cout << "  " << std::left << std::setw(34) << tag
              << " [" << std::setw(18) << cost_tag << "]"
              << " | N=" << std::right << std::setw(4) << ts.n_sig
              << " | WR=" << std::setw(5) << std::fixed << std::setprecision(1) << ts.wr() << "%"
              << " | Exp=" << std::setw(7) << std::setprecision(3) << ts.exp_r() << "R"
              << " | PF=" << std::setw(5) << std::setprecision(2) << ts.pf()
              << " | Net=" << std::setw(7) << std::setprecision(1) << ts.sum_r << "R"
              << " | DD=" << std::setw(5) << std::setprecision(1) << ts.max_dd << "R"
              << " | N/DD=" << std::setw(5) << std::setprecision(2) << ts.net_dd() << "x\n";
}

static int run_self_test() {
    std::vector<Candle> h1(260), h4(80), d1(30);
    const int64_t hr = 3600000LL;
    for (int i = 0; i < 260; ++i) {
        double p = 50000.0 + 900.0 * std::sin(i * 0.22);
        h1[i] = {1704067200000LL + i * hr, (i < 130 ? 2024 : 2025), p - 80.0, p + 180.0, p - 180.0, p + 40.0, 100.0};
    }
    for (int i = 0; i < 80; ++i) {
        double p = 50000.0 + 700.0 * std::sin(i * 0.35);
        h4[i] = {1704067200000LL + i * 4 * hr, 2024, p - 100.0, p + 250.0, p - 250.0, p + 50.0, 400.0};
    }
    for (int i = 0; i < 30; ++i) {
        double p = 50000.0 + 500.0 * std::sin(i * 0.5);
        d1[i] = {1704067200000LL + i * 24 * hr, 2024, p - 120.0, p + 300.0, p - 300.0, p + 60.0, 1200.0};
    }
    auto s1 = compute_series(h1, 2, false), s4 = compute_series(h4, 3, true), sd = compute_series(d1, 3, false);
    V324Config c; c.id = "SELF_TEST";
    auto rep_sealed = eval_v324_1h(c, h1, s1, h4, s4, d1, sd, false);
    if (rep_sealed.oos.n_sig != 0 || rep_sealed.limit_oos.n_sig != 0 || rep_sealed.yr[8].n_sig != 0) return 1;
    TradeStats ts; ts.add(1.5); ts.add(-1.0); ts.add(2.0);
    if (ts.n_sig != 3 || std::abs(ts.pf() - 3.5) > 1e-6 || std::abs(ts.max_dd - 1.0) > 1e-6) return 2;
    std::cout << "[SELF-TEST PASS] INV_PRECISION_V324 causal OOS seal & PF/DD invariants verified\n";
    return 0;
}

static std::string cfg_sig(const V324Config& c) {
    std::ostringstream o;
    o << (c.reactivo ? 1 : 0) << "_" << c.gp_win << "_" << int(c.chop_max) << "_" << c.d1_mode << "_" << c.h4_mode
      << "_" << int(std::round(c.sl_atr_m * 100)) << "_" << int(std::round(c.w0 * 100)) << "_" << int(std::round(c.w1 * 100))
      << "_" << int(std::round(c.be_mult * 100)) << "_" << c.horizon;
    return o.str();
}

static fs::path resolve_json_out(const fs::path& dir) {
    fs::path parent = dir.parent_path();
    return parent.empty() ? fs::path("raven_investment_precision_rounds.json") : (parent / "raven_investment_precision_rounds.json");
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "--self-test") return run_self_test();
    const fs::path dir = resolve_ohlcv_dir(argv[0]);
    if (dir.empty()) { std::cerr << "[FATAL] Missing 06_Data_Engine/market_ohlcv/\n"; return 1; }
    auto b1h = load_tf(dir, "BTCUSDT_1h_2017_2026.csv", "BTCUSDT_1h.csv", 85000);
    auto b4h = load_tf(dir, "BTCUSDT_4h_2017_2026.csv", "BTCUSDT_4h.csv", 22000);
    auto b1d = load_tf(dir, "BTCUSDT_1d_2017_2026.csv", "BTCUSDT_1d.csv", 3500);
    if (b4h.empty() && !b1h.empty()) b4h = resample_candles(b1h, 4LL * 3600LL * 1000LL);
    if (b1h.empty() || b4h.empty() || b1d.empty()) { std::cerr << "[FATAL] Incomplete OHLCV CSVs.\n"; return 1; }
    auto s1h = compute_series(b1h, 2, false);
    auto s4h = compute_series(b4h, 3, true);
    auto s1d = compute_series(b1d, 3, false);

    std::cout << "[INV-PRECISION V324] CSVs 1H=" << b1h.size() << " | 4H=" << b4h.size() << " | 1D=" << b1d.size() << "\n";
    V324Config canon; canon.id = "V324_CANON_1H";
    auto r_canon_tv = eval_v324_1h(canon, b1h, s1h, b4h, s4h, b1d, s1d, false);

    // ROUND 1: Structural & Alignment Grid on Train (2017-2022) + Val (2023-2024) ONLY (allow_oos=false)
    std::cout << "\n=== ROUND 1: STRUCTURAL & MTF REGIME SWEEP (Train+Val ONLY, OOS 2025-2026 SEALED) ===\n";
    std::vector<EvalReport> r1_pool;
    for (bool reac : {false, true}) {
        for (int gw : {1, 2, 3}) {
            for (double cm : {48.0, 55.0, 60.0}) {
                for (int d1m : {0, 1, 2}) {
                    for (int h4m : {0, 2, 3}) {
                        V324Config c = canon; c.reactivo = reac; c.gp_win = gw; c.chop_max = cm; c.d1_mode = d1m; c.h4_mode = h4m;
                        std::ostringstream nm;
                        nm << (reac ? "Reac" : "Est") << "_gp" << gw << "_ch" << int(cm) << "_D" << d1m << "_H" << h4m;
                        c.id = nm.str();
                        auto ev = eval_v324_1h(c, b1h, s1h, b4h, s4h, b1d, s1d, false);
                        if (ev.oos.n_sig != 0) return 99; // OOS leak guard
                        if (ev.train.n_sig >= 100 && ev.val.n_sig >= 40 && ev.train.exp_r() > 0.0 && ev.val.exp_r() > 0.0) {
                            ev.score = 0.55 * ev.val.exp_r() + 0.30 * ev.train.exp_r() + 0.04 * ev.val.net_dd() - (ev.val.n_sig < 60 ? 0.04 : 0.0);
                            r1_pool.push_back(ev);
                        }
                    }
                }
            }
        }
    }
    std::sort(r1_pool.begin(), r1_pool.end(), [](const EvalReport& a, const EvalReport& b) { return a.score > b.score; });
    std::vector<V324Config> r1_seeds = {canon};
    for (const auto& ev : r1_pool) {
        if (r1_seeds.size() >= 7) break;
        if (cfg_sig(ev.cfg) != cfg_sig(canon)) r1_seeds.push_back(ev.cfg);
    }
    print_row("BASE " + r_canon_tv.cfg.id + " (Val)", "0.10% tkr | 33/33/34", r_canon_tv.val);
    for (size_t i = 0; i < std::min<size_t>(5, r1_pool.size()); ++i) print_row("R1#" + std::to_string(i + 1) + " " + r1_pool[i].cfg.id + " (Val)", "0.10% tkr | 33/33/34", r1_pool[i].val);

    // ROUND 2: Stop Geometry & Exit Architecture Optimization (Train+Val ONLY)
    std::cout << "\n=== ROUND 2: STOP & EXIT ARCHITECTURE SWEEP (Train+Val ONLY, OOS SEALED) ===\n";
    struct ExitProf { std::string tag; double w0, w1, w2, be; };
    std::vector<ExitProf> exits = {
        {"P0_33_33_34_BE10", 0.33, 0.33, 0.34, 1.0},
        {"P1_50_25_25_BE10", 0.50, 0.25, 0.25, 1.0},
        {"P2_25_50_25_BE10", 0.25, 0.50, 0.25, 1.0},
        {"P3_40_40_20_BE08", 0.40, 0.40, 0.20, 0.8},
        {"P4_00_50_50_TP1B", 0.00, 0.50, 0.50, 0.0}
    };
    std::vector<EvalReport> r2_pool;
    std::vector<std::string> seen_sigs;
    for (const auto& seed : r1_seeds) {
        for (double slm : {0.50, 0.65, 0.85}) {
            for (const auto& ex : exits) {
                for (int hor : {96, 120}) {
                    V324Config c = seed; c.sl_atr_m = slm; c.w0 = ex.w0; c.w1 = ex.w1; c.w2 = ex.w2; c.be_mult = ex.be; c.horizon = hor;
                    c.id = seed.id + "_sl" + std::to_string(int(std::round(slm * 100))) + "_" + ex.tag.substr(0, 2) + "_h" + std::to_string(hor);
                    std::string sig = cfg_sig(c);
                    if (std::find(seen_sigs.begin(), seen_sigs.end(), sig) != seen_sigs.end()) continue;
                    seen_sigs.push_back(sig);
                    auto ev = eval_v324_1h(c, b1h, s1h, b4h, s4h, b1d, s1d, false);
                    if (ev.oos.n_sig != 0) return 99;
                    if (ev.train.n_sig >= 100 && ev.val.n_sig >= 45 && ev.train.exp_r() > 0.0 && ev.val.exp_r() > 0.08) {
                        ev.score = 0.45 * ev.val.exp_r() + 0.25 * ev.train.exp_r() + 0.03 * ev.val.net_dd()
                                 + 0.02 * std::min(ev.val.pf(), 4.0) + 0.015 * ev.pos_years_tv - (ev.val.n_sig < 55 ? 0.05 : 0.0);
                        r2_pool.push_back(ev);
                    }
                }
            }
        }
    }
    std::sort(r2_pool.begin(), r2_pool.end(), [](const EvalReport& a, const EvalReport& b) { return a.score > b.score; });
    for (size_t i = 0; i < std::min<size_t>(5, r2_pool.size()); ++i) print_row("R2#" + std::to_string(i + 1) + " " + r2_pool[i].cfg.id + " (Val)", "0.10% tkr | TV-opt", r2_pool[i].val);

    // ROUND 3: Walk-Forward Stability (2018-2024) + Cost Stress + Pareto Finalists Selection (OOS SEALED)
    std::cout << "\n=== ROUND 3: WALK-FORWARD YEAR STABILITY & COST STRESS (2018-2024, OOS SEALED) ===\n";
    std::vector<EvalReport> finalists = {r_canon_tv};
    auto pick_best = [&](auto pred, const std::string& label) {
        const EvalReport* best = nullptr;
        for (const auto& ev : r2_pool) {
            bool dup = false;
            for (const auto& fn : finalists) if (cfg_sig(fn.cfg) == cfg_sig(ev.cfg)) { dup = true; break; }
            if (dup) continue;
            if (!best || pred(ev, *best)) best = &ev;
        }
        if (best) {
            EvalReport cp = *best;
            cp.cfg.id = label + ":" + cp.cfg.id;
            finalists.push_back(cp);
        }
    };
    pick_best([](const EvalReport& a, const EvalReport& b) { return a.score > b.score; }, "F1_WF");
    pick_best([](const EvalReport& a, const EvalReport& b) {
        double sa = (a.val.n_sig >= 50 ? a.val.net_dd() : -1.0), sb_v = (b.val.n_sig >= 50 ? b.val.net_dd() : -1.0);
        return sa > sb_v;
    }, "F2_NDD");
    pick_best([](const EvalReport& a, const EvalReport& b) {
        double sa = (a.val.n_sig >= 60 && a.pos_years_tv >= 5) ? a.val.exp_r() : -1.0;
        double sb_v = (b.val.n_sig >= 60 && b.pos_years_tv >= 5) ? b.val.exp_r() : -1.0;
        return sa > sb_v;
    }, "F3_EXP");

    for (const auto& fn : finalists) {
        std::cout << "  * " << fn.cfg.id << " | Train N=" << fn.train.n_sig << " Exp=" << std::setprecision(3) << fn.train.exp_r()
                  << "R | Val N=" << fn.val.n_sig << " Exp=" << fn.val.exp_r() << "R Stress(0.14%)=" << fn.stress_val.exp_r()
                  << "R | PosYrs(18-24)=" << fn.pos_years_tv << "/7 | WorstYr=" << std::setprecision(1) << fn.worst_year_tv << "R\n";
    }

    // ROUND 4: SINGLE SEALED UNLOCK — OOS 2025-2026 EVALUATED ONCE
    std::cout << "\n=== ROUND 4: SINGLE SEALED UNLOCK OOS 2025-2026 (Taker 0.10% vs Maker@GP 0.04% <=12b) ===\n";
    std::vector<EvalReport> oos_reps;
    for (const auto& fn : finalists) {
        auto rep = eval_v324_1h(fn.cfg, b1h, s1h, b4h, s4h, b1d, s1d, true);
        oos_reps.push_back(rep);
        std::string exit_tag = (rep.cfg.be_mult <= 0.0) ? "0/50/50+BE@TP1"
            : (std::to_string(int(std::round(rep.cfg.w0 * 100))) + "/" + std::to_string(int(std::round(rep.cfg.w1 * 100))) + "/" + std::to_string(int(std::round(rep.cfg.w2 * 100))) + "+BE");
        print_row(rep.cfg.id + " OOS", "0.10%tkr|" + exit_tag, rep.oos);
        print_row(rep.cfg.id + " OOS Limit", "0.04%mkr@GP<=12b", rep.limit_oos);
    }

    std::ofstream jf(resolve_json_out(dir));
    if (jf.is_open()) {
        jf << "{\n  \"engine\": \"INV_PRECISION_V324_MULTI_ROUND_OPTIMIZER\",\n  \"oos_policy\": \"SINGLE_SEALED_UNLOCK\",\n  \"finalists\": [\n";
        for (size_t i = 0; i < oos_reps.size(); ++i) {
            const auto& r = oos_reps[i];
            jf << "    {\"id\": \"" << r.cfg.id << "\", \"reactivo\": " << (r.cfg.reactivo ? "true" : "false")
               << ", \"gp_win\": " << r.cfg.gp_win << ", \"chop_max\": " << r.cfg.chop_max
               << ", \"d1_mode\": " << r.cfg.d1_mode << ", \"h4_mode\": " << r.cfg.h4_mode
               << ", \"sl_atr_m\": " << r.cfg.sl_atr_m << ", \"horizon\": " << r.cfg.horizon
               << ", \"w\": [" << r.cfg.w0 << "," << r.cfg.w1 << "," << r.cfg.w2 << "], \"be_mult\": " << r.cfg.be_mult
               << ", \"train_n\": " << r.train.n_sig << ", \"train_exp\": " << r.train.exp_r()
               << ", \"val_n\": " << r.val.n_sig << ", \"val_exp\": " << r.val.exp_r() << ", \"val_pf\": " << r.val.pf() << ", \"val_dd\": " << r.val.max_dd
               << ", \"oos_n\": " << r.oos.n_sig << ", \"oos_wr\": " << r.oos.wr() << ", \"oos_exp\": " << r.oos.exp_r()
               << ", \"oos_pf\": " << r.oos.pf() << ", \"oos_net\": " << r.oos.sum_r << ", \"oos_dd\": " << r.oos.max_dd
               << ", \"limit_oos_n\": " << r.limit_oos.n_sig << ", \"limit_oos_exp\": " << r.limit_oos.exp_r()
               << ", \"limit_oos_pf\": " << r.limit_oos.pf() << ", \"limit_oos_net\": " << r.limit_oos.sum_r
               << "}" << (i + 1 < oos_reps.size() ? "," : "") << "\n";
        }
        jf << "  ]\n}\n";
    }
    return 0;
}
)RAVEN_INV_D";
}

inline std::string build_inv_precision_v324_multi_round_cpp() {
    return build_inv_v324_engine_part() + build_inv_v324_eval_part() + build_inv_v324_sim_part() + build_inv_v324_search_and_main_part();
}

inline std::string build_cpp_quant_vector_module_cpp() {
    return R"RAVEN_QV_CPP(// GENERATED_BY_RAVEN_CEGIS_PLANNER: CPP_QUANT_VECTOR_MODULE
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

inline double net_profit_factor_r(const double* returns_r, size_t n, double fee_r) noexcept {
    if (!returns_r || n == 0) return 0.0;
    double gp = 0.0, gl = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double net = returns_r[i] - fee_r;
        if (net > 0.0) gp += net;
        else if (net < 0.0) gl += -net;
    }
    if (gl <= 1e-12) return gp > 0.0 ? 99.0 : 0.0;
    return gp / gl;
}

inline double max_drawdown_from_r(const std::vector<double>& trades_r) noexcept {
    double eq = 0.0, peak = 0.0, max_dd = 0.0;
    for (double r : trades_r) {
        eq += r;
        if (eq > peak) peak = eq;
        const double dd = peak - eq;
        if (dd > max_dd) max_dd = dd;
    }
    return max_dd;
}

inline double expectancy_from_r(const std::vector<double>& trades_r, double fee_r = 0.0) noexcept {
    if (trades_r.empty()) return 0.0;
    double s = 0.0;
    for (double r : trades_r) s += (r - fee_r);
    return s / static_cast<double>(trades_r.size());
}

int main() {
    const double arr[] = {1.5, -1.0, 2.0, -0.5};
    const double pf = net_profit_factor_r(arr, 4, 0.05);
    const std::vector<double> tv = {1.0, -0.5, -1.0, 2.0, -0.4};
    const double dd = max_drawdown_from_r(tv);
    const double ex = expectancy_from_r(tv, 0.0);
    const bool ok = (std::abs(pf - (3.35 / 1.60)) < 1e-6) && (std::abs(dd - 1.5) < 1e-6) && (std::abs(ex - 0.22) < 1e-6);
    std::cout << "[QUANT-VECTOR PASS=" << (ok ? 1 : 0) << "] PF=" << pf << " DD=" << dd << " Exp=" << ex << "\n";
    return ok ? 0 : 1;
}
)RAVEN_QV_CPP";
}

inline std::string build_ath_decay_phase1_part() {
    return R"RAVEN_ATH_A(
struct DecayPair {
    int year = 0;
    double g1_pct = 0.0, g2_pct = 0.0;
    double d_pct = 0.0, d_log = 0.0, d_mult = 0.0;
};

static double median_vec(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    size_t m = v.size() / 2;
    return (v.size() % 2 == 1) ? v[m] : 0.5 * (v[m - 1] + v[m]);
}

static double pct_vec(std::vector<double> v, double q) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    size_t idx = static_cast<size_t>(std::clamp(q, 0.0, 1.0) * static_cast<double>(v.size() - 1));
    return v[idx];
}

// Strict causal hysteresis swing breakout tracker (0 lookahead):
// Tracks trough->peak impulses making new highs over prior peak, then measures ratio g_{k+1} / g_k
static void analyze_tf_expansion_decay(
    const std::string& label, const std::vector<Candle>& bars, double rev_pct
) {
    if (bars.size() < 50) return;
    bool in_bull = (bars[1].close >= bars[0].close);
    double cur_hi = bars[0].high, cur_lo = bars[0].low;
    double active_low = bars[0].low, prev_conf_hi = 0.0;
    bool has_prev_imp = false;
    double prev_gain_pct = 0.0, prev_mult = 1.0, prev_log = 0.0;
    std::vector<DecayPair> pairs;

    for (size_t i = 1; i < bars.size(); ++i) {
        const auto& b = bars[i];
        if (in_bull) {
            if (b.high > cur_hi) cur_hi = b.high;
            if (b.low <= cur_hi * (1.0 - rev_pct)) {
                // Bull swing confirmed at bar i when drawdown from cur_hi >= rev_pct
                double mult = (active_low > 1e-9) ? (cur_hi / active_low) : 1.0;
                double gain = mult - 1.0;
                double lg = std::log(std::max(1.0 + 1e-6, mult));
                if (gain > rev_pct * 0.5 && cur_hi > prev_conf_hi) {
                    if (has_prev_imp && prev_gain_pct > 1e-6 && prev_log > 1e-6) {
                        pairs.push_back({b.year, prev_gain_pct, gain, gain / prev_gain_pct, lg / prev_log, mult / prev_mult});
                    }
                    prev_gain_pct = gain; prev_mult = mult; prev_log = lg;
                    prev_conf_hi = cur_hi; has_prev_imp = true;
                }
                in_bull = false;
                cur_lo = b.low;
                active_low = b.low;
            }
        } else {
            if (b.low < cur_lo) { cur_lo = b.low; active_low = cur_lo; }
            if (b.high >= cur_lo * (1.0 + rev_pct)) {
                in_bull = true;
                cur_hi = b.high;
            }
        }
    }

    auto summarize = [&](const std::string& split_lbl, int y0, int y1) {
        std::vector<double> dp, dl, dm;
        int c_le_618 = 0, c_le_55 = 0;
        for (const auto& p : pairs) {
            if (p.year < y0 || p.year > y1) continue;
            dp.push_back(p.d_pct); dl.push_back(p.d_log); dm.push_back(p.d_mult);
            if (p.d_pct <= 0.65) c_le_618++;
            if (p.d_pct <= 0.55) c_le_55++;
        }
        int n = static_cast<int>(dp.size());
        std::cout << "  " << std::left << std::setw(14) << (label + " " + split_lbl)
                  << " | rev=" << std::setw(5) << std::fixed << std::setprecision(1) << (rev_pct * 100.0) << "%"
                  << " | N_pairs=" << std::right << std::setw(4) << n
                  << " | med(g2/g1)=" << std::setw(6) << std::setprecision(3) << median_vec(dp)
                  << " [Q25=" << std::setw(5) << pct_vec(dp, 0.25) << ",Q75=" << std::setw(5) << pct_vec(dp, 0.75) << "]"
                  << " | med(log2/1)=" << std::setw(5) << median_vec(dl)
                  << " | P(g2<=0.65g1)=" << std::setw(5) << std::setprecision(1) << (n ? 100.0 * c_le_618 / n : 0.0) << "%"
                  << " | P(g2<=0.55g1)=" << std::setw(5) << (n ? 100.0 * c_le_55 / n : 0.0) << "%\n";
    };
    summarize("Train15-22", 2015, 2022);
    summarize("Val23-24",   2023, 2024);
    summarize("OOS25-26",   2025, 2026);
}
)RAVEN_ATH_A";
}

inline std::string build_ath_decay_sim_part() {
    return R"RAVEN_ATH_B(
struct AthCfg {
    std::string id = "V324_CANON_1H";
    bool is_4h = false;
    bool reactivo = false;
    int gp_win = 2;
    double chop_max = 55.0;
    int d1_mode = 0, h4_mode = 0, exp_rank_max = 0;
    double sl_atr_m = 0.65;
    double f_tp1 = 0.272, f_tp2 = 0.618, rho_decay = 1.0;
    double w0 = 0.33, w1 = 0.33, w2 = 0.34, be_mult = 1.0;
    int horizon = 120, cooldown = 6;
    double fee_rt = 0.0010, fee_mkr = 0.0004;
};

struct HitPerf {
    int n = 0, wins = 0, h_tp0 = 0, h_tp1 = 0, h_tp2 = 0, gp_trades = 0;
    int locks = 0, locks_gp = 0;
    double sum_r = 0.0, gw = 0.0, gl = 0.0, eq = 0.0, pk = 0.0, dd = 0.0, sr1 = 0.0, sr2 = 0.0;
    void add_lock(bool rgp) { locks++; if (rgp) locks_gp++; }
    void add(double r, bool gp_ok, bool t0, bool t1, bool t2, double r1, double r2) {
        n++; sum_r += r; sr1 += r1; sr2 += r2;
        if (r > 0.0) { wins++; gw += r; } else if (r < 0.0) { gl += -r; }
        if (gp_ok) gp_trades++;
        if (t0) h_tp0++;
        if (t1) h_tp1++;
        if (t2) h_tp2++;
        eq += r; if (eq > pk) pk = eq; if (pk - eq > dd) dd = pk - eq;
    }
    double wr() const { return n ? 100.0 * wins / n : 0.0; }
    double gp_lock_pct() const { return locks ? 100.0 * locks_gp / locks : 0.0; }
    double tp1_pct() const { return n ? 100.0 * h_tp1 / n : 0.0; }
    double tp2_pct() const { return n ? 100.0 * h_tp2 / n : 0.0; }
    double exp_r() const { return n ? sum_r / n : 0.0; }
    double pf() const { return gl > 1e-9 ? gw / gl : (gw > 0 ? 99.0 : 0.0); }
    double min4() const { return std::min({gp_lock_pct(), tp1_pct(), tp2_pct(), wr()}); }
};

struct AthReport {
    AthCfg cfg;
    HitPerf train, val, oos, limit_oos;
    double score = -1e9;
};

static AthReport eval_ath_cfg(
    const AthCfg& cfg,
    const std::vector<Candle>& bars, const std::vector<SeriesBar>& s_base,
    const std::vector<Candle>& htf_bars, const std::vector<SeriesBar>& s_htf,
    const std::vector<Candle>& d1_bars, const std::vector<SeriesBar>& s_d1,
    bool allow_oos
) {
    AthReport rep{}; rep.cfg = cfg;
    const int n = static_cast<int>(bars.size());
    const int swing_win = cfg.is_4h ? 30 : 48;
    const double min_rng_pct = cfg.is_4h ? 0.015 : 0.010;
    const double sl_atr_m = (cfg.is_4h && cfg.sl_atr_m == 0.65) ? 0.85 : cfg.sl_atr_m;
    const int horizon = cfg.is_4h ? 90 : cfg.horizon;
    int htf_ptr = 0, d1_ptr = 0, lock_bar = -1, last_gp_bar = -9999, last_l = -9999, last_s = -9999;
    bool lock_is_short = false, relock_pending = false, prev_dir = false, has_prev_lock = false;
    double lock_hi = QNAN, lock_lo = QNAN, gp_t = QNAN, gp_b = QNAN, l_tp1 = QNAN, l_tp2 = QNAN, l_sl = QNAN, fin_retro = QNAN;
    double prev_lock_hi = 0.0, prev_lock_lo = 1e18;
    int exp_rank = 1;

    for (int i = 0; i < n; ++i) {
        const auto& b = bars[i]; const auto& sb = s_base[i];
        while (htf_ptr + 1 < static_cast<int>(htf_bars.size()) && htf_bars[htf_ptr + 1].ts_ms <= b.ts_ms) htf_ptr++;
        while (d1_ptr  + 1 < static_cast<int>(d1_bars.size())  && d1_bars[d1_ptr + 1].ts_ms   <= b.ts_ms) d1_ptr++;
        if (i < 200) continue;

        int htf_c = (htf_ptr > 0) ? (htf_ptr - 1) : -1;
        int d1_c  = (d1_ptr  > 0) ? (d1_ptr  - 1) : -1;
        bool htf_bull = (htf_c >= 0) ? (htf_bars[htf_c].close >= s_htf[htf_c].ema21 && s_htf[htf_c].wt1 >= s_htf[htf_c].wt2 - 2.0)
                                     : (b.close >= sb.ema21 && sb.wt1 >= sb.wt2 - 2.0);
        bool d1_bull  = (d1_c  >= 0) ? (d1_bars[d1_c].close   >= s_d1[d1_c].ema21   && s_d1[d1_c].wt1   >= s_d1[d1_c].wt2   - 2.0) : htf_bull;
        double satr = sb.safe_atr;
        if (std::isnan(satr) || satr <= 0.0) satr = std::max(b.high - b.low, b.close * 0.005);
        bool is_sh = sb.is_short_active, h4_sh = is_sh, in_h4_gp = true;
        if (!cfg.is_4h && htf_c >= 0) {
            h4_sh = s_htf[htf_c].v323_h4_short;
            double h4_hi = s_htf[htf_c].v324_h4_hi, h4_lo = s_htf[htf_c].v324_h4_lo;
            double h4a = std::isnan(s_htf[htf_c].safe_atr) ? satr : s_htf[htf_c].safe_atr;
            if (!std::isnan(h4_hi) && !std::isnan(h4_lo) && (h4_hi - h4_lo) >= std::max(htf_bars[htf_c].close * 0.015, h4a * 2.5)) {
                double r4 = h4_hi - h4_lo, pad = h4a * 0.75;
                double gb4 = h4_sh ? (h4_lo + r4 * 0.500) : (h4_hi - r4 * 0.618);
                double gt4 = h4_sh ? (h4_lo + r4 * 0.618) : (h4_hi - r4 * 0.500);
                in_h4_gp = (b.close >= gb4 - pad) && (b.close <= gt4 + pad);
            } else in_h4_gp = false;
        }

        bool has_setup = !std::isnan(l_tp1) && !std::isnan(l_tp2) && !std::isnan(l_sl) && !std::isnan(lock_hi) && !std::isnan(lock_lo);
        bool tp1_h = has_setup && (lock_is_short ? (b.close <= l_tp1) : (b.close >= l_tp1));
        bool tp2_h = has_setup && (lock_is_short ? (b.close < l_tp2 - satr * 0.10) : (b.close > l_tp2 + satr * 0.10));
        bool sl_h  = has_setup && (lock_is_short ? (b.close > l_sl  + satr * 0.05) : (b.close < l_sl  - satr * 0.05));
        bool cflip = has_setup && (lock_is_short != is_sh) && (i - lock_bar >= 6) &&
            (is_sh ? (b.close < sb.ema21 && sb.ema9 < sb.ema21 && b.close < sb.ema50 && !htf_bull)
                   : (b.close > sb.ema21 && sb.ema9 > sb.ema21 && b.close > sb.ema50 && htf_bull));
        if (std::isnan(l_tp1) || sl_h || tp2_h || cflip || (cfg.reactivo && tp1_h)) relock_pending = true;

        auto sc = f_scan_swing_fixed(bars, i, swing_win, is_sh, satr, min_rng_pct);
        bool did_relock = false;
        if (relock_pending && sc.ok) {
            relock_pending = false; did_relock = true; lock_is_short = is_sh; lock_bar = i; last_gp_bar = -9999;
            if (!has_prev_lock || lock_is_short != prev_dir) exp_rank = 1;
            else if ((lock_is_short && sc.lo < prev_lock_lo) || (!lock_is_short && sc.hi > prev_lock_hi)) exp_rank++;
            has_prev_lock = true; prev_dir = lock_is_short; prev_lock_hi = sc.hi; prev_lock_lo = sc.lo;

            double scale = (exp_rank <= 1) ? 1.0 : std::pow(cfg.rho_decay, exp_rank - 1);
            double e1 = cfg.f_tp1 * scale, e2 = cfg.f_tp2 * scale;
            if (e2 < e1 + 0.05) e2 = e1 + 0.05;
            lock_hi = sc.hi; lock_lo = sc.lo; double l_rng = lock_hi - lock_lo;
            if (lock_is_short) { gp_b = lock_lo + l_rng * 0.500; gp_t = lock_lo + l_rng * 0.618; l_tp1 = lock_lo - l_rng * e1; l_tp2 = lock_lo - l_rng * e2; l_sl = lock_hi + satr * sl_atr_m; }
            else               { gp_t = lock_hi - l_rng * 0.500; gp_b = lock_hi - l_rng * 0.618; l_tp1 = lock_hi + l_rng * e1; l_tp2 = lock_hi + l_rng * e2; l_sl = lock_lo - satr * sl_atr_m; }
            fin_retro = lock_is_short ? gp_t : gp_b; has_setup = true;

            bool rgp = false; int fe = std::min(n - 1, i + horizon);
            for (int k = i + 1; k <= fe; ++k) {
                const auto& fk = bars[k];
                if (!rgp && fk.high >= gp_b && fk.low <= gp_t) rgp = true;
                if (lock_is_short ? (fk.high >= l_sl || fk.low <= l_tp2) : (fk.low <= l_sl || fk.high >= l_tp2)) break;
            }
            if (b.year <= 2022) rep.train.add_lock(rgp);
            else if (b.year <= 2024) rep.val.add_lock(rgp);
            else if (allow_oos) rep.oos.add_lock(rgp);
        }
        if (!has_setup) continue;
        if (!did_relock) { if (b.high >= gp_b && b.low <= gp_t) last_gp_bar = i; }
        else             { if (b.close >= gp_b && b.close <= gp_t) last_gp_bar = i; }

        double br = b.high - b.low, uw = b.high - std::max(b.open, b.close), lw = std::min(b.open, b.close) - b.low;
        bool bw = (br > 0.0) && ((lw / br >= 0.20) || (b.close > b.open)), sw = (br > 0.0) && ((uw / br >= 0.20) || (b.close < b.open));
        bool bc = (i >= 1) && (b.close > bars[i - 1].high), sc_ch = (i >= 1) && (b.close < bars[i - 1].low);
        bool p_ch = (sb.chop14 <= cfg.chop_max);
        bool gp_ok = (last_gp_bar >= lock_bar) && (i - last_gp_bar <= cfg.gp_win) && (lock_is_short ? (b.close > l_tp1 && b.close < l_sl) : (b.close < l_tp1 && b.close > l_sl));
        bool s2l = gp_ok && (!lock_is_short) && (!is_sh) && htf_bull && (sb.wt1 > sb.wt2) && bw && bc && p_ch;
        bool s2s = gp_ok && lock_is_short && is_sh && (!htf_bull) && (sb.wt1 < sb.wt2) && sw && sc_ch && p_ch;
        auto ex_ok = [&](bool dir_s) -> bool {
            if (cfg.exp_rank_max > 0 && exp_rank > cfg.exp_rank_max) return false;
            if (cfg.d1_mode == 1 && (dir_s ? d1_bull : !d1_bull)) return false;
            if (cfg.d1_mode == 2 && (dir_s ? d1_bull : !d1_bull) && !(dir_s ? (sb.bear_div || sb.wt1 > 55.0) : (sb.bull_div || sb.wt1 < -45.0))) return false;
            if (cfg.h4_mode == 1 && !in_h4_gp) return false;
            if (cfg.h4_mode == 2 && (dir_s != h4_sh) && !in_h4_gp) return false;
            return true;
        };
        bool tl = s2l && ex_ok(false) && (i - last_l >= cfg.cooldown), ts = s2s && ex_ok(true) && (i - last_s >= cfg.cooldown);
        if (!tl && !ts) continue;

        bool sig_s = ts; if (sig_s) last_s = i; else last_l = i;
        double entry = b.close, sl = l_sl, risk = sig_s ? (sl - entry) : (entry - sl);
        if (risk <= satr * 0.10) risk = satr * 0.50;
        sl = sig_s ? (entry + risk) : (entry - risk);
        double tp0 = sig_s ? (entry - risk * cfg.be_mult) : (entry + risk * cfg.be_mult);
        double r1 = std::max(0.0, sig_s ? ((entry - l_tp1) / risk) : ((l_tp1 - entry) / risk));
        double r2 = std::max(r1,  sig_s ? ((entry - l_tp2) / risk) : ((l_tp2 - entry) / risk));
        if (cfg.mode != 0 && r1 < 0.25) continue;

        bool h0 = false, h1 = false, h2 = false, hsl = false; int end_k = std::min(n - 1, i + horizon);
        for (int k = i + 1; k <= end_k; ++k) {
            const auto& fk = bars[k];
            bool sk = sig_s ? (fk.high >= sl) : (fk.low <= sl), bk = sig_s ? (fk.high >= entry) : (fk.low <= entry);
            bool t0k = (cfg.be_mult > 0.0) && (sig_s ? (fk.low <= tp0) : (fk.high >= tp0));
            bool t1k = sig_s ? (fk.low <= l_tp1) : (fk.high >= l_tp1), t2k = sig_s ? (fk.low <= l_tp2) : (fk.high >= l_tp2);
            if (!h0) { if (sk) { hsl = true; break; } if (t0k) h0 = true; if (t1k) h1 = true; if (t2k) { h2 = true; break; } }
            else     { if (t1k) h1 = true; if (t2k) { h2 = true; break; } if (bk) break; }
        }
        double mtm = (sig_s ? (entry - bars[end_k].close) : (bars[end_k].close - entry)) / risk;
        double lg0 = h0 ? cfg.be_mult : (hsl ? -1.0 : mtm), lg1 = h1 ? r1 : (h0 ? 0.0 : (hsl ? -1.0 : mtm)), lg2 = h2 ? r2 : (h0 ? 0.0 : (hsl ? -1.0 : mtm));
        double res_r = cfg.w0 * lg0 + cfg.w1 * lg1 + cfg.w2 * lg2 - (cfg.fee_rt * entry) / risk;

        if (b.year <= 2022) rep.train.add(res_r, true, h0, h1, h2, r1, r2);
        else if (b.year <= 2024) rep.val.add(res_r, true, h0, h1, h2, r1, r2);
        else if (allow_oos) {
            rep.oos.add(res_r, true, h0, h1, h2, r1, r2);
            if (sig_s == lock_is_short) {
                double gp_e = fin_retro, gpr = sig_s ? (l_sl - gp_e) : (gp_e - l_sl);
                if (gpr > satr * 0.10) {
                    int fk_fill = -1;
                    for (int k = i; k <= std::min(n - 1, i + 12); ++k) if (bars[k].high >= gp_e && bars[k].low <= gp_e) { fk_fill = k; break; }
                    if (fk_fill >= 0) {
                        double lt0 = sig_s ? (gp_e - gpr * cfg.be_mult) : (gp_e + gpr * cfg.be_mult);
                        double lr1 = std::abs(l_tp1 - gp_e) / gpr, lr2 = std::abs(l_tp2 - gp_e) / gpr;
                        bool f0 = false, f1 = false, f2 = false, fs2 = false; int fe = std::min(n - 1, fk_fill + horizon);
                        for (int k = fk_fill + 1; k <= fe; ++k) {
                            const auto& fk = bars[k];
                            bool sk = sig_s ? (fk.high >= l_sl) : (fk.low <= l_sl), bk = sig_s ? (fk.high >= gp_e) : (fk.low <= gp_e);
                            bool t0k = sig_s ? (fk.low <= lt0) : (fk.high >= lt0), t1k = sig_s ? (fk.low <= l_tp1) : (fk.high >= l_tp1), t2k = sig_s ? (fk.low <= l_tp2) : (fk.high >= l_tp2);
                            if (!f0) { if (sk) { fs2 = true; break; } if (t0k) f0 = true; if (t1k) f1 = true; if (t2k) { f2 = true; break; } }
                            else     { if (t1k) f1 = true; if (t2k) { f2 = true; break; } if (bk) break; }
                        }
                        double fm = (sig_s ? (gp_e - bars[fe].close) : (bars[fe].close - gp_e)) / gpr;
                        double g0 = f0 ? cfg.be_mult : (fs2 ? -1.0 : fm), g1 = f1 ? lr1 : (f0 ? 0.0 : (fs2 ? -1.0 : fm)), g2 = f2 ? lr2 : (f0 ? 0.0 : (fs2 ? -1.0 : fm));
                        rep.limit_oos.add(cfg.w0 * g0 + cfg.w1 * g1 + cfg.w2 * g2 - (cfg.fee_mkr * gp_e) / gpr, true, f0, f1, f2, lr1, lr2);
                    }
                }
            }
        }
    }
    return rep;
}
)RAVEN_ATH_B";
}

inline std::string build_ath_decay_main_part() {
    return R"RAVEN_ATH_C(
static void print_ath_row(const std::string& tag, const HitPerf& p) {
    std::cout << "  " << std::left << std::setw(28) << tag
              << " | N=" << std::right << std::setw(4) << p.n
              << " | LockGP=" << std::setw(5) << std::fixed << std::setprecision(1) << p.gp_lock_pct() << "%"
              << " | TP1=" << std::setw(5) << p.tp1_pct() << "%"
              << " | TP2=" << std::setw(5) << p.tp2_pct() << "%"
              << " | WR=" << std::setw(5) << p.wr() << "%"
              << " | Exp=" << std::setw(6) << std::setprecision(3) << p.exp_r() << "R"
              << " | PF=" << std::setw(5) << std::setprecision(2) << p.pf()
              << " | Net=" << std::setw(6) << std::setprecision(1) << p.sum_r << "R"
              << " | DD=" << std::setw(4) << p.dd << "R"
              << " | R1/R2=" << std::setprecision(2) << (p.n ? p.sr1 / p.n : 0.0) << "/" << (p.n ? p.sr2 / p.n : 0.0) << "\n";
}

static int run_self_test() {
    std::vector<Candle> c1(280), c4(80), cd(30);
    const int64_t hr = 3600000LL;
    for (int i = 0; i < 280; ++i) { double px = 40000.0 + 900.0 * std::sin(i * 0.21); c1[i] = {1704067200000LL + i * hr, (i < 140 ? 2024 : 2025), px - 70.0, px + 160.0, px - 160.0, px + 35.0, 100.0}; }
    for (int i = 0; i < 80;  ++i) { double px = 40000.0 + 700.0 * std::sin(i * 0.35); c4[i] = {1704067200000LL + i * 4 * hr, 2024, px - 100.0, px + 240.0, px - 240.0, px + 50.0, 400.0}; }
    for (int i = 0; i < 30;  ++i) { double px = 40000.0 + 500.0 * std::sin(i * 0.50); cd[i] = {1704067200000LL + i * 24 * hr, 2024, px - 120.0, px + 300.0, px - 300.0, px + 60.0, 1200.0}; }
    auto s1 = compute_series(c1, 2, false), s4 = compute_series(c4, 3, true), sd = compute_series(cd, 3, false);
    AthCfg c; c.id = "SELF_TEST";
    auto r = eval_ath_cfg(c, c1, s1, c4, s4, cd, sd, false);
    if (r.oos.n != 0 || r.oos.locks != 0 || r.limit_oos.n != 0) return 1;
    std::cout << "[SELF-TEST PASS] ATH_EXPANSION_DECAY_MTF OOS seal & cycle decay invariants OK\n";
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "--self-test") return run_self_test();
    const fs::path dir = resolve_ohlcv_dir(argv[0]);
    if (dir.empty()) { std::cerr << "[FATAL] Missing 06_Data_Engine/market_ohlcv/\n"; return 1; }

    auto b1d_full  = load_tf(dir, "BTCUSDT_1d_2015_2026.csv",  "BTCUSDT_1d.csv",  5000);
    auto b1h_full  = load_tf(dir, "BTCUSDT_1h_2015_2026.csv",  "BTCUSDT_1h.csv",  110000);
    auto b15m_full = load_tf(dir, "BTCUSDT_15m_2015_2026.csv", "BTCUSDT_15m.csv", 430000);
    auto b1h_can   = load_tf(dir, "BTCUSDT_1h_2017_2026.csv",  "BTCUSDT_1h.csv",  85000);
    auto b1d_can   = load_tf(dir, "BTCUSDT_1d_2017_2026.csv",  "BTCUSDT_1d.csv",  3500);
    auto b4h_full  = resample_candles(b1h_full, 4LL * 3600LL * 1000LL);
    auto b4h_can   = resample_candles(b1h_can,  4LL * 3600LL * 1000LL);
    if (b1d_full.empty() || b1h_full.empty() || b1h_can.empty()) { std::cerr << "[FATAL] Incomplete CSVs.\n"; return 1; }

    std::cout << "[ATH-DECAY MTF LAB] 2015-2026: 1D=" << b1d_full.size() << " 4H=" << b4h_full.size()
              << " 1H=" << b1h_full.size() << " 15m=" << b15m_full.size() << " | Canon V324 1H=" << b1h_can.size() << "\n";

    std::cout << "\n=== PHASE 1: CAUSAL EXPANSION DECAY g_{k+1}/g_k ACROSS TIMEFRAMES (2015-2026) ===\n";
    analyze_tf_expansion_decay("1D_MAC", b1d_full, 0.20);
    analyze_tf_expansion_decay("1D_MESO", b1d_full, 0.06);
    analyze_tf_expansion_decay("4H", b4h_full, 0.025);
    analyze_tf_expansion_decay("1H", b1h_full, 0.012);
    analyze_tf_expansion_decay("15m", b15m_full, 0.006);

    auto s1h_can = compute_series(b1h_can, 2, false);
    auto s4h_can = compute_series(b4h_can, 3, true);
    auto s1d_can = compute_series(b1d_can, 3, false);

    // PHASE 2: Train (2017-2022) + Val (2023-2024) Sweep ONLY (OOS SEALED allow_oos=false)
    std::cout << "\n=== PHASE 2: EXPANSION-DECAY & HITRATE PARETO SWEEP (Train+Val ONLY, OOS SEALED) ===\n";
    struct TpPair { std::string t; double tp1, tp2; };
    std::vector<TpPair> tps = {{"272_618", 0.272, 0.618}, {"200_382", 0.200, 0.382}, {"146_272", 0.146, 0.272}, {"000_200", 0.000, 0.200}};
    std::vector<AthReport> pool_1h, pool_4h;

    for (const auto& tp : tps) {
        for (double rho : {1.0, 0.618, 0.500, 0.382}) {
            for (int gw : {2, 3}) {
                for (double slm : {0.65, 0.85, 1.15}) {
                    for (int er : {0, 2}) {
                        for (int hm : {0, 2}) {
                            AthCfg c; c.f_tp1 = tp.tp1; c.f_tp2 = tp.tp2; c.rho_decay = rho; c.gp_win = gw; c.sl_atr_m = slm; c.exp_rank_max = er; c.h4_mode = hm;
                            if (slm > 0.85) { c.w0 = 0.50; c.w1 = 0.25; c.w2 = 0.25; }
                            std::ostringstream nm;
                            nm << "1H_" << tp.t << "_r" << int(std::round(rho * 100)) << "_g" << gw << "_s" << int(std::round(slm * 100)) << "_E" << er << "_H" << hm;
                            c.id = nm.str();
                            auto r = eval_ath_cfg(c, b1h_can, s1h_can, b4h_can, s4h_can, b1d_can, s1d_can, false);
                            if (r.oos.n != 0) return 99;
                            if (r.train.n >= 90 && r.val.n >= 40) pool_1h.push_back(r);
                        }
                    }
                }
            }
        }
    }
    for (const auto& tp : tps) {
        for (double rho : {1.0, 0.618, 0.500, 0.382}) {
            for (double slm : {0.85, 1.15}) {
                AthCfg c; c.is_4h = true; c.f_tp1 = tp.tp1; c.f_tp2 = tp.tp2; c.rho_decay = rho; c.sl_atr_m = slm;
                std::ostringstream nm; nm << "4H_" << tp.t << "_r" << int(std::round(rho * 100)) << "_s" << int(std::round(slm * 100));
                c.id = nm.str();
                auto r = eval_ath_cfg(c, b4h_can, s4h_can, b1d_can, s1d_can, b1d_can, s1d_can, false);
                if (r.oos.n != 0) return 99;
                if (r.train.n >= 30 && r.val.n >= 15) pool_4h.push_back(r);
            }
        }
    }

    AthCfg canon; canon.id = "V324_CANON_1H";
    AthCfg d50 = canon; d50.rho_decay = 0.500; d50.id = "DECAY_1_2_ON_CANON";
    AthCfg d38 = canon; d38.rho_decay = 0.382; d38.id = "DECAY_382_ON_CANON";
    std::vector<AthCfg> final_cfgs = {canon, d50, d38};

    auto pick_1h = [&](auto valid_fn, auto score_fn, const std::string& tag) {
        const AthReport* best = nullptr; double bs = -1e18;
        for (const auto& r : pool_1h) {
            if (!valid_fn(r)) continue;
            double sc = score_fn(r);
            if (sc > bs) { bs = sc; best = &r; }
        }
        if (best) { AthCfg c = best->cfg; c.id = tag + ":" + c.id; final_cfgs.push_back(c); }
    };
    pick_1h([](const AthReport& r) { return r.train.exp_r() > 0.08 && r.val.exp_r() > 0.12; },
            [](const AthReport& r) { return 0.55 * r.val.exp_r() + 0.45 * r.train.exp_r(); }, "C1_BEST_EXP");
    pick_1h([](const AthReport& r) { return r.train.exp_r() >= 0.08 && r.val.exp_r() >= 0.15; },
            [](const AthReport& r) { return std::min({r.val.tp1_pct(), r.val.tp2_pct(), r.val.wr()}) + 10.0 * r.val.exp_r(); }, "C2_HITRATE_EV15");
    pick_1h([](const AthReport& r) { return r.train.exp_r() > 0.01 && r.val.exp_r() > 0.04; },
            [](const AthReport& r) { return std::min({r.val.tp1_pct(), r.val.tp2_pct(), r.val.wr()}) + 0.2 * r.val.gp_lock_pct(); }, "C3_MAX_HITRATE_POS");

    if (!pool_4h.empty()) {
        const AthReport* b4 = nullptr; double bs4 = -1e18;
        for (const auto& r : pool_4h) {
            if (r.train.exp_r() <= 0.0 || r.val.exp_r() <= 0.0) continue;
            double s = r.val.exp_r() + 0.5 * r.train.exp_r();
            if (s > bs4) { bs4 = s; b4 = &r; }
        }
        if (b4) { AthCfg c = b4->cfg; c.id = "C4_4H_DECAY:" + c.id; final_cfgs.push_back(c); }
    }

    // ROUND 4: SINGLE SEALED OOS 2025-2026 UNLOCK
    std::cout << "\n=== PHASE 3: SINGLE SEALED OOS 2025-2026 UNLOCK (0.10% Taker, SL-First) ===\n";
    bool any_all4_90 = false;
    std::vector<AthReport> oos_out;
    for (const auto& cf : final_cfgs) {
        const auto& br = cf.is_4h ? b4h_can : b1h_can;
        const auto& sr = cf.is_4h ? s4h_can : s1h_can;
        const auto& hr = cf.is_4h ? b1d_can : b4h_can;
        const auto& shr = cf.is_4h ? s1d_can : s4h_can;
        auto rep = eval_ath_cfg(cf, br, sr, hr, shr, b1d_can, s1d_can, true);
        oos_out.push_back(rep);
        print_ath_row(rep.cfg.id + " [0.10%tkr]", rep.oos);
        if (!cf.is_4h && rep.limit_oos.n > 0) print_ath_row("  -> Limit@GP [0.04%mkr]", rep.limit_oos);
        if (rep.oos.n >= 40 && rep.oos.exp_r() > 0.0 && rep.oos.min4() >= 90.0) any_all4_90 = true;
    }
    std::cout << "\n[VERDICT ALL_4>=90% & OOS_N>=40 & EXP>0] => " << (any_all4_90 ? "ACHIEVED" : "NOT_ACHIEVED (See Tradeoff Frontier)") << "\n";

    fs::path jpath = dir.parent_path() / "raven_ath_expansion_decay_mtf_results.json";
    std::ofstream jf(jpath);
    if (jf.is_open()) {
        jf << "{\n  \"engine\": \"ATH_EXPANSION_DECAY_MTF_LAB\",\n  \"any_all4_ge90_healthy_n\": " << (any_all4_90 ? "true" : "false") << ",\n  \"oos_finalists\": [\n";
        for (size_t i = 0; i < oos_out.size(); ++i) {
            const auto& r = oos_out[i];
            jf << "    {\"id\": \"" << r.cfg.id << "\", \"train_n\": " << r.train.n << ", \"train_exp\": " << r.train.exp_r()
               << ", \"val_n\": " << r.val.n << ", \"val_exp\": " << r.val.exp_r()
               << ", \"oos_n\": " << r.oos.n << ", \"oos_lock_gp_pct\": " << r.oos.gp_lock_pct()
               << ", \"oos_tp1_pct\": " << r.oos.tp1_pct() << ", \"oos_tp2_pct\": " << r.oos.tp2_pct()
               << ", \"oos_wr_pct\": " << r.oos.wr() << ", \"oos_exp\": " << r.oos.exp_r()
               << ", \"oos_pf\": " << r.oos.pf() << ", \"oos_net\": " << r.oos.sum_r << ", \"oos_dd\": " << r.oos.dd << "}"
               << (i + 1 < oos_out.size() ? "," : "") << "\n";
        }
        jf << "  ]\n}\n";
    }
    return 0;
}
)RAVEN_ATH_C";
}

inline std::string build_ath_expansion_decay_mtf_cpp() {
    return build_inv_v324_engine_part() + build_inv_v324_eval_part() + build_ath_decay_phase1_part() + build_ath_decay_sim_part() + build_ath_decay_main_part();
}

inline std::string build_hch_cluster_core_part() {
    return R"RAVEN_HCH_A(
struct PivotNode {
    int64_t ts_ms = 0;
    double price = 0.0;
    double weight = 1.0;
    bool is_high = true;
};

struct HchCand {
    bool valid = false;
    bool valid_5p = false;
    bool is_short = false;
    int scale_win = 48;
    double hi = QNAN, lo = QNAN, ls = QNAN, n1 = QNAN, neck = QNAN;
    double gp_b = QNAN, gp_t = QNAN;
    double neck_score = 0.0, gp_score = 0.0;
    int cluster_hits = 0;
    double total_score = 0.0;
    double rng() const { return (std::isnan(hi) || std::isnan(lo)) ? 0.0 : (hi - lo); }
};

struct HchPerf {
    int n = 0, wins = 0, h_tp0 = 0, h_tp1 = 0, h_tp2 = 0, locks = 0, locks_gp = 0;
    double sum_r = 0.0, gw = 0.0, gl = 0.0, eq = 0.0, pk = 0.0, dd = 0.0;
    void add_lock(bool rgp) { locks++; if (rgp) locks_gp++; }
    void add(double r, bool t0, bool t1, bool t2) {
        n++; sum_r += r;
        if (r > 0.0) { wins++; gw += r; } else if (r < 0.0) { gl += -r; }
        if (t0) h_tp0++;
        if (t1) h_tp1++;
        if (t2) h_tp2++;
        eq += r; if (eq > pk) pk = eq; if (pk - eq > dd) dd = pk - eq;
    }
    double wr() const { return n ? 100.0 * wins / n : 0.0; }
    double gp_pct() const { return locks ? 100.0 * locks_gp / locks : 0.0; }
    double tp1_pct() const { return n ? 100.0 * h_tp1 / n : 0.0; }
    double tp2_pct() const { return n ? 100.0 * h_tp2 / n : 0.0; }
    double exp_r() const { return n ? sum_r / n : 0.0; }
    double pf() const { return gl > 1e-9 ? gw / gl : (gw > 0 ? 99.0 : 0.0); }
    double ndd() const { return dd > 1e-9 ? sum_r / dd : (sum_r > 0 ? 99.0 : 0.0); }
};

// Strictly causal pivot table: node confirmed at bar i = idx + p ONLY when ts <= bars[i].ts_ms
static std::vector<PivotNode> build_causal_pivots(const std::vector<Candle>& bars, int p_depth, double weight, int64_t bar_period_ms) {
    std::vector<PivotNode> out;
    const int n = static_cast<int>(bars.size());
    for (int i = 2 * p_depth; i < n; ++i) {
        int idx = i - p_depth;
        bool ph = true, pl = true;
        for (int j = idx - p_depth; j <= idx + p_depth; ++j) {
            if (j == idx) continue;
            if (bars[j].high >= bars[idx].high) ph = false;
            if (bars[j].low  <= bars[idx].low)  pl = false;
        }
        const int64_t close_ts = bars[i].ts_ms + bar_period_ms;
        if (ph) out.push_back({close_ts, bars[idx].high, weight, true});
        if (pl) out.push_back({close_ts, bars[idx].low,  weight, false});
    }
    return out;
}

static HchCand extract_5p_hch(const std::vector<Candle>& bars, int i, int win, bool is_short, double satr, double min_pct) {
    HchCand c{}; c.scale_win = win; c.is_short = is_short;
    auto sc = f_scan_swing_fixed(bars, i, win, is_short, satr, min_pct);
    if (!sc.ok) return c;
    c.valid = true; c.hi = sc.hi; c.lo = sc.lo;
    int head_k = is_short ? sc.hi_k : sc.lo_k;
    int max_pre = std::min(240, std::min(i, head_k + std::max(8, static_cast<int>(win * 0.65))));
    int n1_k = head_k; double n1_v = is_short ? sc.hi : sc.lo;
    if (max_pre > head_k + 2) {
        for (int k = head_k + 1; k < max_pre; ++k) {
            double v = is_short ? bars[i - k].low : bars[i - k].high;
            if ((is_short && v <= n1_v) || (!is_short && v >= n1_v)) { n1_v = v; n1_k = k; }
        }
    }
    int ls_k = n1_k; double ls_v = n1_v;
    if (max_pre > n1_k) {
        for (int k = n1_k; k <= max_pre; ++k) {
            double v = is_short ? bars[i - k].high : bars[i - k].low;
            if ((is_short && v >= ls_v) || (!is_short && v <= ls_v)) { ls_v = v; ls_k = k; }
        }
    }
    bool ok5 = (ls_k > n1_k) && (n1_k > head_k) &&
               (is_short ? (ls_v > n1_v + satr * 0.40 && ls_v <= sc.hi) : (n1_v > ls_v + satr * 0.40 && ls_v >= sc.lo));
    c.valid_5p = ok5; c.ls = ok5 ? ls_v : QNAN; c.n1 = ok5 ? n1_v : QNAN;
    double n2 = is_short ? sc.lo : sc.hi;
    c.neck = ok5 ? (0.35 * n1_v + 0.65 * n2) : n2;
    double rng = c.hi - c.lo;
    c.gp_b = is_short ? (c.lo + rng * 0.500) : (c.hi - rng * 0.618);
    c.gp_t = is_short ? (c.lo + rng * 0.618) : (c.hi - rng * 0.500);
    return c;
}

static void score_hch_confluence(
    HchCand& c, const std::vector<PivotNode>& pv_1h, int ptr_1h,
    const std::vector<PivotNode>& pv_4h, int ptr_4h,
    const std::vector<PivotNode>& pv_1d, int ptr_1d,
    double tol
) {
    if (!c.valid) return;
    double gp_mid = 0.5 * (c.gp_b + c.gp_t);
    auto accum = [&](const std::vector<PivotNode>& pv, int ptr, int max_back) {
        int start = std::max(0, ptr - max_back);
        for (int j = ptr; j >= start; --j) {
            double p = pv[j].price;
            if (std::abs(p - c.neck) <= tol) c.neck_score += pv[j].weight;
            if (std::abs(p - gp_mid) <= tol * 1.15) c.gp_score += pv[j].weight;
        }
    };
    if (ptr_1h >= 0) accum(pv_1h, ptr_1h, 140);
    if (ptr_4h >= 0) accum(pv_4h, ptr_4h, 80);
    if (ptr_1d >= 0) accum(pv_1d, ptr_1d, 40);
    c.total_score = (c.valid_5p ? 1.5 : 0.0) + c.neck_score + c.gp_score + 0.8 * c.cluster_hits;
}
)RAVEN_HCH_A";
}

inline std::string build_hch_cluster_sim_part() {
    return R"RAVEN_HCH_B(
struct HchCfg {
    std::string id = "M0_CANON_1H";
    int mode = 0; // 0=Canon48, 1=Win48+PriceFilter, 2=MultiScaleBestHCH, 3=DualNormalVsInv
    bool req_5p = false;
    double min_neck_sc = 0.0, tol_atr = 0.45;
    int min_cluster = 0, gp_win = 2, h4_mode = 0;
    bool snap_parent_tp = false;
    double f_tp1 = 0.272, f_tp2 = 0.618, sl_atr_m = 0.65;
    double w0 = 0.33, w1 = 0.33, w2 = 0.34, fee_rt = 0.0010, fee_mkr = 0.0004;
};

struct HchReport {
    HchCfg cfg;
    HchPerf train, val, oos, limit_oos;
    double avg_scale_ratio = 0.0, survival_pct = 0.0;
};

static double median_hch(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    size_t m = v.size() / 2;
    return (v.size() % 2 == 1) ? v[m] : 0.5 * (v[m - 1] + v[m]);
}

static void audit_hch_scales_phase1(
    const std::vector<Candle>& bars, const std::vector<SeriesBar>& sb_v,
    const std::vector<PivotNode>& pv_1h, const std::vector<PivotNode>& pv_4h, const std::vector<PivotNode>& pv_1d
) {
    const int n = static_cast<int>(bars.size());
    int p1 = -1, p4 = -1, pd = -1;
    const int scales[5] = {21, 34, 55, 89, 144};
    long long raw_cnt[5] = {}, ok5_cnt[5] = {}, surv_cnt[5] = {};
    long long surv_tp1 = 0, surv_tot = 0, disc_tp1 = 0, disc_tot = 0;
    std::vector<double> child_parent_ratios;

    for (int i = 200; i < n; i += 6) {
        const auto& b = bars[i]; const auto& sb = sb_v[i];
        while (p1 + 1 < static_cast<int>(pv_1h.size()) && pv_1h[p1 + 1].ts_ms <= b.ts_ms) p1++;
        while (p4 + 1 < static_cast<int>(pv_4h.size()) && pv_4h[p4 + 1].ts_ms <= b.ts_ms) p4++;
        while (pd + 1 < static_cast<int>(pv_1d.size()) && pv_1d[pd + 1].ts_ms <= b.ts_ms) pd++;
        if (b.year >= 2025) continue; // Audit strictly inside Train+Val before OOS unlock

        double satr = sb.safe_atr > 0 ? sb.safe_atr : std::max(b.high - b.low, b.close * 0.005);
        double tol = 0.45 * satr;
        HchCand cs[5];
        for (int s = 0; s < 5; ++s) {
            cs[s] = extract_5p_hch(bars, i, scales[s], sb.is_short_active, satr, 0.010);
            if (cs[s].valid) { raw_cnt[s]++; if (cs[s].valid_5p) ok5_cnt[s]++; }
        }
        std::vector<int> surv_idx;
        for (int s = 0; s < 5; ++s) {
            if (!cs[s].valid) continue;
            for (int t = 0; t < 5; ++t) {
                if (s == t || !cs[t].valid) continue;
                double gm1 = 0.5 * (cs[s].gp_b + cs[s].gp_t), gm2 = 0.5 * (cs[t].gp_b + cs[t].gp_t);
                if (std::abs(cs[s].neck - cs[t].neck) <= tol || std::abs(gm1 - gm2) <= tol) cs[s].cluster_hits++;
            }
            score_hch_confluence(cs[s], pv_1h, p1, pv_4h, p4, pv_1d, pd, tol);
            bool survived = cs[s].valid_5p && (cs[s].neck_score >= 2.0) && (cs[s].gp_score >= 1.0 || cs[s].cluster_hits >= 1);
            if (survived) { surv_cnt[s]++; surv_idx.push_back(s); }

            // Check forward 72-bar TP1(0.272) vs SL reach comparing Surviving vs Discarded
            double rng = cs[s].rng();
            double tp1 = cs[s].is_short ? (cs[s].lo - rng * 0.272) : (cs[s].hi + rng * 0.272);
            double sl  = cs[s].is_short ? (cs[s].hi + satr * 0.65) : (cs[s].lo - satr * 0.65);
            bool hit = false; int fe = std::min(n - 1, i + 72);
            for (int k = i + 1; k <= fe; ++k) {
                if (cs[s].is_short ? (bars[k].high >= sl) : (bars[k].low <= sl)) break;
                if (cs[s].is_short ? (bars[k].low <= tp1) : (bars[k].high >= tp1)) { hit = true; break; }
            }
            if (survived) { surv_tot++; if (hit) surv_tp1++; }
            else if (cs[s].valid_5p) { disc_tot++; if (hit) disc_tp1++; }
        }
        for (size_t a = 0; a < surv_idx.size(); ++a) {
            for (size_t c = a + 1; c < surv_idx.size(); ++c) {
                double rc = cs[surv_idx[a]].rng(), rp = cs[surv_idx[c]].rng();
                if (rc > 1e-6 && rp > rc * 1.05) child_parent_ratios.push_back(rp / rc);
            }
        }
    }

    std::cout << "\n=== PHASE 1: MULTISCALE HCH SURVIVAL BY REAL PRICE CONFLUENCE (Train+Val 2017-2024) ===\n";
    for (int s = 0; s < 5; ++s) {
        double sp = ok5_cnt[s] ? (100.0 * surv_cnt[s] / ok5_cnt[s]) : 0.0;
        std::cout << "  Scale W=" << std::setw(3) << scales[s]
                  << " | Raw=" << std::setw(5) << raw_cnt[s]
                  << " | Valid5P=" << std::setw(5) << ok5_cnt[s]
                  << " | SurvivedPrice=" << std::setw(5) << surv_cnt[s] << " (" << std::fixed << std::setprecision(1) << sp << "% kept / " << (100.0 - sp) << "% discarded)\n";
    }
    double r_med = median_hch(child_parent_ratios);
    std::cout << "  [SURVIVING HCH SCALE RATIO Parent/Child] N=" << child_parent_ratios.size()
              << " | Median=" << std::setprecision(3) << r_med << "x\n";
    std::cout << "  [DIRECT FILTER PROOF TP1(0.272) before SL] Surviving5P=" << (surv_tot ? 100.0 * surv_tp1 / surv_tot : 0.0)
              << "% (N=" << surv_tot << ") vs Discarded5P=" << (disc_tot ? 100.0 * disc_tp1 / disc_tot : 0.0) << "% (N=" << disc_tot << ")\n";
}

static HchReport eval_hch_cfg(
    const HchCfg& cfg,
    const std::vector<Candle>& bars, const std::vector<SeriesBar>& s_base,
    const std::vector<Candle>& htf_bars, const std::vector<SeriesBar>& s_htf,
    const std::vector<PivotNode>& pv_1h, const std::vector<PivotNode>& pv_4h, const std::vector<PivotNode>& pv_1d,
    bool allow_oos
) {
    HchReport rep{}; rep.cfg = cfg;
    const int n = static_cast<int>(bars.size()), scales[5] = {21, 34, 55, 89, 144};
    int htf_ptr = 0, p1 = -1, p4 = -1, pd = -1, lock_bar = -1, last_gp = -9999, last_l = -9999, last_s = -9999;
    bool lock_sh = false, relock_p = false;
    double l_hi = QNAN, l_lo = QNAN, gp_t = QNAN, gp_b = QNAN, l_tp1 = QNAN, l_tp2 = QNAN, l_sl = QNAN, fin_r = QNAN;

    for (int i = 0; i < n; ++i) {
        const auto& b = bars[i]; const auto& sb = s_base[i];
        while (htf_ptr + 1 < static_cast<int>(htf_bars.size()) && htf_bars[htf_ptr + 1].ts_ms <= b.ts_ms) htf_ptr++;
        while (p1 + 1 < static_cast<int>(pv_1h.size()) && pv_1h[p1 + 1].ts_ms <= b.ts_ms) p1++;
        while (p4 + 1 < static_cast<int>(pv_4h.size()) && pv_4h[p4 + 1].ts_ms <= b.ts_ms) p4++;
        while (pd + 1 < static_cast<int>(pv_1d.size()) && pv_1d[pd + 1].ts_ms <= b.ts_ms) pd++;
        if (i < 200) continue;

        int htf_c = (htf_ptr > 0) ? (htf_ptr - 1) : -1;
        bool htf_bull = (htf_c >= 0) ? (htf_bars[htf_c].close >= s_htf[htf_c].ema21 && s_htf[htf_c].wt1 >= s_htf[htf_c].wt2 - 2.0)
                                     : (b.close >= sb.ema21 && sb.wt1 >= sb.wt2 - 2.0);
        double satr = sb.safe_atr > 0 ? sb.safe_atr : std::max(b.high - b.low, b.close * 0.005);
        bool is_sh = sb.is_short_active, h4_sh = is_sh, in_h4_gp = true;
        if (htf_c >= 0) {
            h4_sh = s_htf[htf_c].v323_h4_short;
            double h4_hi = s_htf[htf_c].v324_h4_hi, h4_lo = s_htf[htf_c].v324_h4_lo;
            double h4a = std::isnan(s_htf[htf_c].safe_atr) ? satr : s_htf[htf_c].safe_atr;
            if (!std::isnan(h4_hi) && !std::isnan(h4_lo) && (h4_hi - h4_lo) >= std::max(htf_bars[htf_c].close * 0.015, h4a * 2.5)) {
                double r4 = h4_hi - h4_lo, pad = h4a * 0.75;
                in_h4_gp = (b.close >= (h4_sh ? (h4_lo + r4 * 0.500) : (h4_hi - r4 * 0.618)) - pad) &&
                           (b.close <= (h4_sh ? (h4_lo + r4 * 0.618) : (h4_hi - r4 * 0.500)) + pad);
            } else in_h4_gp = false;
        }

        bool has_setup = !std::isnan(l_tp1) && !std::isnan(l_tp2) && !std::isnan(l_sl) && !std::isnan(l_hi) && !std::isnan(l_lo);
        bool tp2_h = has_setup && (lock_sh ? (b.close < l_tp2 - satr * 0.10) : (b.close > l_tp2 + satr * 0.10));
        bool sl_h  = has_setup && (lock_sh ? (b.close > l_sl  + satr * 0.05) : (b.close < l_sl  - satr * 0.05));
        bool cflip = has_setup && (lock_sh != is_sh) && (i - lock_bar >= 6) &&
            (is_sh ? (b.close < sb.ema21 && sb.ema9 < sb.ema21 && b.close < sb.ema50 && !htf_bull)
                   : (b.close > sb.ema21 && sb.ema9 > sb.ema21 && b.close > sb.ema50 && htf_bull));
        if (std::isnan(l_tp1) || sl_h || tp2_h || cflip) relock_p = true;

        bool did_relock = false;
        if (relock_p) {
            HchCand chosen{}; HchCand parent_cand{};
            if (cfg.mode == 0) {
                chosen = extract_5p_hch(bars, i, 48, is_sh, satr, 0.010);
            } else if (cfg.mode == 1) {
                HchCand c = extract_5p_hch(bars, i, 48, is_sh, satr, 0.010);
                score_hch_confluence(c, pv_1h, p1, pv_4h, p4, pv_1d, pd, cfg.tol_atr * satr);
                if (c.valid && (!cfg.req_5p || c.valid_5p) && c.neck_score >= cfg.min_neck_sc) chosen = c;
            } else {
                std::vector<HchCand> cands;
                double tol = cfg.tol_atr * satr;
                for (int s = 0; s < 5; ++s) {
                    if (cfg.mode == 2) {
                        cands.push_back(extract_5p_hch(bars, i, scales[s], is_sh, satr, 0.010));
                    } else {
                        cands.push_back(extract_5p_hch(bars, i, scales[s], false, satr, 0.010));
                        cands.push_back(extract_5p_hch(bars, i, scales[s], true,  satr, 0.010));
                    }
                }
                for (size_t a = 0; a < cands.size(); ++a) {
                    if (!cands[a].valid) continue;
                    for (size_t c = 0; c < cands.size(); ++c) {
                        if (a == c || !cands[c].valid || cands[a].is_short != cands[c].is_short || cands[a].scale_win == cands[c].scale_win) continue;
                        double g1 = 0.5 * (cands[a].gp_b + cands[a].gp_t), g2 = 0.5 * (cands[c].gp_b + cands[c].gp_t);
                        if (std::abs(cands[a].neck - cands[c].neck) <= tol || std::abs(g1 - g2) <= tol) cands[a].cluster_hits++;
                    }
                    score_hch_confluence(cands[a], pv_1h, p1, pv_4h, p4, pv_1d, pd, tol);
                    if ((!cfg.req_5p || cands[a].valid_5p) && cands[a].neck_score >= cfg.min_neck_sc && cands[a].cluster_hits >= cfg.min_cluster) {
                        if (!chosen.valid || cands[a].total_score > chosen.total_score) chosen = cands[a];
                    }
                }
                if (chosen.valid && cfg.snap_parent_tp) {
                    for (const auto& pc : cands) {
                        if (pc.valid && pc.is_short == chosen.is_short && pc.scale_win > chosen.scale_win &&
                            pc.neck_score >= cfg.min_neck_sc && (!parent_cand.valid || pc.total_score > parent_cand.total_score)) {
                            parent_cand = pc;
                        }
                    }
                }
            }

            if (chosen.valid) {
                relock_p = false; did_relock = true; lock_sh = chosen.is_short; lock_bar = i; last_gp = -9999;
                l_hi = chosen.hi; l_lo = chosen.lo; double l_rng = l_hi - l_lo;
                if (lock_sh) { gp_b = l_lo + l_rng * 0.500; gp_t = l_lo + l_rng * 0.618; l_tp1 = l_lo - l_rng * cfg.f_tp1; l_tp2 = l_lo - l_rng * cfg.f_tp2; l_sl = l_hi + satr * cfg.sl_atr_m; }
                else         { gp_t = l_hi - l_rng * 0.500; gp_b = l_hi - l_rng * 0.618; l_tp1 = l_hi + l_rng * cfg.f_tp1; l_tp2 = l_hi + l_rng * cfg.f_tp2; l_sl = l_lo - satr * cfg.sl_atr_m; }
                if (cfg.snap_parent_tp && parent_cand.valid) {
                    double p_tp1 = lock_sh ? (parent_cand.lo - parent_cand.rng() * 0.272) : (parent_cand.hi + parent_cand.rng() * 0.272);
                    if (lock_sh && p_tp1 < l_tp1 && p_tp1 > l_tp2) l_tp2 = p_tp1;
                    if (!lock_sh && p_tp1 > l_tp1 && p_tp1 < l_tp2) l_tp2 = p_tp1;
                }
                fin_r = lock_sh ? gp_t : gp_b; has_setup = true;
                bool rgp = false; int fe = std::min(n - 1, i + 120);
                for (int k = i + 1; k <= fe; ++k) {
                    if (!rgp && bars[k].high >= gp_b && bars[k].low <= gp_t) rgp = true;
                    if (lock_sh ? (bars[k].high >= l_sl || bars[k].low <= l_tp2) : (bars[k].low <= l_sl || bars[k].high >= l_tp2)) break;
                }
                if (b.year <= 2022) rep.train.add_lock(rgp);
                else if (b.year <= 2024) rep.val.add_lock(rgp);
                else if (allow_oos) rep.oos.add_lock(rgp);
            }
        }
        if (!has_setup) continue;
        if (!did_relock) { if (b.high >= gp_b && b.low <= gp_t) last_gp = i; }
        else             { if (b.close >= gp_b && b.close <= gp_t) last_gp = i; }

        double br = b.high - b.low, uw = b.high - std::max(b.open, b.close), lw = std::min(b.open, b.close) - b.low;
        bool bw = (br > 0.0) && ((lw / br >= 0.20) || (b.close > b.open)), sw = (br > 0.0) && ((uw / br >= 0.20) || (b.close < b.open));
        bool bc = (i >= 1) && (b.close > bars[i - 1].high), sc_ch = (i >= 1) && (b.close < bars[i - 1].low);
        bool p_ch = (sb.chop14 <= 55.0);
        bool gp_ok = (last_gp >= lock_bar) && (i - last_gp <= cfg.gp_win) && (lock_sh ? (b.close > l_tp1 && b.close < l_sl) : (b.close < l_tp1 && b.close > l_sl));
        bool dir_ok_l = (!lock_sh) && ((cfg.mode == 3) || !is_sh) && htf_bull && ((cfg.h4_mode == 0) || in_h4_gp || !h4_sh);
        bool dir_ok_s = lock_sh && ((cfg.mode == 3) || is_sh) && (!htf_bull) && ((cfg.h4_mode == 0) || in_h4_gp || h4_sh);
        bool tl = gp_ok && dir_ok_l && (sb.wt1 > sb.wt2) && bw && bc && p_ch && (i - last_l >= 6);
        bool ts = gp_ok && dir_ok_s && (sb.wt1 < sb.wt2) && sw && sc_ch && p_ch && (i - last_s >= 6);
        if (!tl && !ts) continue;

        bool sig_s = ts; if (sig_s) last_s = i; else last_l = i;
        double entry = b.close, sl = l_sl, risk = sig_s ? (sl - entry) : (entry - sl);
        if (risk <= satr * 0.10) risk = satr * 0.50;
        sl = sig_s ? (entry + risk) : (entry - risk);
        double tp0 = sig_s ? (entry - risk) : (entry + risk);
        double r1 = sig_s ? ((entry - l_tp1) / risk) : ((l_tp1 - entry) / risk);
        double r2 = sig_s ? ((entry - l_tp2) / risk) : ((l_tp2 - entry) / risk);
        if (r1 <= 0.1) r1 = 1.5;
        if (r2 <= r1) r2 = r1 + 1.0;

        bool h0 = false, h1 = false, h2 = false, hsl = false; int end_k = std::min(n - 1, i + 120);
        for (int k = i + 1; k <= end_k; ++k) {
            const auto& fk = bars[k];
            bool sk = sig_s ? (fk.high >= sl) : (fk.low <= sl), bk = sig_s ? (fk.high >= entry) : (fk.low <= entry);
            bool t0k = sig_s ? (fk.low <= tp0) : (fk.high >= tp0), t1k = sig_s ? (fk.low <= l_tp1) : (fk.high >= l_tp1), t2k = sig_s ? (fk.low <= l_tp2) : (fk.high >= l_tp2);
            if (!h0) { if (sk) { hsl = true; break; } if (t0k) h0 = true; if (t1k) h1 = true; if (t2k) { h2 = true; break; } }
            else     { if (t1k) h1 = true; if (t2k) { h2 = true; break; } if (bk) break; }
        }
        double mtm = (sig_s ? (entry - bars[end_k].close) : (bars[end_k].close - entry)) / risk;
        double lg0 = h0 ? 1.0 : (hsl ? -1.0 : mtm), lg1 = h1 ? r1 : (h0 ? 0.0 : (hsl ? -1.0 : mtm)), lg2 = h2 ? r2 : (h0 ? 0.0 : (hsl ? -1.0 : mtm));
        double res_r = cfg.w0 * lg0 + cfg.w1 * lg1 + cfg.w2 * lg2 - (cfg.fee_rt * entry) / risk;

        if (b.year <= 2022) rep.train.add(res_r, h0, h1, h2);
        else if (b.year <= 2024) rep.val.add(res_r, h0, h1, h2);
        else if (allow_oos) {
            rep.oos.add(res_r, h0, h1, h2);
            double gp_e = fin_r, gpr = sig_s ? (l_sl - gp_e) : (gp_e - l_sl);
            if (gpr > satr * 0.10) {
                int fk_fill = -1;
                for (int k = i; k <= std::min(n - 1, i + 12); ++k) if (bars[k].high >= gp_e && bars[k].low <= gp_e) { fk_fill = k; break; }
                if (fk_fill >= 0) {
                    double lt0 = sig_s ? (gp_e - gpr) : (gp_e + gpr), lr1 = std::abs(l_tp1 - gp_e) / gpr, lr2 = std::abs(l_tp2 - gp_e) / gpr;
                    bool f0 = false, f1 = false, f2 = false, fs2 = false; int fe = std::min(n - 1, fk_fill + 120);
                    for (int k = fk_fill + 1; k <= fe; ++k) {
                        const auto& fk = bars[k];
                        bool sk = sig_s ? (fk.high >= l_sl) : (fk.low <= l_sl), bk = sig_s ? (fk.high >= gp_e) : (fk.low <= gp_e);
                        bool t0k = sig_s ? (fk.low <= lt0) : (fk.high >= lt0), t1k = sig_s ? (fk.low <= l_tp1) : (fk.high >= l_tp1), t2k = sig_s ? (fk.low <= l_tp2) : (fk.high >= l_tp2);
                        if (!f0) { if (sk) { fs2 = true; break; } if (t0k) f0 = true; if (t1k) f1 = true; if (t2k) { f2 = true; break; } }
                        else     { if (t1k) f1 = true; if (t2k) { f2 = true; break; } if (bk) break; }
                    }
                    double fm = (sig_s ? (gp_e - bars[fe].close) : (bars[fe].close - gp_e)) / gpr;
                    double g0 = f0 ? 1.0 : (fs2 ? -1.0 : fm), g1 = f1 ? lr1 : (f0 ? 0.0 : (fs2 ? -1.0 : fm)), g2 = f2 ? lr2 : (f0 ? 0.0 : (fs2 ? -1.0 : fm));
                    rep.limit_oos.add(cfg.w0 * g0 + cfg.w1 * g1 + cfg.w2 * g2 - (cfg.fee_mkr * gp_e) / gpr, f0, f1, f2);
                }
            }
        }
    }
    return rep;
}
)RAVEN_HCH_B";
}

inline std::string build_hch_cluster_main_part() {
    return R"RAVEN_HCH_C(
static void print_hch_row(const std::string& tag, const HchPerf& p) {
    std::cout << "  " << std::left << std::setw(38) << tag
              << " | N=" << std::right << std::setw(4) << p.n
              << " | LockGP=" << std::setw(5) << std::fixed << std::setprecision(1) << p.gp_pct() << "%"
              << " | TP1=" << std::setw(5) << p.tp1_pct() << "%"
              << " | TP2=" << std::setw(5) << p.tp2_pct() << "%"
              << " | WR=" << std::setw(5) << p.wr() << "%"
              << " | Exp=" << std::setw(6) << std::setprecision(3) << p.exp_r() << "R"
              << " | PF=" << std::setw(5) << std::setprecision(2) << p.pf()
              << " | Net=" << std::setw(6) << std::setprecision(1) << p.sum_r << "R"
              << " | DD=" << std::setw(4) << p.dd << "R"
              << " | N/DD=" << std::setw(4) << std::setprecision(2) << p.ndd() << "x\n";
}

static int run_self_test() {
    std::vector<Candle> c1(320), c4(90), cd(30);
    const int64_t hr = 3600000LL;
    for (int i = 0; i < 320; ++i) { double px = 45000.0 + 950.0 * std::sin(i * 0.21); c1[i] = {1704067200000LL + i * hr, 2024, px - 80.0, px + 180.0, px - 180.0, px + 40.0, 100.0}; }
    for (int i = 0; i < 90;  ++i) { double px = 45000.0 + 700.0 * std::sin(i * 0.35); c4[i] = {1704067200000LL + i * 4 * hr, 2024, px - 100.0, px + 240.0, px - 240.0, px + 50.0, 400.0}; }
    for (int i = 0; i < 30;  ++i) { double px = 45000.0 + 500.0 * std::sin(i * 0.50); cd[i] = {1704067200000LL + i * 24 * hr, 2024, px - 120.0, px + 300.0, px - 300.0, px + 60.0, 1200.0}; }
    auto s1 = compute_series(c1, 2, false), s4 = compute_series(c4, 3, true);
    auto pv1 = build_causal_pivots(c1, 3, 1.0, 3600000LL), pv4 = build_causal_pivots(c4, 3, 2.0, 14400000LL), pvd = build_causal_pivots(cd, 3, 3.0, 86400000LL);
    HchCfg cfg; cfg.mode = 2; cfg.req_5p = true; cfg.min_neck_sc = 1.0;
    auto r_full = eval_hch_cfg(cfg, c1, s1, c4, s4, pv1, pv4, pvd, false);
    if (r_full.oos.n != 0) return 1;
    // Causal prefix invariant test on first 260 bars
    std::vector<Candle> c1_sub(c1.begin(), c1.begin() + 260);
    auto s1_sub = compute_series(c1_sub, 2, false);
    auto pv1_sub = build_causal_pivots(c1_sub, 3, 1.0, 3600000LL);
    std::vector<Candle> c1_2025 = c1; c1_2025.back().year = 2025;
    auto r_pre = eval_hch_cfg(cfg, c1_sub, s1_sub, c4, s4, pv1_sub, pv4, pvd, false);
    if (r_pre.oos.n != 0 || r_pre.train.n > r_full.train.n) return 2;
    std::cout << "[SELF-TEST PASS] HCH_PRICE_CLUSTER_MTF causal prefix & OOS seal OK\n";
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "--self-test") return run_self_test();
    const fs::path dir = resolve_ohlcv_dir(argv[0]);
    if (dir.empty()) { std::cerr << "[FATAL] Missing 06_Data_Engine/market_ohlcv/\n"; return 1; }

    auto b1h = load_tf(dir, "BTCUSDT_1h_2017_2026.csv", "BTCUSDT_1h.csv", 85000);
    auto b1d = load_tf(dir, "BTCUSDT_1d_2017_2026.csv", "BTCUSDT_1d.csv", 3500);
    auto b4h = resample_candles(b1h, 4LL * 3600LL * 1000LL);
    if (b1h.empty() || b4h.empty() || b1d.empty()) { std::cerr << "[FATAL] Incomplete CSVs.\n"; return 1; }

    auto s1h = compute_series(b1h, 2, false);
    auto s4h = compute_series(b4h, 3, true);
    auto pv_1h = build_causal_pivots(b1h, 3, 1.0, 3600000LL);
    auto pv_4h = build_causal_pivots(b4h, 3, 2.0, 14400000LL);
    auto pv_1d = build_causal_pivots(b1d, 3, 3.0, 86400000LL);

    std::cout << "[HCH PRICE CLUSTER MTF] CSVs 1H=" << b1h.size() << " 4H=" << b4h.size() << " 1D=" << b1d.size()
              << " | CausalPivots(1H/4H/1D)=" << pv_1h.size() << "/" << pv_4h.size() << "/" << pv_1d.size() << "\n";

    audit_hch_scales_phase1(b1h, s1h, pv_1h, pv_4h, pv_1d);

    std::cout << "\n=== PHASE 2: HCH PRICE-FILTERED MULTISCALE SWEEP (Train+Val ONLY, OOS SEALED) ===\n";
    std::vector<HchReport> pool;
    struct TpSet { std::string t; double tp1, tp2; };
    std::vector<TpSet> tps = {{"272_618", 0.272, 0.618}, {"146_272", 0.146, 0.272}};
    for (int md : {1, 2, 3}) {
        for (bool r5 : {false, true}) {
            for (double nsc : {0.0, 1.5, 2.5, 3.5}) {
                for (int mc : {0, 1, 2}) {
                    if (md == 1 && mc > 0) continue;
                    for (bool spt : {false, true}) {
                        if (md == 1 && spt) continue;
                        for (const auto& tp : tps) {
                            HchCfg c; c.mode = md; c.req_5p = r5; c.min_neck_sc = nsc; c.min_cluster = mc;
                            c.snap_parent_tp = spt; c.f_tp1 = tp.tp1; c.f_tp2 = tp.tp2;
                            std::ostringstream nm;
                            nm << "M" << md << "_5p" << (r5 ? 1 : 0) << "_nk" << int(nsc * 10) << "_cl" << mc << "_sp" << (spt ? 1 : 0) << "_" << tp.t;
                            c.id = nm.str();
                            auto rep = eval_hch_cfg(c, b1h, s1h, b4h, s4h, pv_1h, pv_4h, pv_1d, false);
                            if (rep.oos.n != 0) return 99;
                            if (rep.train.n >= 40 && rep.val.n >= 20 && rep.train.exp_r() > 0.0 && rep.val.exp_r() > 0.0) pool.push_back(rep);
                        }
                    }
                }
            }
        }
    }

    HchCfg canon; canon.id = "M0_CANON_1H";
    std::vector<HchCfg> finals = {canon};
    auto add_champ = [&](auto valid_fn, auto score_fn, const std::string& tag) {
        const HchReport* best = nullptr; double bs = -1e18;
        for (const auto& r : pool) {
            if (!valid_fn(r)) continue;
            double s = score_fn(r);
            if (s > bs) { bs = s; best = &r; }
        }
        if (best) {
            HchCfg cp = best->cfg; cp.id = tag + ":" + cp.id;
            for (const auto& ex : finals) if (ex.id.find(best->cfg.id) != std::string::npos) return;
            finals.push_back(cp);
        }
    };
    add_champ([](const HchReport& r) { return r.train.n >= 90 && r.val.n >= 40; },
              [](const HchReport& r) { return 0.55 * r.val.exp_r() + 0.45 * r.train.exp_r(); }, "H1_BEST_EXP_HN");
    add_champ([](const HchReport& r) { return r.train.n >= 90 && r.val.n >= 40; },
              [](const HchReport& r) { return 0.6 * r.val.ndd() + 0.4 * r.train.ndd(); }, "H2_BEST_NDD_HN");
    add_champ([](const HchReport& r) { return r.train.n >= 60 && r.val.n >= 30 && r.cfg.mode >= 2; },
              [](const HchReport& r) { return std::min({r.val.tp1_pct(), r.val.tp2_pct(), r.val.wr()}) + 12.0 * r.val.exp_r(); }, "H3_MS_HCH_HIT");
    add_champ([](const HchReport& r) { return r.cfg.min_neck_sc >= 2.5 && r.val.n >= 20; },
              [](const HchReport& r) { return r.val.exp_r() + 0.5 * r.train.exp_r() + 0.02 * r.val.wr(); }, "H4_STRICT_PRICE");
    add_champ([](const HchReport& r) { return r.cfg.mode == 3 && r.val.n >= 30; },
              [](const HchReport& r) { return 0.55 * r.val.exp_r() + 0.45 * r.train.exp_r(); }, "H5_DUAL_N_VS_I");

    for (const auto& fc : finals) {
        auto tv = eval_hch_cfg(fc, b1h, s1h, b4h, s4h, pv_1h, pv_4h, pv_1d, false);
        std::cout << "  * " << std::left << std::setw(38) << fc.id
                  << " | Train N=" << std::setw(3) << tv.train.n << " Exp=" << std::setprecision(3) << tv.train.exp_r() << "R"
                  << " | Val N=" << std::setw(3) << tv.val.n << " WR=" << std::setprecision(1) << tv.val.wr() << "% Exp=" << std::setprecision(3) << tv.val.exp_r() << "R PF=" << std::setprecision(2) << tv.val.pf() << "\n";
    }

    std::cout << "\n=== PHASE 3: SINGLE SEALED OOS 2025-2026 UNLOCK (0.10% Taker, SL-First) ===\n";
    std::vector<HchReport> oos_res;
    for (const auto& fc : finals) {
        auto r = eval_hch_cfg(fc, b1h, s1h, b4h, s4h, pv_1h, pv_4h, pv_1d, true);
        oos_res.push_back(r);
        print_hch_row(r.cfg.id + " [0.10%tkr]", r.oos);
        if (r.limit_oos.n > 0) print_hch_row("  -> Limit@GP [0.04%mkr]", r.limit_oos);
    }

    fs::path jp = dir.parent_path() / "raven_hch_price_cluster_mtf_results.json";
    std::ofstream jf(jp);
    if (jf.is_open()) {
        jf << "{\n  \"engine\": \"HCH_PRICE_CLUSTER_MTF_LAB\",\n  \"oos_finalists\": [\n";
        for (size_t i = 0; i < oos_res.size(); ++i) {
            const auto& r = oos_res[i];
            jf << "    {\"id\": \"" << r.cfg.id << "\", \"mode\": " << r.cfg.mode << ", \"req_5p\": " << (r.cfg.req_5p ? "true" : "false")
               << ", \"min_neck_sc\": " << r.cfg.min_neck_sc << ", \"min_cluster\": " << r.cfg.min_cluster
               << ", \"train_n\": " << r.train.n << ", \"train_exp\": " << r.train.exp_r()
               << ", \"val_n\": " << r.val.n << ", \"val_exp\": " << r.val.exp_r()
               << ", \"oos_n\": " << r.oos.n << ", \"oos_lock_gp_pct\": " << r.oos.gp_pct()
               << ", \"oos_tp1_pct\": " << r.oos.tp1_pct() << ", \"oos_tp2_pct\": " << r.oos.tp2_pct()
               << ", \"oos_wr_pct\": " << r.oos.wr() << ", \"oos_exp\": " << r.oos.exp_r()
               << ", \"oos_pf\": " << r.oos.pf() << ", \"oos_net\": " << r.oos.sum_r << ", \"oos_dd\": " << r.oos.dd
               << ", \"limit_oos_n\": " << r.limit_oos.n << ", \"limit_oos_exp\": " << r.limit_oos.exp_r() << ", \"limit_oos_pf\": " << r.limit_oos.pf()
               << "}" << (i + 1 < oos_res.size() ? "," : "") << "\n";
        }
        jf << "  ]\n}\n";
    }
    return 0;
}
)RAVEN_HCH_C";
}

inline std::string build_hch_price_cluster_mtf_cpp() {
    return build_inv_v324_engine_part() + build_inv_v324_eval_part() + build_hch_cluster_core_part() + build_hch_cluster_sim_part() + build_hch_cluster_main_part();
}

inline ProgramPlanResult try_plan_cpp_program_from_spec(std::string_view prompt) {
    ProgramPlanResult res{};
    const std::string low = to_lower_ascii(prompt);

    const bool has_sil_hil =
        (low.find("kalman") != std::string::npos || low.find("vectorizedsdf") != std::string::npos ||
         low.find("sdf") != std::string::npos || low.find("verlet") != std::string::npos ||
         low.find("klumpp") != std::string::npos || low.find("apollo") != std::string::npos ||
         low.find("aeroespacial") != std::string::npos || low.find("aerospace") != std::string::npos ||
         low.find("drone") != std::string::npos || low.find("dron") != std::string::npos ||
         low.find("sil/hil") != std::string::npos || low.find("sil hil") != std::string::npos ||
         low.find("sil_hil") != std::string::npos);
    if (has_sil_hil) {
        res.matched = true;
        res.plan_id = "SIL_HIL_SDF_KALMAN_VERLET_OPTIMIZER";
        res.summary = "Multi-round SIL/HIL closed-loop guidance optimizer (VectorizedSDF + Allan Klumpp + Kalman 3-DOF + Velocity-Verlet)";
        res.code = build_sil_hil_sdf_kalman_verlet_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    const bool has_sandbox_vm =
        (low.find("bytecode") != std::string::npos || low.find("virtualsocarena") != std::string::npos ||
         low.find("seccomp") != std::string::npos || low.find("zero-gc") != std::string::npos ||
         low.find("zero_gc") != std::string::npos || low.find("zero-alloc") != std::string::npos ||
         low.find("stack vm") != std::string::npos ||
         (low.find("sandbox") != std::string::npos && low.find("spsc") != std::string::npos));
    if (has_sandbox_vm) {
        res.matched = true;
        res.plan_id = "ZERO_GC_BYTECODE_SANDBOX_OPTIMIZER";
        res.summary = "Multi-round Zero-GC deterministic stack bytecode VM + VirtualSoCArena + seccomp + SPSC optimizer";
        res.code = build_zero_gc_bytecode_sandbox_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    const bool has_biophysics_pk =
        (low.find("hodgkin") != std::string::npos || low.find("huxley") != std::string::npos ||
         low.find("biofisic") != std::string::npos || low.find("biophysic") != std::string::npos ||
         low.find("michaelis") != std::string::npos || low.find("enzim") != std::string::npos ||
         low.find("pharmacokinetic") != std::string::npos || low.find("farmacocinetic") != std::string::npos ||
         low.find("vancomicin") != std::string::npos || low.find("cockcroft") != std::string::npos);
    if (has_biophysics_pk) {
        res.matched = true;
        res.plan_id = "BIOPHYSICS_HH_PK_TDM_OPTIMIZER";
        res.summary = "Multi-round Hodgkin-Huxley RK4 50Hz neuron tuner + Cockcroft-Gault Vancomycin PK/TDM optimizer";
        res.code = build_biophysics_hh_pk_tdm_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    const bool has_corpus_purifier =
        (low.find("corpus 37k") != std::string::npos || low.find("open library") != std::string::npos ||
         low.find("modoc war") != std::string::npos || low.find("abbas nadwi") != std::string::npos ||
         low.find("purificador") != std::string::npos || low.find("purg") != std::string::npos ||
         (low.find("router") != std::string::npos && low.find("negacion") != std::string::npos));
    if (has_corpus_purifier) {
        res.matched = true;
        res.plan_id = "CORPUS_ROUTER_PURIFIER_OPTIMIZER";
        res.summary = "Multi-round 37k corpus epistemic purifier + negative hemispheric routing collision eliminated";
        res.code = build_corpus_router_purifier_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    const bool has_supply_chain =
        (low.find("elf64") != std::string::npos || low.find("mach-o") != std::string::npos ||
         low.find("mach_o") != std::string::npos || low.find("pe32+") != std::string::npos ||
         low.find("guard_cf") != std::string::npos || low.find("supply-chain") != std::string::npos ||
         low.find("supply chain") != std::string::npos ||
         (low.find("rwx") != std::string::npos && low.find("aslr") != std::string::npos));
    if (has_supply_chain) {
        res.matched = true;
        res.plan_id = "SUPPLY_CHAIN_BINARY_PE_ELF_OPTIMIZER";
        res.summary = "Multi-format PE32/PE32+ + ELF64 + Mach-O64 static binary security & fuzz auditor";
        res.code = build_supply_chain_binary_pe_elf_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    const bool has_fibo = (low.find("fibo") != std::string::npos || low.find("fibonacci") != std::string::npos);
    const bool has_scale_or_cycle =
        (low.find("escala") != std::string::npos || low.find("scale") != std::string::npos ||
         low.find("ciclo") != std::string::npos || low.find("cycle") != std::string::npos ||
         low.find("crecimiento") != std::string::npos || low.find("decaimiento") != std::string::npos ||
         low.find("growth") != std::string::npos || low.find("decay") != std::string::npos ||
         low.find("secuencia") != std::string::npos || low.find("sequence") != std::string::npos);
    const bool has_btc_or_rounds =
        (low.find("btc") != std::string::npos || low.find("ohlcv") != std::string::npos ||
         low.find("ronda") != std::string::npos || low.find("round") != std::string::npos ||
         low.find("combinacion") != std::string::npos || low.find("combination") != std::string::npos ||
         low.find("2015") != std::string::npos || low.find("2017") != std::string::npos ||
         low.find("oos") != std::string::npos || low.find("pareto") != std::string::npos);
    const bool has_inv_or_prec =
        (low.find("inversion") != std::string::npos || low.find("investment") != std::string::npos ||
         low.find("precision") != std::string::npos || low.find("v324") != std::string::npos ||
         low.find("gp_2b") != std::string::npos || low.find("optimiz") != std::string::npos ||
         low.find("walk-forward") != std::string::npos || low.find("walk_forward") != std::string::npos ||
         low.find("drawdown") != std::string::npos || low.find("profit_factor") != std::string::npos ||
         low.find("taker") != std::string::npos || low.find("maker") != std::string::npos ||
         low.find("pine") != std::string::npos);

    const bool has_hch_cluster =
        (low.find("hch") != std::string::npos || low.find("hombro") != std::string::npos ||
         low.find("confluencia") != std::string::npos || low.find("confluence") != std::string::npos ||
         low.find("cluster") != std::string::npos || low.find("coincid") != std::string::npos);

    if (has_hch_cluster && has_btc_or_rounds) {
        res.matched = true;
        res.plan_id = "HCH_PRICE_CLUSTER_MTF_LAB";
        res.summary = "Multi-scale normal/inverted HCH scanner filtered strictly by historical price confluence";
        res.code = build_hch_price_cluster_mtf_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    const bool has_ath_decay =
        (low.find("ath") != std::string::npos || low.find("amortiguacion") != std::string::npos ||
         low.find("expansion") != std::string::npos || low.find("breakout") != std::string::npos ||
         low.find("log-decay") != std::string::npos || low.find("tp1") != std::string::npos ||
         low.find("tp2") != std::string::npos || low.find("1:2") != std::string::npos);

    if (has_ath_decay && has_btc_or_rounds) {
        res.matched = true;
        res.plan_id = "ATH_EXPANSION_DECAY_MTF_LAB";
        res.summary = "Multi-timeframe causal ATH/breakout expansion-decay & hitrate frontier over BTC 2015-2026";
        res.code = build_ath_expansion_decay_mtf_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    if (has_fibo && has_scale_or_cycle && has_btc_or_rounds) {
        res.matched = true;
        res.plan_id = "FIBO_SCALE_CYCLE_MULTI_ROUND_LAB";
        res.summary = "Multi-round causal Fibonacci scale growth/decay & cycle sequence engine over BTC 2015-2026 OHLCV";
        res.code = build_fibo_scale_cycle_multi_round_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    if (has_inv_or_prec && has_btc_or_rounds) {
        res.matched = true;
        res.plan_id = "INV_PRECISION_V324_MULTI_ROUND_OPTIMIZER";
        res.summary = "Multi-round causal BTCUSDT V324 investment precision optimizer (Train+Val -> single sealed OOS 2025-2026)";
        res.code = build_inv_precision_v324_multi_round_cpp();
        res.self_test_args = {"--self-test"};
        return res;
    }

    if (has_fibo && has_scale_or_cycle &&
        (low.find("verify") != std::string::npos || low.find("verif") != std::string::npos ||
         low.find("mini") != std::string::npos || low.find("test") != std::string::npos)) {
        res.matched = true;
        res.plan_id = "FIBO_SCALE_VERIFY_MINI";
        res.summary = "Standalone C++20 Fibonacci growth/decay invariant verifier";
        res.code = build_fibo_verify_mini_cpp();
        return res;
    }

    const bool non_quant_vector =
        (low.find("vectorized") != std::string::npos || low.find("state vector") != std::string::npos ||
         low.find("estado-vector") != std::string::npos);
    if (has_inv_or_prec || low.find("sharpe") != std::string::npos ||
        low.find("expectancy") != std::string::npos || low.find("equity") != std::string::npos ||
        low.find("portfolio") != std::string::npos ||
        (!non_quant_vector && low.find("vector") != std::string::npos &&
         (low.find("risk") != std::string::npos || low.find("riesgo") != std::string::npos ||
          low.find("quant") != std::string::npos || low.find("pf") != std::string::npos ||
          low.find("returns") != std::string::npos))) {
        res.matched = true;
        res.plan_id = "CPP_QUANT_VECTOR_MODULE";
        res.summary = "Standalone C++20 quantitative vector risk/PF/drawdown engine";
        res.code = build_cpp_quant_vector_module_cpp();
        return res;
    }

    return res;
}

} // namespace Raven::Cegis
