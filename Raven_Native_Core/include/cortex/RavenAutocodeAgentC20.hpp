#pragma once
// ============================================================================
// NIRVEN LABS DEEP TECH - RAVEN AUTONOMOUS CODING AGENT C++20 (ETAPA 1 + 2A)
// Closed Loop: Plan -> Skeleton+Symbols -> Patch/Synthesize -> g++ Diagnostic
//              -> Gate -> Compile & Execute Unit Test -> Atomic Rollback / RLVR
// Architecture: ISO C++20 Puro | Zero External Deps | Fail-Closed Candado +R
// ============================================================================

#include "core/MiniJsonC20.hpp"
#include "cortex/AuxiliaryEnginesC20.hpp"
#include "cortex/CodegenSynthesizerC20.hpp"
#include "cortex/RavenGenerativeModel.hpp"
#include "cortex/RavenCegisPlannerC20.hpp"
#include "cortex/SovereignChatTelemetry.hpp"
#include "security/Sha256.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace Raven::Autocode {

namespace fs = std::filesystem;
using Raven::Core::Json::JsonArray;
using Raven::Core::Json::JsonObject;
using Raven::Core::Json::JsonValue;

inline std::string sanitize_bom_and_zwsp(std::string_view input) {
    std::string s(input);
    if (s.size() >= 3U && static_cast<unsigned char>(s[0]) == 0xEFU &&
        static_cast<unsigned char>(s[1]) == 0xBBU && static_cast<unsigned char>(s[2]) == 0xBFU) {
        s.erase(0, 3U);
    }
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (i + 2U < s.size() && static_cast<unsigned char>(s[i]) == 0xE2U &&
            static_cast<unsigned char>(s[i + 1]) == 0x80U &&
            (static_cast<unsigned char>(s[i + 2]) == 0x8BU ||
             static_cast<unsigned char>(s[i + 2]) == 0x8CU ||
             static_cast<unsigned char>(s[i + 2]) == 0x8DU)) {
            i += 3U;
            continue;
        }
        if (s[i] == '\r' && i + 1U < s.size() && s[i + 1] == '\n') {
            ++i;
            continue;
        }
        out.push_back(s[i++]);
    }
    return out;
}

inline int run_command_captured(const std::string& cmd, std::string& out_text) {
    out_text.clear();
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hRead = nullptr;
    HANDLE hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return -1;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;

    PROCESS_INFORMATION pi{};
    std::string mutable_cmd = cmd;
    const BOOL ok = CreateProcessA(
        nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(hWrite);
    if (!ok) {
        CloseHandle(hRead);
        return -1;
    }

    char buf[4096];
    DWORD bytes_read = 0;
    std::string raw;
    while (ReadFile(hRead, buf, sizeof(buf), &bytes_read, nullptr) && bytes_read > 0) {
        raw.append(buf, bytes_read);
    }
    CloseHandle(hRead);

    WaitForSingleObject(pi.hProcess, 60000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    out_text = sanitize_bom_and_zwsp(raw);
    return static_cast<int>(exit_code);
}

inline std::string make_unified_preview(std::string_view before, std::string_view after) {
    const auto b_lines = Raven::Auxiliary::split_lines_lf(before);
    const auto a_lines = Raven::Auxiliary::split_lines_lf(after);
    std::ostringstream os;
    size_t changes = 0;
    const size_t n = std::max(b_lines.size(), a_lines.size());
    for (size_t i = 0; i < n && changes < 24U; ++i) {
        const std::string bv = (i < b_lines.size()) ? b_lines[i] : "";
        const std::string av = (i < a_lines.size()) ? a_lines[i] : "";
        if (bv != av) {
            if (i < b_lines.size()) os << "-L" << (i + 1U) << ": " << bv << "\n";
            if (i < a_lines.size()) os << "+L" << (i + 1U) << ": " << av << "\n";
            ++changes;
        }
    }
    return os.str();
}

inline Raven::Generative::CppPromptSymbols extract_full_file_symbols(
    const fs::path& active_root,
    const std::string& rel_or_name,
    const std::string& code,
    const std::string& lang,
    int64_t* out_skeleton_count = nullptr,
    std::string* out_skeleton_text = nullptr) {
    JsonValue sk_req = JsonValue::make_object();
    if (!rel_or_name.empty()) sk_req["file"] = rel_or_name;
    sk_req["code"] = code;
    sk_req["language"] = lang;
    const JsonValue sk_res = Raven::Auxiliary::handle_skeleton(active_root, sk_req);
    if (out_skeleton_count) *out_skeleton_count = sk_res.value_int("skeleton_symbols", 0);
    if (out_skeleton_text) *out_skeleton_text = sk_res.value_str("skeleton", "");

    Raven::Generative::CppPromptSymbols syms =
        Raven::Generative::RavenGenerativeEngine::parse_cpp_symbols_public(code);
    if (sk_res.value_bool("ok", false)) {
        const auto sk_syms =
            Raven::Generative::RavenGenerativeEngine::parse_cpp_symbols_public(
                sk_res.value_str("skeleton", ""));
        Raven::Generative::RavenGenerativeEngine::merge_cpp_symbols_public(syms, sk_syms);
    }
    return syms;
}

inline bool find_struct_closing_brace(std::string_view src,
                                      std::string_view struct_name,
                                      size_t& out_body_open,
                                      size_t& out_body_close) {
    for (const char* kw : {"struct ", "class "}) {
        size_t pos = 0;
        while ((pos = src.find(kw, pos)) != std::string_view::npos) {
            const size_t name_start = pos + std::string_view(kw).size();
            if (pos > 0 && (std::isalnum(static_cast<unsigned char>(src[pos - 1])) || src[pos - 1] == '_')) {
                pos = name_start;
                continue;
            }
            if (src.substr(name_start, struct_name.size()) == struct_name) {
                const size_t after_name = name_start + struct_name.size();
                if (after_name < src.size() &&
                    (std::isalnum(static_cast<unsigned char>(src[after_name])) || src[after_name] == '_')) {
                    pos = after_name;
                    continue;
                }
                const size_t brace_open = src.find('{', after_name);
                const size_t semi_before = src.find(';', after_name);
                if (brace_open == std::string_view::npos || (semi_before != std::string_view::npos && semi_before < brace_open)) {
                    pos = after_name;
                    continue; // forward declaration
                }
                int depth = 0;
                bool in_str = false;
                bool in_chr = false;
                bool esc = false;
                for (size_t i = brace_open; i < src.size(); ++i) {
                    const char ch = src[i];
                    if (in_str || in_chr) {
                        if (esc) esc = false;
                        else if (ch == '\\') esc = true;
                        else if (in_str && ch == '"') in_str = false;
                        else if (in_chr && ch == '\'') in_chr = false;
                        continue;
                    }
                    if (ch == '/' && i + 1U < src.size() && src[i + 1] == '/') {
                        while (i < src.size() && src[i] != '\n') ++i;
                        continue;
                    }
                    if (ch == '"') { in_str = true; continue; }
                    if (ch == '\'') { in_chr = true; continue; }
                    if (ch == '{') ++depth;
                    else if (ch == '}') {
                        --depth;
                        if (depth == 0) {
                            out_body_open = brace_open;
                            out_body_close = i;
                            return true;
                        }
                    }
                }
            }
            pos = name_start;
        }
    }
    return false;
}

inline bool apply_add_struct_field(std::string_view orig,
                                   std::string_view target_struct,
                                   std::string_view field_type,
                                   std::string_view field_name,
                                   std::string_view default_val,
                                   std::string& updated,
                                   std::string& reason) {
    size_t bo = 0, bc = 0;
    if (!find_struct_closing_brace(orig, target_struct, bo, bc)) {
        reason = "STRUCT_NOT_FOUND:" + std::string(target_struct);
        return false;
    }
    const std::string_view body = orig.substr(bo, bc - bo);
    if (body.find(field_name) != std::string_view::npos) {
        reason = "FIELD_ALREADY_EXISTS";
        updated = std::string(orig);
        return true;
    }
    std::ostringstream decl;
    decl << "    " << field_type << " " << field_name;
    if (!default_val.empty()) decl << "{" << default_val << "}";
    decl << ";\n";

    updated = std::string(orig);
    size_t ins = bc;
    while (ins > bo && updated[ins - 1] != '\n') --ins;
    updated.insert(ins, decl.str());
    return true;
}

inline bool apply_add_getter(std::string_view orig,
                             std::string_view target_struct,
                             std::string_view ret_type,
                             std::string_view getter_name,
                             std::string_view field_expr,
                             std::string& updated,
                             std::string& reason) {
    size_t bo = 0, bc = 0;
    if (!find_struct_closing_brace(orig, target_struct, bo, bc)) {
        reason = "STRUCT_NOT_FOUND:" + std::string(target_struct);
        return false;
    }
    const std::string_view body = orig.substr(bo, bc - bo);
    if (body.find(std::string(getter_name) + "(") != std::string_view::npos) {
        reason = "GETTER_ALREADY_EXISTS";
        updated = std::string(orig);
        return true;
    }
    std::ostringstream fn;
    fn << "    [[nodiscard]] " << ret_type << " " << getter_name << "() const noexcept { return " << field_expr << "; }\n";
    updated = std::string(orig);
    size_t ins = bc;
    while (ins > bo && updated[ins - 1] != '\n') --ins;
    updated.insert(ins, fn.str());
    return true;
}

inline bool apply_pine_bool_update(std::string_view orig,
                                   std::string_view input_name,
                                   bool new_val,
                                   std::string_view label_desc,
                                   std::string_view group_name,
                                   std::string& updated,
                                   std::string& reason) {
    updated = std::string(orig);
    const std::string val_str = new_val ? "true" : "false";
    // Escaneo tolerante a alineacion multi-espacio: bool <ws+> <input_name> <ws*|=> ... input.bool(...)
    size_t scan_pos = 0;
    while (scan_pos < updated.size()) {
        const size_t eol = updated.find('\n', scan_pos);
        const size_t line_end = (eol == std::string::npos) ? updated.size() : eol;
        size_t p = scan_pos;
        while (p < line_end && (updated[p] == ' ' || updated[p] == '\t')) ++p;
        if (p + 5U <= line_end && updated.compare(p, 4U, "bool") == 0 &&
            (updated[p + 4U] == ' ' || updated[p + 4U] == '\t')) {
            size_t q = p + 4U;
            while (q < line_end && (updated[q] == ' ' || updated[q] == '\t')) ++q;
            if (q + input_name.size() <= line_end &&
                updated.compare(q, input_name.size(), input_name.data(), input_name.size()) == 0) {
                const size_t after_id = q + input_name.size();
                const bool boundary_ok = (after_id == line_end) ||
                                         updated[after_id] == ' ' || updated[after_id] == '\t' || updated[after_id] == '=';
                if (boundary_ok) {
                    const std::string_view line(updated.data() + scan_pos, line_end - scan_pos);
                    const size_t in_pos = line.find("input.bool(");
                    if (in_pos == std::string_view::npos) {
                        reason = "NOT_INPUT_BOOL_LINE";
                        return false;
                    }
                    size_t a = scan_pos + in_pos + 11U;
                    while (a < line_end && updated[a] == ' ') ++a;
                    if (a + 4U <= line_end && updated.compare(a, 4U, "true") == 0) {
                        updated.replace(a, 4U, val_str);
                        return true;
                    }
                    if (a + 5U <= line_end && updated.compare(a, 5U, "false") == 0) {
                        updated.replace(a, 5U, val_str);
                        return true;
                    }
                    reason = "UNEXPECTED_INPUT_BOOL_ARG";
                    return false;
                }
            }
        }
        if (eol == std::string::npos) break;
        scan_pos = eol + 1U;
    }

    const size_t grp_pos = updated.find(group_name);
    if (grp_pos == std::string::npos) {
        reason = "PINE_INPUT_OR_GROUP_NOT_FOUND";
        return false;
    }
    size_t insert_at = updated.find('\n', grp_pos);
    insert_at = (insert_at == std::string::npos) ? updated.size() : (insert_at + 1U);
    const std::string desc = label_desc.empty() ? std::string(input_name) : std::string(label_desc);
    const std::string line = "bool " + std::string(input_name) + " = input.bool(" + val_str + ", \"" + desc + "\", group=" + std::string(group_name) + ")\n";
    updated.insert(insert_at, line);
    return true;
}

inline bool apply_replace_hardcoded_path(std::string_view orig,
                                         std::string_view target_lit,
                                         std::string_view replacement_expr,
                                         std::string& updated,
                                         std::string& reason) {
    updated = std::string(orig);
    size_t pos = updated.find(target_lit);
    if (pos == std::string::npos) {
        reason = "HARDCODED_PATH_NOT_FOUND";
        return false;
    }
    while (pos != std::string::npos) {
        updated.replace(pos, target_lit.size(), replacement_expr);
        pos = updated.find(target_lit, pos + replacement_expr.size());
    }
    return true;
}

inline bool apply_gpp_diagnostic_repair_once(std::string& code,
                                             const Raven::Generative::GppDiagnostic& err) {
    if (!err.parsed) return false;
    if (err.message.find("expected ';' before '}'") != std::string::npos ||
        err.message.find("expected ',' or ';' before '}'") != std::string::npos) {
        int line_no = 1;
        size_t pos = 0;
        while (pos < code.size() && line_no < err.line) {
            if (code[pos] == '\n') ++line_no;
            ++pos;
        }
        const size_t brace = code.find('}', pos);
        if (brace != std::string::npos) {
            code.insert(brace, ";");
            return true;
        }
    }
    if ((err.message.find("expected ';' at end of member declaration") != std::string::npos ||
         err.message.find("expected ';' at end of declaration") != std::string::npos ||
         err.message.find("expected ';' after") != std::string::npos) && err.line >= 1) {
        auto get_line_eol = [&](int target_line, size_t& out_pos, size_t& out_eol) {
            int ln = 1;
            size_t p = 0;
            while (p < code.size() && ln < target_line) {
                if (code[p] == '\n') ++ln;
                ++p;
            }
            size_t e = code.find('\n', p);
            if (e == std::string::npos) e = code.size();
            while (e > p && (code[e - 1] == ' ' || code[e - 1] == '\r')) --e;
            out_pos = p;
            out_eol = e;
        };
        size_t pos = 0, eol = 0;
        get_line_eol(err.line, pos, eol);
        const char last_ch = (eol > pos) ? code[eol - 1] : '\0';
        if ((last_ch == '}' || last_ch == ';') && err.line > 1) {
            size_t p_pos = 0, p_eol = 0;
            get_line_eol(err.line - 1, p_pos, p_eol);
            if (p_eol > p_pos && code[p_eol - 1] != ';' && code[p_eol - 1] != '{' && code[p_eol - 1] != '}') {
                code.insert(p_eol, ";");
                return true;
            }
        }
        if (eol > pos && last_ch != ';' && last_ch != '{' && last_ch != '}') {
            code.insert(eol, ";");
            return true;
        }
    }
    if ((err.message.find("expected ';' before") != std::string::npos ||
         err.message.find("expected ',' or ';' before") != std::string::npos) && err.line > 1) {
        int line_no = 1;
        size_t pos = 0;
        while (pos < code.size() && line_no < (err.line - 1)) {
            if (code[pos] == '\n') ++line_no;
            ++pos;
        }
        size_t eol = code.find('\n', pos);
        if (eol == std::string::npos) eol = code.size();
        while (eol > pos && (code[eol - 1] == ' ' || code[eol - 1] == '\r')) --eol;
        if (eol > pos && code[eol - 1] != ';' && code[eol - 1] != '{' && code[eol - 1] != '}') {
            code.insert(eol, ";");
            return true;
        }
    }
    if (err.message.find("expected '}' at end of input") != std::string::npos ||
        err.message.find("at end of input") != std::string::npos ||
        err.message.find("expected '}'") != std::string::npos) {
        code += "\n}\n";
        return true;
    }
    if ((err.message.find("'uint64_t' has not been declared") != std::string::npos ||
         err.message.find("'uint64_t' does not name a type") != std::string::npos ||
         err.message.find("'uint32_t' does not name a type") != std::string::npos ||
         err.message.find("'uint8_t' does not name a type") != std::string::npos ||
         err.message.find("'int64_t' does not name a type") != std::string::npos ||
         err.message.find("unknown type name 'uint64_t'") != std::string::npos ||
         err.message.find("unknown type name 'uint32_t'") != std::string::npos ||
         err.message.find("unknown type name 'uint8_t'") != std::string::npos ||
         err.message.find("unknown type name 'int64_t'") != std::string::npos) &&
        code.find("<cstdint>") == std::string::npos) {
        if (code.rfind("#pragma once", 0) == 0) {
            const size_t nl = code.find('\n');
            if (nl != std::string::npos) code.insert(nl + 1U, "#include <cstdint>\n");
            else code = "#include <cstdint>\n" + code;
        } else {
            code = "#include <cstdint>\n" + code;
        }
        return true;
    }
    if ((err.message.find("'size_t' has not been declared") != std::string::npos ||
         err.message.find("'size_t' does not name a type") != std::string::npos ||
         err.message.find("unknown type name 'size_t'") != std::string::npos) &&
        code.find("<cstddef>") == std::string::npos) {
        if (code.rfind("#pragma once", 0) == 0) {
            const size_t nl = code.find('\n');
            if (nl != std::string::npos) code.insert(nl + 1U, "#include <cstddef>\n");
            else code = "#include <cstddef>\n" + code;
        } else {
            code = "#include <cstddef>\n" + code;
        }
        return true;
    }
    if (err.message.find("string_view") != std::string::npos &&
        err.message.find("does not name a type") != std::string::npos &&
        code.find("<string_view>") == std::string::npos) {
        code = "#include <string_view>\n" + code;
        return true;
    }
    if ((err.message.find("vector") != std::string::npos || err.message.find("std::vector") != std::string::npos) &&
        code.find("<vector>") == std::string::npos) {
        code = "#include <vector>\n" + code;
        return true;
    }
    if ((err.message.find("sqrt") != std::string::npos || err.message.find("fabs") != std::string::npos ||
         err.message.find("abs") != std::string::npos || err.message.find("cmath") != std::string::npos) &&
        code.find("<cmath>") == std::string::npos) {
        code = "#include <cmath>\n" + code;
        return true;
    }
    return false;
}

inline void distill_rlvr_record(const fs::path& log_path,
                                  const JsonValue& rec,
                                  std::mutex* mtx) {
    if (log_path.empty()) return;
    std::error_code ec;
    if (log_path.has_parent_path()) fs::create_directories(log_path.parent_path(), ec);
    auto write_fn = [&]() {
        std::ofstream ofs(log_path, std::ios::app | std::ios::binary);
        if (ofs) {
            ofs << rec.dump() << "\n";
            ofs.flush();
        }
    };
    if (mtx) {
        std::lock_guard<std::mutex> lk(*mtx);
        write_fn();
    } else {
        write_fn();
    }
}

inline constexpr const char* kPinnedGppPath =
    "mingw64\\bin\\g++.exe";
inline constexpr const char* kPinnedGppSha256 =
    "82b7669f84077cfd283ee165b53c75180251ea665fe1440cf5e7b4d160dc37cd";

inline int verify_pinned_executable_sha256(const fs::path& exe_path, const char* expected_sha256, std::string& out_err) {
    out_err.clear();
    std::ifstream gfs(exe_path, std::ios::binary);
    if (!gfs.is_open()) {
        out_err = "GPP_PINNED_SHA256_MISMATCH";
        return -3;
    }
    std::string gbytes((std::istreambuf_iterator<char>(gfs)), std::istreambuf_iterator<char>());
    if (Raven::Codegen::sha256_str(gbytes) != expected_sha256) {
        out_err = "GPP_PINNED_SHA256_MISMATCH";
        return -3;
    }
    return 0;
}

inline int run_command_in_dir_captured(const std::string& cmd, const fs::path& cwd, std::string& out_text) {
    out_text.clear();
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hRead = nullptr, hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return -1;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    PROCESS_INFORMATION pi{};
    std::string mutable_cmd = cmd;
    // Direct CreateProcessA without cmd.exe shell parsing: pin g++.exe exact path + SHA-256 on every launch.
    if (mutable_cmd.rfind("g++ ", 0) == 0) {
        std::string pin_err;
        if (verify_pinned_executable_sha256(kPinnedGppPath, kPinnedGppSha256, pin_err) != 0) {
            CloseHandle(hWrite);
            CloseHandle(hRead);
            out_text = pin_err;
            return -3;
        }
        mutable_cmd = std::string("\"") + kPinnedGppPath + "\" " + mutable_cmd.substr(4U);
    }
    const std::string cwd_str = cwd.string();
    const BOOL ok = CreateProcessA(nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW, nullptr, cwd_str.empty() ? nullptr : cwd_str.c_str(), &si, &pi);
    CloseHandle(hWrite);
    if (!ok) {
        CloseHandle(hRead);
        return -2;
    }
    char buf[4096];
    DWORD nread = 0;
    while (ReadFile(hRead, buf, sizeof(buf) - 1, &nread, nullptr) && nread > 0) {
        out_text.append(buf, nread);
        if (out_text.size() > 65536U) break;
    }
    WaitForSingleObject(pi.hProcess, 120000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hRead);
    return static_cast<int>(exit_code);
}

inline bool is_safe_plan_cmd_c20(const std::string& cmd) {
    if (cmd.empty() || cmd.size() > 1800U) return false;
    const std::string low = Raven::Auxiliary::to_lower_ascii(cmd);
    static constexpr const char* kForbidden[] = {
        "&", "|", ";", ">", "<", "`", "$(", "%", "^", "..", "\r", "\n",
        "cmd.exe", "cmd ", "powershell", "pwsh", "-command", "-encodedcommand",
        "del ", "erase ", "rmdir", "format ", "shutdown", "reg ",
        "curl ", "wget ", "invoke-webrequest", "start-bitstransfer"
    };
    for (const char* bad : kForbidden) {
        if (low.find(bad) != std::string::npos) return false;
    }
    static constexpr const char* kAllowedPrefixes[] = {
        "g++ ",
        "Raven_Native_Core\\bin\\raven_autonomous_discovery_v2.exe ",
        "Raven_Native_Core\\bin\\raven_rvlm_builder.exe ",
        "Raven_Native_Core\\bin\\rvfl.exe ",
        "Raven_Native_Core\\bin\\raven_crypto_sovereign_oracle.exe ",
        "Raven_Native_Core\\bin\\test_"
    };
    for (const char* pref : kAllowedPrefixes) {
        if (cmd.rfind(pref, 0) == 0) return true;
    }
    return false;
}

inline bool looks_like_cpp_code_c20(const std::string& s) {
    static constexpr const char* kMarkers[] = {
        "#include", "{", ";", "inline ", "struct ", "class ", "template<",
        "return ", "int ", "double ", "void ", "bool ", "uint64_t", "size_t", "std::", "namespace "
    };
    for (const char* m : kMarkers) {
        if (s.find(m) != std::string::npos) return true;
    }
    return false;
}

inline std::string build_repo_include_flags_c20(const fs::path& active_root) {
    std::error_code ec;
    std::ostringstream inc;
    inc << "-I\"" << active_root.string() << "\"";
    const char* subdirs[] = {
        "01_Arena_y_Cerebro",
        "Raven_Native_Core/include",
        "Raven_Native_Core/src",
        "Raven_Native_Core/tools"
    };
    for (const char* sd : subdirs) {
        const fs::path p = active_root / sd;
        if (fs::exists(p, ec)) inc << " -I\"" << p.string() << "\"";
    }
    return inc.str();
}

inline JsonValue execute_autonomous_plan_c20(const fs::path& repo_root,
                                             const Raven::Generative::RavenGenerativeEngine& gen_engine,
                                             const JsonValue& payload,
                                             bool force_dry_run,
                                             std::mutex* rlvr_mtx);

inline JsonValue execute_multi_file_plan_c20(const fs::path& repo_root,
                                           const Raven::Generative::RavenGenerativeEngine& gen_engine,
                                           const JsonValue& payload,
                                           bool force_dry_run,
                                           std::mutex* rlvr_mtx);

inline JsonValue execute_agent_task(const fs::path& repo_root,
                                    const Raven::Generative::RavenGenerativeEngine& gen_engine,
                                    const JsonValue& payload,
                                    bool force_dry_run = false,
                                    std::mutex* rlvr_mtx = nullptr) {
    const auto t0 = std::chrono::steady_clock::now();
    const std::string sandbox_arg = payload.value_str("sandbox_root", "");
    std::error_code ec;
    const fs::path active_root = sandbox_arg.empty()
                                     ? fs::weakly_canonical(repo_root, ec)
                                     : fs::weakly_canonical(fs::path(sandbox_arg), ec);

    const std::string file_arg = payload.value_str("file", payload.value_str("file_path", ""));
    const std::string task_id = payload.value_str("task_id", "AGENT_TASK");
    std::string task_kind = Raven::Auxiliary::to_lower_ascii(payload.value_str("task_kind", "auto"));
    const bool req_apply = payload.value_bool("apply", false) && !force_dry_run;
    const bool verify_compile = payload.value_bool("verify_compile", true);
    const std::string verify_test_arg = payload.value_str("verify_test_source", "");
    const uint32_t max_attempts = static_cast<uint32_t>(std::clamp<int64_t>(payload.value_int("max_attempts", 3), 1, 5));

    JsonValue out = JsonValue::make_object();
    out["task_id"] = task_id;
    out["task_kind"] = task_kind;
    out["file"] = file_arg;
    out["ok"] = false;
    out["rolled_back"] = false;

    if (task_kind == "execute_plan" || payload.contains("plan_steps")) {
        return execute_autonomous_plan_c20(repo_root, gen_engine, payload, force_dry_run, rlvr_mtx);
    }
    if (task_kind == "multi_file_plan" || payload.contains("steps")) {
        return execute_multi_file_plan_c20(repo_root, gen_engine, payload, force_dry_run, rlvr_mtx);
    }

    if (file_arg.empty()) {
        out["status"] = "MISSING_FILE";
        return out;
    }

    const fs::path target_path = Raven::Auxiliary::resolve_repo_path(active_root, file_arg);
    if (!Raven::Auxiliary::is_path_within_repo(active_root, target_path)) {
        out["status"] = "FORBIDDEN_PATH";
        out["reason"] = "Ruta fuera del workspace permitido (bloqueo path-traversal).";
        return out;
    }

    if (task_kind == "shy_compact") {
        if (force_dry_run) {
            out["status"] = "DRY_RUN_BLOCKED";
            return out;
        }
        const double decay = payload.value_double("decay_factor", 0.5);
        const size_t max_ent = static_cast<size_t>(std::clamp<int64_t>(payload.value_int("max_entries", 256), 8, 4096));
        const auto srep = Raven::Telemetry::compact_rlvr_jsonl_shy(target_path, decay, 0.125, max_ent);
        out["ok"] = srep.ok;
        out["status"] = srep.ok ? "SHY_COMPACTED_OK" : "SHY_COMPACT_FAILED";
        out["input_records"] = static_cast<int64_t>(srep.input_records);
        out["kept_records"] = static_cast<int64_t>(srep.kept_records);
        out["deduplicated_dropped"] = static_cast<int64_t>(srep.deduplicated_dropped);
        out["pruned_low_weight"] = static_cast<int64_t>(srep.pruned_low_weight);
        return out;
    }

    std::string orig_raw;
    const bool existed_before = Raven::Auxiliary::read_file_lf(target_path, orig_raw);
    if (!existed_before && task_kind != "synthesize_program") {
        out["status"] = "FILE_NOT_FOUND";
        return out;
    }
    const std::string orig = existed_before ? sanitize_bom_and_zwsp(orig_raw) : std::string{};
    const std::string ext_low = Raven::Auxiliary::to_lower_ascii(target_path.extension().string());
    const std::string lang = Raven::Codegen::infer_lang(file_arg, payload.value_str("language", ""));

    // Etapa 2A: Extraer esqueleto + tabla de simbolos de todo el archivo
    int64_t skel_count = 0;
    std::string skel_text;
    Raven::Generative::CppPromptSymbols file_syms =
        extract_full_file_symbols(active_root, file_arg, orig, lang, &skel_count, &skel_text);
    if (payload.contains("extra_context_files") && payload["extra_context_files"].is_array()) {
        for (const auto& ef : payload["extra_context_files"].as_array()) {
            const std::string erel = ef.as_string("");
            if (erel.empty() || erel == file_arg) continue;
            const fs::path eabs = Raven::Auxiliary::resolve_repo_path(active_root, erel);
            std::string ecode;
            if (Raven::Auxiliary::is_path_within_repo(active_root, eabs) && Raven::Auxiliary::read_file_lf(eabs, ecode)) {
                int64_t ecnt = 0;
                const auto esyms = extract_full_file_symbols(active_root, erel, ecode, Raven::Codegen::infer_lang(erel, "cpp"), &ecnt, nullptr);
                Raven::Generative::RavenGenerativeEngine::merge_cpp_symbols_public(file_syms, esyms);
                skel_count += ecnt;
            }
        }
    }
    out["language"] = lang;
    out["skeleton_symbols"] = skel_count;

    // Inferencia automatica de tipo de tarea si task_kind == "auto"
    if (task_kind == "auto") {
        if (lang == "solidity" || lang == "move") task_kind = "security_remediate";
        else if (lang == "pine") task_kind = "pine_toggle";
        else if (payload.contains("field_name")) task_kind = "add_struct_field";
        else if (payload.contains("getter_name")) task_kind = "add_getter";
        else if (payload.contains("old_path")) task_kind = "fix_hardcoded_path";
        else if (payload.contains("target_content") && payload.contains("replacement")) task_kind = "surgical_patch";
        else if (payload.contains("prompt")) task_kind = "synthesize_body";
        else task_kind = "fix_syntax_error";
        out["task_kind"] = task_kind;
    }

    // Construccion inicial de candidato segun familia de tarea
    std::string candidate = orig;
    std::string plan_reason;
    bool plan_ok = false;
    std::vector<std::string> cegis_queue;
    size_t cegis_idx = 0U;
    bool cegis_used = false;
    std::string planned_prog_id;
    std::string run_program_args = payload.value_str("run_program_args", "");
    const bool run_program_exec = payload.value_bool("run_program", false);

    if (task_kind == "add_struct_field") {
        plan_ok = apply_add_struct_field(
            orig,
            payload.value_str("target_struct", ""),
            payload.value_str("field_type", "uint64_t"),
            payload.value_str("field_name", ""),
            payload.value_str("default_value", "0"),
            candidate,
            plan_reason);
    } else if (task_kind == "add_getter") {
        plan_ok = apply_add_getter(
            orig,
            payload.value_str("target_struct", ""),
            payload.value_str("return_type", "size_t"),
            payload.value_str("getter_name", ""),
            payload.value_str("field_expr", ""),
            candidate,
            plan_reason);
    } else if (task_kind == "pine_toggle") {
        plan_ok = apply_pine_bool_update(
            orig,
            payload.value_str("input_name", ""),
            payload.value_bool("bool_value", false),
            payload.value_str("label", ""),
            payload.value_str("group", "G_PROT"),
            candidate,
            plan_reason);
    } else if (task_kind == "fix_hardcoded_path") {
        plan_ok = apply_replace_hardcoded_path(
            orig,
            payload.value_str("old_path", ""),
            payload.value_str("new_expr", ""),
            candidate,
            plan_reason);
    } else if (task_kind == "security_remediate") {
        JsonValue p_req = JsonValue::make_object();
        p_req["mode"] = "patch";
        p_req["file_path"] = file_arg;
        p_req["code"] = orig;
        p_req["language"] = lang;
        p_req["write_sidecar"] = false;
        const JsonValue p_res = Raven::Codegen::patch_code_c20(active_root, p_req);
        if (p_res.value_bool("ok", false)) {
            candidate = sanitize_bom_and_zwsp(p_res.value_str("delivered_code", ""));
            plan_ok = !candidate.empty();
        } else {
            plan_reason = p_res.value_str("status", "PATCH_FAILED");
        }
    } else if (task_kind == "surgical_patch") {
        std::string target_c = sanitize_bom_and_zwsp(payload.value_str("target_content", ""));
        std::string repl_c = sanitize_bom_and_zwsp(payload.value_str("replacement", ""));
        target_c.erase(std::remove(target_c.begin(), target_c.end(), '\r'), target_c.end());
        repl_c.erase(std::remove(repl_c.begin(), repl_c.end(), '\r'), repl_c.end());
        if (target_c.empty()) {
            plan_reason = "SURGICAL_EMPTY_TARGET";
        } else {
            const size_t p1 = orig.find(target_c);
            if (p1 == std::string::npos) {
                plan_reason = "SURGICAL_TARGET_NOT_FOUND";
            } else if (orig.find(target_c, p1 + 1U) != std::string::npos) {
                plan_reason = "SURGICAL_TARGET_AMBIGUOUS";
            } else {
                candidate = orig;
                candidate.replace(p1, target_c.size(), repl_c);
                plan_ok = true;
            }
        }
    } else if (task_kind == "synthesize_body") {
        const std::string prompt = payload.value_str("prompt", "");
        const std::string anchor = payload.value_str("anchor", "// TODO_RAVEN_BODY");
        const std::string spec_hint = payload.value_str("spec", "");
        const bool has_anchor = (!anchor.empty() && orig.find(anchor) != std::string::npos);
        if (!has_anchor && !looks_like_cpp_code_c20(prompt)) {
            out["status"] = "NEEDS_STRUCTURED_PLAN_OR_ANCHOR";
            out["reason"] = "Natural-language prompt without // TODO_RAVEN_BODY anchor. Call POST /decide + POST /execute_plan or pass task_kind='surgical_patch'/'execute_plan'.";
            return out;
        }
        Raven::Generative::SamplingConfig cfg{};
        cfg.domain = Raven::Generative::DOM_CPP;
        cfg.max_new_tokens = static_cast<uint32_t>(std::clamp<int64_t>(payload.value_int("max_tokens", 128), 16, 256));
        cfg.temperature = static_cast<float>(payload.value_double("temperature", 0.10));
        cfg.top_k = 12U;
        cfg.rng_seed = static_cast<uint64_t>(payload.value_int("seed", 42));
        cfg.enforce_symbol_scope = true;
        const auto rep = gen_engine.generate_cpp_verified(prompt, cfg, 4U, &file_syms);
        const bool neural_is_stub = rep.gate_verified && Raven::Codegen::is_trivial_stub_cpp_c20(rep.full_output, prompt, spec_hint);
        if (rep.gate_verified && !neural_is_stub) {
            std::string neural_cand;
            if (has_anchor) {
                neural_cand = orig;
                neural_cand.replace(neural_cand.find(anchor), anchor.size(), rep.generated_continuation);
            } else {
                neural_cand = rep.full_output;
            }
            cegis_queue.push_back(std::move(neural_cand));
            out["synth_tokens"] = static_cast<int64_t>(rep.tokens_generated);
            out["synth_neural_head"] = rep.neural_head_used;
        }

        // Fase A2 CEGIS: sintetizar haz de candidatos tipados a partir del AST de firma+struct para oraculo semantico
        const std::string spec_src = !orig.empty() ? orig : prompt;
        const auto fn_spec = Raven::Cegis::parse_cpp_fn_spec(spec_src);
        if (fn_spec.valid) {
            const auto bodies = Raven::Cegis::generate_cegis_body_candidates(fn_spec, spec_hint);
            for (const auto& body : bodies) {
                std::string tail = body + "\n    }";
                int rem = fn_spec.open_braces_delta - 1;
                while (rem > 0) {
                    tail += (rem == 1 && fn_spec.inside_struct) ? "\n};" : "\n}";
                    --rem;
                }
                tail.push_back('\n');
                std::string assembled;
                if (has_anchor) {
                    assembled = orig;
                    assembled.replace(assembled.find(anchor), anchor.size(), tail);
                } else {
                    assembled = prompt;
                    if (!assembled.empty() && assembled.back() != '\n') assembled.push_back('\n');
                    assembled += "        " + tail;
                }
                cegis_queue.push_back(std::move(assembled));
            }
        }

        if (!cegis_queue.empty()) {
            candidate = cegis_queue[0];
            cegis_idx = 0U;
            cegis_used = !rep.gate_verified;
            plan_ok = true;
        } else {
            plan_reason = "SYNTHESIS_GATE_REJECTED:" + rep.gate_diagnostics;
        }
    } else if (task_kind == "synthesize_program") {
        const std::string prompt = payload.value_str("prompt", "");
        const auto plan = Raven::Cegis::try_plan_cpp_program_from_spec(prompt);
        if (plan.matched) {
            candidate = plan.code;
            planned_prog_id = plan.plan_id;
            plan_ok = true;
            out["plan_id"] = plan.plan_id;
            out["plan_summary"] = plan.summary;
            if (run_program_args.empty() && payload.value_bool("self_test", false) && !plan.self_test_args.empty()) {
                run_program_args = plan.self_test_args[0];
            }
        } else {
            plan_reason = "NO_COBERTURA_PROGRAM_SPEC";
        }
    } else if (task_kind == "fix_syntax_error") {
        candidate = orig;
        plan_ok = true;
    } else if (task_kind == "apply_override" && payload.contains("override_code")) {
        candidate = sanitize_bom_and_zwsp(payload.value_str("override_code", ""));
        plan_ok = true;
    } else {
        plan_reason = "UNSUPPORTED_TASK_KIND:" + task_kind;
    }

    if (!plan_ok) {
        out["status"] = "PLAN_FAILED";
        out["reason"] = plan_reason;
        return out;
    }

    // Respetar candado +R en repositorio vivo (si no es sandbox)
    const DWORD attrs = GetFileAttributesW(target_path.c_str());
    const bool is_locked_ext = (ext_low == ".sol" || ext_low == ".move" || ext_low == ".cpp" ||
                                ext_low == ".js" || ext_low == ".hpp" || ext_low == ".pine");
    const bool readonly_locked = sandbox_arg.empty() && is_locked_ext &&
                                 attrs != INVALID_FILE_ATTRIBUTES && ((attrs & FILE_ATTRIBUTE_READONLY) != 0);

    // Bucle cerrado Gate + Compile + Repair + Test + Rollback
    uint32_t attempts = 0U;
    bool gate_ok = false;
    bool compile_ok = false;
    bool test_ok = verify_test_arg.empty();
    std::string gate_diag;
    std::string compile_diag;
    std::string test_diag;
    bool wrote_to_disk = false;

    const uint32_t eff_attempts = std::max<uint32_t>(max_attempts, static_cast<uint32_t>(std::min<size_t>(cegis_queue.size(), 24U)));
    std::string program_output;
    std::string compiled_bin_path;
    for (uint32_t att = 1U; att <= eff_attempts; ++att) {
        attempts = att;
        gate_ok = false;
        compile_ok = false;
        test_ok = verify_test_arg.empty();

        // 1) Compuerta estructural / sintactica (Web3/Pine/JS/C++)
        JsonValue g_req = JsonValue::make_object();
        g_req["code"] = candidate;
        g_req["language"] = lang;
        g_req["file_path"] = file_arg;
        const JsonValue g_res = Raven::Codegen::run_code_gate_c20(active_root, g_req);
        gate_ok = g_res.value_bool("ok", false);
        gate_diag = g_res.value_str("compiler_stderr", g_res.value_str("syntax_check", ""));
        if (!gate_ok) {
            if (lang == "cpp" || lang == "hpp") {
                const auto diag = Raven::Generative::parse_first_gpp_diagnostic(gate_diag);
                if (apply_gpp_diagnostic_repair_once(candidate, diag)) {
                    continue;
                }
            }
            break;
        }

        // Si es solo dry-run o archivo bloqueado +R del repo vivo: verificar en memoria/temp sin violar +R
        if (!req_apply || readonly_locked) {
            if (verify_compile && (lang == "cpp" || lang == "hpp")) {
                if (fs::exists(active_root / "Raven_Native_Core" / "include", ec)) {
                    compile_ok = gate_ok;
                    compile_diag = gate_diag;
                } else {
                    const auto c_res = Raven::Generative::run_cpp20_syntax_gate_shared(candidate);
                    compile_ok = c_res.passed;
                    compile_diag = c_res.compiler_output;
                    if (!compile_ok && apply_gpp_diagnostic_repair_once(candidate, c_res.first_error)) {
                        continue;
                    }
                }
            } else {
                compile_ok = true;
            }
            if (compile_ok) break;
            continue;
        }

        // 2) Escritura atomica en sandbox/archivo escribible y compilacion/test real en disco
        if (!Raven::Auxiliary::write_file_atomic_lf(target_path, candidate)) {
            out["status"] = "WRITE_FAILED";
            break;
        }
        wrote_to_disk = true;

        if (verify_compile && (lang == "cpp" || lang == "hpp")) {
            std::ostringstream ccmd;
            ccmd << "g++ -std=c++20 -Wall -Wextra -Werror=return-type " << build_repo_include_flags_c20(active_root) << " ";
            if (ext_low == ".hpp") ccmd << "-x c++-header ";
            ccmd << "-fsyntax-only \"" << target_path.string() << "\"";
            const int crc = run_command_in_dir_captured(ccmd.str(), active_root, compile_diag);
            compile_ok = (crc == 0);
            if (!compile_ok) {
                const auto diag = Raven::Generative::parse_first_gpp_diagnostic(compile_diag);
                if (apply_gpp_diagnostic_repair_once(candidate, diag)) {
                    continue;
                }
                if (cegis_idx + 1U < cegis_queue.size()) {
                    ++cegis_idx;
                    candidate = cegis_queue[cegis_idx];
                    cegis_used = true;
                    continue;
                }
                break;
            }
        } else {
            compile_ok = true;
        }

        // 3) Compilar y ejecutar binario de prueba real si se proporciono verify_test_source
        if (!verify_test_arg.empty()) {
            const fs::path test_src = Raven::Auxiliary::resolve_repo_path(active_root, verify_test_arg);
            if (!Raven::Auxiliary::is_path_within_repo(active_root, test_src) || !fs::exists(test_src, ec)) {
                test_ok = false;
                test_diag = "TEST_SOURCE_NOT_FOUND_OR_FORBIDDEN";
                break;
            }
            const fs::path exe_out = active_root / ("_raven_agent_test_" + task_id + ".exe");
            std::ostringstream bcmd;
            bcmd << "g++ -std=c++20 -O2 -I\"" << active_root.string() << "\" \"" << test_src.string() << "\" -o \"" << exe_out.string() << "\"";
            std::string b_out;
            const int brc = run_command_captured(bcmd.str(), b_out);
            if (brc != 0) {
                test_ok = false;
                compile_ok = false;
                test_diag = "TEST_BUILD_FAILED:\n" + b_out;
                const auto diag = Raven::Generative::parse_first_gpp_diagnostic(b_out);
                if (apply_gpp_diagnostic_repair_once(candidate, diag)) {
                    fs::remove(exe_out, ec);
                    continue;
                }
                fs::remove(exe_out, ec);
                if (cegis_idx + 1U < cegis_queue.size()) {
                    ++cegis_idx;
                    candidate = cegis_queue[cegis_idx];
                    cegis_used = true;
                    continue;
                }
                break;
            }
            const int trc = run_command_captured("\"" + exe_out.string() + "\"", test_diag);
            fs::remove(exe_out, ec);
            test_ok = (trc == 0) && (test_diag.find("[FAIL]") == std::string::npos);
            if (!test_ok) {
                if (cegis_idx + 1U < cegis_queue.size()) {
                    ++cegis_idx;
                    candidate = cegis_queue[cegis_idx];
                    cegis_used = true;
                    continue; // CEGIS: contraejemplo de test semantico -> probar siguiente candidato tipado
                }
                break; // Sin mas candidatos validos: dispara rollback
            }
        } else if (task_kind == "synthesize_program" && run_program_exec) {
            const std::string bin_rel = payload.value_str("bin_out", "");
            const fs::path exe_out = bin_rel.empty()
                                         ? (active_root / ("_raven_prog_" + task_id + ".exe"))
                                         : Raven::Auxiliary::resolve_repo_path(active_root, bin_rel);
            if (!Raven::Auxiliary::is_path_within_repo(active_root, exe_out)) {
                test_ok = false;
                test_diag = "BIN_OUT_FORBIDDEN_PATH";
                break;
            }
            fs::create_directories(exe_out.parent_path(), ec);
            std::ostringstream bcmd;
            bcmd << "g++ -std=c++20 -O3 -march=native -mavx2 -mfma -I\"" << active_root.string()
                 << "\" \"" << target_path.string() << "\" -o \"" << exe_out.string() << "\"";
            std::string b_out;
            const int brc = run_command_captured(bcmd.str(), b_out);
            if (brc != 0) {
                compile_ok = false;
                test_ok = false;
                test_diag = "PROGRAM_BUILD_FAILED:\n" + b_out;
                break;
            }
            std::string run_cmd = "\"" + exe_out.string() + "\"";
            if (!run_program_args.empty()) run_cmd += " " + run_program_args;
            const int prc = run_command_captured(run_cmd, program_output);
            if (bin_rel.empty()) {
                fs::remove(exe_out, ec);
            } else {
                compiled_bin_path = exe_out.string();
            }
            test_ok = (prc == 0);
            if (!test_ok) {
                test_diag = "PROGRAM_EXIT_NONZERO=" + std::to_string(prc) + "\n" + program_output;
                break;
            }
        }
        break;
    }

    const bool full_pass = gate_ok && compile_ok && test_ok;
    if (wrote_to_disk && !full_pass) {
        if (existed_before) {
            (void)Raven::Auxiliary::write_file_atomic_lf(target_path, orig);
            std::string restored;
            (void)Raven::Auxiliary::read_file_lf(target_path, restored);
            out["rolled_back"] = (restored == orig);
        } else {
            fs::remove(target_path, ec);
            out["rolled_back"] = !fs::exists(target_path, ec);
        }
    }
    if (cegis_used) out["cegis_used"] = true;
    if (!compiled_bin_path.empty()) out["compiled_bin"] = compiled_bin_path;
    if (!program_output.empty()) out["program_output"] = program_output;

    const std::string diff_sha = Raven::Codegen::sha256_str(orig + "\n=>\n" + candidate);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    out["ok"] = full_pass;
    out["attempts"] = static_cast<int64_t>(attempts);
    out["gate_ok"] = gate_ok;
    out["compile_ok"] = compile_ok;
    out["test_ok"] = test_ok;
    out["readonly_candado_respected"] = readonly_locked;
    out["diff_sha256"] = diff_sha;
    out["diff_preview"] = make_unified_preview(orig, candidate);
    out["latency_ms"] = ms;

    if (full_pass && readonly_locked && req_apply) {
        out["status"] = "GATE_CERTIFIED_USE_RAVEN_APPLY";
        out["delivered_code"] = candidate;
        out["recommended_cmd"] = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\raven-apply.ps1 --mode gate --file \"" + file_arg + "\" --from <candidate_path>";
    } else if (full_pass) {
        out["status"] = req_apply ? "APPLIED_COMPILED_TESTED_OK" : "DRY_RUN_VERIFIED_OK";
        if (!req_apply) out["delivered_code"] = candidate;
    } else {
        out["status"] = wrote_to_disk ? "ROLLED_BACK_ON_FAILURE" : "REJECTED_PRE_WRITE";
        out["gate_diagnostics"] = gate_diag;
        out["compile_diagnostics"] = compile_diag;
        out["test_diagnostics"] = test_diag;
    }

    // Destilacion RLVR verificada: solo episodios aprobados (gate+compile+test) y con escritura real / sandbox
    const std::string rlvr_log_str = payload.value_str("rlvr_log_path", "");
    const bool suppress_rlvr = payload.value_bool("suppress_rlvr", false);
    if (full_pass && !suppress_rlvr && !force_dry_run && (!rlvr_log_str.empty() || req_apply)) {
        const fs::path log_p = rlvr_log_str.empty()
                                   ? (repo_root / "06_Data_Engine" / "raven_autocode_rlvr.jsonl")
                                   : fs::path(rlvr_log_str);
        JsonValue rec = JsonValue::make_object();
        rec["task_id"] = task_id;
        rec["task_kind"] = task_kind;
        rec["file"] = file_arg;
        rec["language"] = lang;
        rec["attempts"] = static_cast<int64_t>(attempts);
        rec["skeleton_symbols"] = skel_count;
        rec["diff_sha256"] = diff_sha;
        rec["diff_preview"] = out["diff_preview"];
        rec["compile_ok"] = compile_ok;
        rec["test_ok"] = test_ok;
        rec["timestamp"] = Raven::Auxiliary::iso_timestamp_now();
        distill_rlvr_record(log_p, rec, rlvr_mtx);
        out["rlvr_distilled"] = true;
    } else {
        out["rlvr_distilled"] = false;
    }

    return out;
}

inline JsonValue execute_multi_file_plan_c20(const fs::path& repo_root,
                                           const Raven::Generative::RavenGenerativeEngine& gen_engine,
                                           const JsonValue& payload,
                                           bool force_dry_run,
                                           std::mutex* rlvr_mtx) {
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    const std::string sandbox_arg = payload.value_str("sandbox_root", "");
    const fs::path active_root = sandbox_arg.empty()
                                     ? fs::weakly_canonical(repo_root, ec)
                                     : fs::weakly_canonical(fs::path(sandbox_arg), ec);
    const std::string task_id = payload.value_str("task_id", "MULTI_PLAN");
    const bool req_apply = payload.value_bool("apply", false) && !force_dry_run;
    const std::string verify_test_arg = payload.value_str("verify_test_source", "");

    JsonValue out = JsonValue::make_object();
    out["task_id"] = task_id;
    out["task_kind"] = "multi_file_plan";
    out["file"] = "MULTI_FILE_PLAN";
    out["ok"] = false;
    out["rolled_back"] = false;

    const JsonValue& steps_v = payload.contains("steps") ? payload["steps"] : payload["files"];
    if (!steps_v.is_array() || steps_v.as_array().empty()) {
        out["status"] = "MISSING_MULTI_FILE_STEPS";
        return out;
    }

    struct Snap { std::string rel; fs::path abs_p; bool existed; std::string orig; };
    std::vector<Snap> snaps;
    std::vector<std::string> ctx_files;
    for (const auto& st : steps_v.as_array()) {
        const std::string rel = st.value_str("file", st.value_str("file_path", ""));
        if (rel.empty()) { out["status"] = "MISSING_STEP_FILE"; return out; }
        const fs::path absp = Raven::Auxiliary::resolve_repo_path(active_root, rel);
        if (!Raven::Auxiliary::is_path_within_repo(active_root, absp)) {
            out["status"] = "FORBIDDEN_PATH";
            return out;
        }
        bool seen = false;
        for (const auto& s : snaps) if (s.abs_p == absp) { seen = true; break; }
        if (!seen) {
            std::string raw;
            const bool ex = Raven::Auxiliary::read_file_lf(absp, raw);
            snaps.push_back({rel, absp, ex, ex ? sanitize_bom_and_zwsp(raw) : std::string{}});
            ctx_files.push_back(rel);
        }
    }

    bool all_ok = true;
    int64_t total_skel = 0;
    size_t completed = 0U;
    std::string fail_diag;
    std::string fail_status;
    JsonArray step_reports;
    JsonArray extra_ctx = JsonValue::make_array().as_array();
    for (size_t i = 0; i < steps_v.as_array().size(); ++i) {
        JsonValue sreq = steps_v.as_array()[i];
        sreq["task_id"] = task_id + "_S" + std::to_string(i + 1);
        if (!sandbox_arg.empty()) sreq["sandbox_root"] = sandbox_arg;
        sreq["apply"] = req_apply;
        sreq["suppress_rlvr"] = true;
        if (!extra_ctx.empty()) sreq["extra_context_files"] = JsonValue(extra_ctx);
        if (i + 1U == steps_v.as_array().size() && !verify_test_arg.empty() &&
            sreq.value_str("verify_test_source", "").empty()) {
            sreq["verify_test_source"] = verify_test_arg;
        }

        const JsonValue sres = execute_agent_task(repo_root, gen_engine, sreq, force_dry_run, rlvr_mtx);
        total_skel += sres.value_int("skeleton_symbols", 0);
        step_reports.push_back(sres);
        if (!sres.value_bool("ok", false)) {
            all_ok = false;
            fail_status = sres.value_str("status", "STEP_FAILED");
            fail_diag = sres.value_str("reason", sres.value_str("gate_diagnostics", sres.value_str("test_diagnostics", sres.value_str("compile_diagnostics", fail_status))));
            break;
        }
        ++completed;
        const std::string frel = sreq.value_str("file", sreq.value_str("file_path", ""));
        if (!frel.empty()) extra_ctx.push_back(JsonValue(frel));
    }

    std::string test_diag;
    bool test_ok = verify_test_arg.empty();
    if (all_ok && !verify_test_arg.empty() && req_apply) {
        const fs::path test_src = Raven::Auxiliary::resolve_repo_path(active_root, verify_test_arg);
        std::string test_txt;
        if (!Raven::Auxiliary::is_path_within_repo(active_root, test_src) || !Raven::Auxiliary::read_file_lf(test_src, test_txt)) {
            all_ok = false; test_ok = false; test_diag = "TEST_SOURCE_NOT_FOUND_OR_FORBIDDEN";
        } else {
            const fs::path exe_out = active_root / ("_raven_mfp_" + task_id + ".exe");
            std::ostringstream bcmd;
            bcmd << "g++ -std=c++20 -O2 -Wall -Wextra -Werror=return-type -I\"" << active_root.string() << "\" \"" << test_src.string() << "\"";
            for (const auto& sn : snaps) {
                const std::string ext = Raven::Auxiliary::to_lower_ascii(sn.abs_p.extension().string());
                const std::string fn = sn.abs_p.filename().string();
                if (ext == ".cpp" && test_txt.find(sn.rel) == std::string::npos && test_txt.find(fn) == std::string::npos) {
                    bcmd << " \"" << sn.abs_p.string() << "\"";
                }
            }
            bcmd << " -o \"" << exe_out.string() << "\"";
            std::string b_out;
            if (run_command_captured(bcmd.str(), b_out) != 0) {
                all_ok = false; test_ok = false; test_diag = "MULTI_TEST_BUILD_FAILED:\n" + b_out;
            } else {
                const int trc = run_command_captured("\"" + exe_out.string() + "\"", test_diag);
                test_ok = (trc == 0) && (test_diag.find("[FAIL]") == std::string::npos);
                if (!test_ok) all_ok = false;
            }
            fs::remove(exe_out, ec);
        }
    }

    if (!all_ok && req_apply) {
        bool rb_all = true;
        for (size_t k = snaps.size(); k-- > 0;) {
            const auto& sn = snaps[k];
            if (sn.existed) {
                (void)Raven::Auxiliary::write_file_atomic_lf(sn.abs_p, sn.orig);
                std::string cur;
                (void)Raven::Auxiliary::read_file_lf(sn.abs_p, cur);
                if (cur != sn.orig) rb_all = false;
            } else {
                fs::remove(sn.abs_p, ec);
                if (fs::exists(sn.abs_p, ec)) rb_all = false;
            }
        }
        out["rolled_back"] = rb_all;
    }

    const auto t1 = std::chrono::steady_clock::now();
    out["ok"] = all_ok;
    out["steps_completed"] = static_cast<int64_t>(completed);
    out["steps_total"] = static_cast<int64_t>(steps_v.as_array().size());
    out["skeleton_symbols"] = total_skel;
    out["test_ok"] = test_ok;
    out["test_diagnostics"] = test_diag;
    out["reason"] = all_ok ? "" : (!test_diag.empty() ? test_diag : fail_diag);
    out["attempts"] = static_cast<int64_t>(1);
    out["latency_ms"] = std::chrono::duration<double, std::milli>(t1 - t0).count();
    out["status"] = all_ok ? (req_apply ? "MULTI_FILE_APPLIED_TESTED_OK" : "MULTI_FILE_DRY_RUN_OK") : "ROLLED_BACK_ON_FAILURE";
    out["step_results"] = JsonValue(std::move(step_reports));

    const std::string rlvr_log_str = payload.value_str("rlvr_log_path", "");
    if (all_ok && !force_dry_run && (!rlvr_log_str.empty() || req_apply)) {
        const fs::path log_p = rlvr_log_str.empty() ? (repo_root / "06_Data_Engine" / "raven_autocode_rlvr.jsonl") : fs::path(rlvr_log_str);
        JsonValue rec = JsonValue::make_object();
        rec["task_id"] = task_id; rec["task_kind"] = "multi_file_plan"; rec["file"] = ctx_files.empty() ? "" : ctx_files[0];
        rec["language"] = "cpp"; rec["attempts"] = static_cast<int64_t>(1); rec["skeleton_symbols"] = total_skel;
        rec["compile_ok"] = true; rec["test_ok"] = test_ok; rec["timestamp"] = Raven::Auxiliary::iso_timestamp_now();
        distill_rlvr_record(log_p, rec, rlvr_mtx);
        out["rlvr_distilled"] = true;
    }
    return out;
}

inline JsonValue execute_autonomous_plan_c20(const fs::path& repo_root,
                                             const Raven::Generative::RavenGenerativeEngine& gen_engine,
                                             const JsonValue& payload,
                                             bool force_dry_run,
                                             std::mutex* rlvr_mtx) {
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    const std::string sandbox_arg = payload.value_str("sandbox_root", "");
    const fs::path active_root = sandbox_arg.empty()
                                     ? fs::weakly_canonical(repo_root, ec)
                                     : fs::weakly_canonical(fs::path(sandbox_arg), ec);
    const std::string task_id = payload.value_str("task_id", "AUTO_PLAN");
    const std::string plan_id = payload.value_str("plan_id", task_id);
    const bool req_apply = payload.value_bool("apply", false) && !force_dry_run;

    JsonValue out = JsonValue::make_object();
    out["task_id"] = task_id;
    out["plan_id"] = plan_id;
    out["task_kind"] = "execute_plan";
    out["ok"] = false;
    out["rolled_back"] = false;

    const JsonValue& steps_v = payload.contains("plan_steps") ? payload["plan_steps"] : payload["steps"];
    if (!steps_v.is_array() || steps_v.as_array().empty()) {
        out["status"] = "MISSING_PLAN_STEPS";
        return out;
    }

    struct Snap { std::string rel; fs::path abs_p; bool existed; std::string orig; };
    std::vector<Snap> snaps;
    auto capture_snap = [&](const std::string& rel) -> bool {
        if (rel.empty()) return true;
        const fs::path absp = Raven::Auxiliary::resolve_repo_path(active_root, rel);
        if (!Raven::Auxiliary::is_path_within_repo(active_root, absp)) return false;
        for (const auto& s : snaps) if (s.abs_p == absp) return true;
        std::string raw;
        const bool ex = Raven::Auxiliary::read_file_lf(absp, raw);
        snaps.push_back({rel, absp, ex, ex ? sanitize_bom_and_zwsp(raw) : std::string{}});
        return true;
    };
    for (const auto& st : steps_v.as_array()) {
        const std::string frel = st.value_str("file", st.value_str("file_path", ""));
        if (!capture_snap(frel)) {
            out["status"] = "FORBIDDEN_PATH";
            out["reason"] = "Step target outside workspace: " + frel;
            return out;
        }
    }

    bool all_ok = true;
    size_t completed = 0U;
    std::string fail_reason;
    JsonArray step_reports;
    for (size_t i = 0; i < steps_v.as_array().size(); ++i) {
        const JsonValue& st = steps_v.as_array()[i];
        const std::string sid = st.value_str("step_id", "S" + std::to_string(i + 1));
        const std::string action = Raven::Auxiliary::to_lower_ascii(st.value_str("action", st.value_str("task_kind", "surgical_patch")));

        JsonValue sr = JsonValue::make_object();
        sr["step_id"] = sid;
        sr["action"] = action;

        if (action == "surgical_patch" || action == "agent_step") {
            JsonValue sub = st;
            sub["task_id"] = task_id + "_" + sid;
            if (action == "surgical_patch") sub["task_kind"] = "surgical_patch";
            if (!sandbox_arg.empty()) sub["sandbox_root"] = sandbox_arg;
            sub["apply"] = req_apply;
            sub["suppress_rlvr"] = true;
            const JsonValue res = execute_agent_task(repo_root, gen_engine, sub, force_dry_run, rlvr_mtx);
            const bool ro_blocked = (res.value_str("status", "") == "GATE_CERTIFIED_USE_RAVEN_APPLY");
            const bool step_ok = res.value_bool("ok", false) && (!req_apply || !ro_blocked);
            sr["ok"] = step_ok;
            sr["status"] = ro_blocked ? "READONLY_LOCK_ACTIVE" : res.value_str("status", "UNKNOWN");
            sr["file"] = res.value_str("file", "");
            sr["diff_sha256"] = res.value_str("diff_sha256", "");
            if (!step_ok) {
                sr["reason"] = ro_blocked
                    ? "Target file has NTFS +R lock; unlock during authorized execution before apply=true."
                    : res.value_str("reason", res.value_str("compile_diagnostics", res.value_str("gate_diagnostics", "STEP_FAILED")));
                fail_reason = sid + ": " + sr.value_str("reason", "STEP_FAILED");
                step_reports.push_back(std::move(sr));
                all_ok = false;
                break;
            }
            ++completed;
            step_reports.push_back(std::move(sr));
        } else if (action == "run_cmd") {
            const std::string cmd = st.value_str("cmd", "");
            const std::string exp = st.value_str("expect_substr", "");
            const bool allow_dry = st.value_bool("allow_dry_run", false);
            sr["cmd"] = cmd;
            if (!is_safe_plan_cmd_c20(cmd)) {
                sr["ok"] = false;
                sr["status"] = "FORBIDDEN_COMMAND";
                sr["reason"] = "Command rejected by strict allowlist.";
                fail_reason = sid + ": FORBIDDEN_COMMAND";
                step_reports.push_back(std::move(sr));
                all_ok = false;
                break;
            }
            if (!req_apply && !allow_dry) {
                sr["ok"] = true;
                sr["status"] = "DRY_RUN_CMD_ALLOWLIST_OK";
                ++completed;
                step_reports.push_back(std::move(sr));
                continue;
            }
            std::string cmd_out;
            const int rc = run_command_in_dir_captured(cmd, active_root, cmd_out);
            const bool exp_ok = exp.empty() || (cmd_out.find(exp) != std::string::npos);
            const bool step_ok = (rc == 0) && exp_ok;
            sr["ok"] = step_ok;
            sr["exit_code"] = static_cast<int64_t>(rc);
            sr["status"] = step_ok ? "CMD_VERIFIED_OK" : (rc != 0 ? "CMD_EXIT_NONZERO" : "CMD_EXPECT_MISMATCH");
            sr["output_tail"] = cmd_out.size() > 1600U ? cmd_out.substr(cmd_out.size() - 1600U) : cmd_out;
            if (!step_ok) {
                fail_reason = sid + ": " + sr.value_str("status", "CMD_FAILED") + " (rc=" + std::to_string(rc) + ")";
                step_reports.push_back(std::move(sr));
                all_ok = false;
                break;
            }
            ++completed;
            step_reports.push_back(std::move(sr));
        } else {
            sr["ok"] = false;
            sr["status"] = "UNSUPPORTED_PLAN_ACTION";
            fail_reason = sid + ": UNSUPPORTED_PLAN_ACTION=" + action;
            step_reports.push_back(std::move(sr));
            all_ok = false;
            break;
        }
    }

    if (!all_ok && req_apply) {
        bool rb_all = true;
        for (size_t k = snaps.size(); k-- > 0;) {
            const auto& sn = snaps[k];
            if (sn.existed) {
                (void)Raven::Auxiliary::write_file_atomic_lf(sn.abs_p, sn.orig);
                std::string cur;
                (void)Raven::Auxiliary::read_file_lf(sn.abs_p, cur);
                if (cur != sn.orig) rb_all = false;
            } else {
                fs::remove(sn.abs_p, ec);
                if (fs::exists(sn.abs_p, ec)) rb_all = false;
            }
        }
        out["rolled_back"] = rb_all;
    }

    const auto t1 = std::chrono::steady_clock::now();
    out["ok"] = all_ok;
    out["steps_completed"] = static_cast<int64_t>(completed);
    out["steps_total"] = static_cast<int64_t>(steps_v.as_array().size());
    out["reason"] = all_ok ? "" : fail_reason;
    out["status"] = all_ok ? (req_apply ? "PLAN_EXECUTED_VERIFIED_OK" : "PLAN_DRY_RUN_VERIFIED_OK") : (req_apply ? "PLAN_ROLLED_BACK_ON_FAILURE" : "PLAN_DRY_RUN_FAILED");
    out["latency_ms"] = std::chrono::duration<double, std::milli>(t1 - t0).count();
    out["step_results"] = JsonValue(std::move(step_reports));

    if (!force_dry_run && req_apply) {
        JsonValue plog = JsonValue::make_object();
        plog["task_id"] = task_id;
        plog["plan_id"] = plan_id;
        plog["ok"] = all_ok;
        plog["status"] = out["status"];
        plog["steps_completed"] = out["steps_completed"];
        plog["steps_total"] = out["steps_total"];
        plog["rolled_back"] = out["rolled_back"];
        plog["reason"] = out["reason"];
        plog["timestamp"] = Raven::Auxiliary::iso_timestamp_now();
        distill_rlvr_record(repo_root / "06_Data_Engine" / "raven_plan_executions.jsonl", plog, rlvr_mtx);
        if (all_ok) {
            JsonValue rrec = JsonValue::make_object();
            rrec["task_id"] = task_id;
            rrec["task_kind"] = "execute_plan";
            rrec["plan_id"] = plan_id;
            rrec["file"] = snaps.empty() ? "AUTONOMOUS_PLAN" : snaps[0].rel;
            rrec["language"] = "cpp";
            rrec["attempts"] = static_cast<int64_t>(1);
            rrec["compile_ok"] = true;
            rrec["test_ok"] = true;
            rrec["timestamp"] = Raven::Auxiliary::iso_timestamp_now();
            distill_rlvr_record(repo_root / "06_Data_Engine" / "raven_autocode_rlvr.jsonl", rrec, rlvr_mtx);
            out["rlvr_distilled"] = true;
        }
    }
    return out;
}

inline JsonValue run_autocode_benchmark_20(const fs::path& repo_root,
                                           const Raven::Generative::RavenGenerativeEngine& gen_engine) {
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path sb = fs::temp_directory_path(ec) / ("raven_autocode_bench_" + std::to_string(stamp));
    fs::create_directories(sb / "include", ec);
    fs::create_directories(sb / "src", ec);
    fs::create_directories(sb / "tests", ec);
    fs::create_directories(sb / "contracts", ec);
    fs::create_directories(sb / "pine", ec);
    const fs::path rlvr_sb_log = sb / "rlvr_distilled.jsonl";

    auto seed_file = [&](const std::string& rel, const std::string& txt) {
        (void)Raven::Auxiliary::write_file_atomic_lf(sb / rel, txt);
    };

    // Fixtures reales para T01..T20
    seed_file("include/metrics_snap.hpp",
        "#pragma once\n#include <cstdint>\nstruct MetricsSnapshot {\n    uint32_t passed = 0;\n};\n");
    seed_file("tests/test_t01.cpp",
        "#include \"include/metrics_snap.hpp\"\nint main() { MetricsSnapshot m{}; return (m.eval_count == 0ULL && m.passed == 0U) ? 0 : 1; }\n");

    seed_file("include/ring_win.hpp",
        "#pragma once\n#include <cstddef>\nclass RingWindow {\n    size_t cap_ = 64;\npublic:\n    size_t used = 0;\n};\n");
    seed_file("tests/test_t02.cpp",
        "#include \"include/ring_win.hpp\"\nint main() { RingWindow w{}; return (w.capacity() == 64U) ? 0 : 1; }\n");

    seed_file("include/broken_semi.hpp",
        "#pragma once\ninline int add_ten(int x) noexcept {\n    int y = x + 10\n    return y;\n}\n");
    seed_file("tests/test_t03.cpp",
        "#include \"include/broken_semi.hpp\"\nint main() { return (add_ten(5) == 15) ? 0 : 1; }\n");

    seed_file("include/broken_brace.hpp",
        "#pragma once\ninline int mul_two(int x) noexcept {\n    return x * 2;\n");
    seed_file("tests/test_t04.cpp",
        "#include \"include/broken_brace.hpp\"\nint main() { return (mul_two(7) == 14) ? 0 : 1; }\n");

    seed_file("include/csv_path_cfg.hpp",
        "#pragma once\n#include <string>\ninline std::string legacy_csv_path() { return \"N:\\\\DATA\\\\BTCUSDT_1H.csv\"; }\n");
    seed_file("tests/test_t05.cpp",
        "#include \"include/csv_path_cfg.hpp\"\nint main() { const auto p = legacy_csv_path(); return (p.find(\"06_Data_Engine/market_ohlcv\") != std::string::npos) ? 0 : 1; }\n");

    // Fixtures T06..T10 (Sintesis CEGIS+Neuronal con aserciones semanticas REALES, sin (void) vacios)
    seed_file("src/t06_counter.cpp",
        "struct MiniCounter {\n    int value = 0;\n    int step(int delta) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t06.cpp",
        "#include \"src/t06_counter.cpp\"\nint main() { MiniCounter c{}; return (c.step(3) == 3 && c.step(2) == 5 && c.value == 5) ? 0 : 1; }\n");

    seed_file("src/t07_guard.cpp",
        "struct ThresholdGuard {\n    int limit = 10;\n    bool allows(int val) const noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t07.cpp",
        "#include \"src/t07_guard.cpp\"\nint main() { ThresholdGuard g{}; return (g.allows(5) && g.allows(10) && !g.allows(11)) ? 0 : 1; }\n");

    seed_file("src/t08_lia.cpp",
        "#include <string_view>\nstruct LiaMask {\n    static bool allow_pair(std::string_view prev, std::string_view next) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t08.cpp",
        "#include \"src/t08_lia.cpp\"\nint main() { return (LiaMask::allow_pair(\"a\", \"b\") && !LiaMask::allow_pair(\"\", \"b\") && !LiaMask::allow_pair(\"a\", \"\")) ? 0 : 1; }\n");

    seed_file("src/t09_bar.cpp",
        "struct PineBar {\n    double hi = 100.0;\n    double lo = 90.0;\n    double range_pct(double close_px) const noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t09.cpp",
        "#include \"src/t09_bar.cpp\"\nint main() { PineBar b{}; const double r = b.range_pct(100.0); return (r > 9.9 && r < 10.1 && b.range_pct(0.0) == 0.0) ? 0 : 1; }\n");

    seed_file("src/t10_clamp.cpp",
        "struct ClampHelper {\n    static int clamp_nonneg(int x) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t10.cpp",
        "#include \"src/t10_clamp.cpp\"\nint main() { return (ClampHelper::clamp_nonneg(3) == 3 && ClampHelper::clamp_nonneg(0) == 0 && ClampHelper::clamp_nonneg(-7) == 0) ? 0 : 1; }\n");

    // Fixtures T21..T22 (Fase A1+A2: funcion libre double + Pine toggle alineado multi-espacio)
    seed_file("src/t21_ratio.cpp",
        "inline double ratio_safe(double a, double b) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t21.cpp",
        "#include \"src/t21_ratio.cpp\"\nint main() { return (ratio_safe(10.0, 2.0) > 4.99 && ratio_safe(10.0, 2.0) < 5.01 && ratio_safe(10.0, 0.0) == 0.0) ? 0 : 1; }\n");
    seed_file("pine/t22_aligned.pine",
        "//@version=6\nindicator(\"AlignedTest\", overlay=true)\nvar string G_BOX = \"Box\"\nbool   use_ball_eff_range  = input.bool(true,  \"Ball Range\", group=G_BOX)\nplot(close)\n");
    seed_file("src/t26_attn.cpp",
        "#include <cmath>\n#include <cstddef>\nnamespace Raven::RvlmV3 {\ninline float scaled_dot_attention_score(const float* q, const float* k, size_t d_head) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t26.cpp",
        "#include \"src/t26_attn.cpp\"\nint main() { const float q[4]={1.f,2.f,3.f,4.f}; const float k[4]={1.f,1.f,1.f,1.f}; const float s = Raven::RvlmV3::scaled_dot_attention_score(q, k, 4); return (s > 4.99f && s < 5.01f && Raven::RvlmV3::scaled_dot_attention_score(nullptr, k, 4) == 0.0f) ? 0 : 1; }\n");

    // Fixtures T11..T15 (Web3 Security)
    seed_file("contracts/VaultReent.sol",
        "pragma solidity ^0.8.20;\ncontract Vault {\n    mapping(address => uint256) balances;\n    function withdraw() public {\n        uint256 bal = balances[msg.sender];\n        (bool ok, ) = msg.sender.call{value: bal}(\"\");\n        require(ok);\n        balances[msg.sender] = 0;\n    }\n}\n");
    seed_file("contracts/TxOrigin.sol",
        "pragma solidity ^0.8.20;\ncontract Auth {\n    address owner;\n    function sweep(address to) public {\n        require(tx.origin == owner, \"no\");\n    }\n}\n");
    seed_file("contracts/SigVerify.sol",
        "pragma solidity ^0.8.20;\ncontract Sig {\n    function verify(bytes32 h, bytes memory s) public pure returns (address) { return ecrecover(h, 27, bytes32(0), bytes32(0)); }\n}\n");
    seed_file("contracts/AdminMod.move",
        "module pkg::vault {\n    public fun withdraw() {}\n}\n");
    seed_file("contracts/PoolAcct.move",
        "module pkg::pool {\n    struct Pool has key { total_sui: u64, total_qsui: u64 }\n    public fun deposit(pool: &mut Pool, val: u64) {\n        pool.total_sui = pool.total_sui + val;\n    }\n}\n");

    // Fixtures T16..T20 (Pine + Seguridad de Rollback y Traversal)
    seed_file("pine/t16_apex.pine",
        "//@version=6\nindicator(\"TestApex\", overlay=true)\nvar string G_PROT = \"Protocol\"\nbool req_choch = input.bool(true, \"CHOCH\", group=G_PROT)\nfloat h4 = request.security(syminfo.tickerid, \"240\", close[1], lookahead=barmerge.lookahead_off)\nplot(h4)\n");
    seed_file("pine/t17_flip.pine",
        "//@version=6\nindicator(\"TestFlip\", overlay=true)\nvar string G_PROT = \"Protocol\"\nbool req_15m_wt_fresh = input.bool(true, \"R15m WT\", group=G_PROT)\nplot(close)\n");
    seed_file("pine/t18_repaint.pine",
        "//@version=6\nindicator(\"RepaintBad\", overlay=true)\nfloat bad = request.security(syminfo.tickerid, \"240\", close, lookahead=barmerge.lookahead_on)\nplot(bad)\n");
    seed_file("include/t19_failtest.hpp",
        "#pragma once\ninline int ret_wrong() noexcept { return 41; }\n");
    seed_file("tests/test_t19.cpp",
        "#include \"include/t19_failtest.hpp\"\nint main() { return (ret_wrong() == 42) ? 0 : 1; }\n");

    // Fixtures T27..T31 (Cuantitativo + Contenedores + Multi-File Atomico + Rollback)
    seed_file("src/t27_pf.cpp",
        "#include <cstddef>\ninline double net_profit_factor_r(const double* returns_r, size_t n, double fee_r) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t27.cpp",
        "#include \"src/t27_pf.cpp\"\n#include <cmath>\nint main() { const double a[] = {1.5, -1.0, 2.0, -0.2}; const double pf = net_profit_factor_r(a, 4, 0.1); return (std::abs(pf - (3.3 / 1.4)) < 1e-6 && net_profit_factor_r(nullptr, 4, 0.1) == 0.0 && net_profit_factor_r(a, 0, 0.1) == 0.0) ? 0 : 1; }\n");
    seed_file("src/t28_dd.cpp",
        "#include <vector>\ninline double max_drawdown_from_r(const std::vector<double>& trades_r) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t28.cpp",
        "#include \"src/t28_dd.cpp\"\n#include <cmath>\nint main() { const std::vector<double> t{1.0, -0.5, -1.0, 2.0, -0.4}; const std::vector<double> e{}; return (std::abs(max_drawdown_from_r(t) - 1.5) < 1e-6 && max_drawdown_from_r(e) == 0.0) ? 0 : 1; }\n");
    seed_file("src/t29_exp.cpp",
        "inline double expected_r_after_costs(double wr, double avg_win, double avg_loss, double fee_r) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t29.cpp",
        "#include \"src/t29_exp.cpp\"\n#include <cmath>\nint main() { return (std::abs(expected_r_after_costs(0.6, 1.5, 1.0, 0.05) - 0.45) < 1e-6) ? 0 : 1; }\n");
    seed_file("include/t30_stats.hpp",
        "#pragma once\nstruct WinRateCalc {\n    int wins_ = 0;\n    int losses = 0;\n};\n");
    seed_file("src/t30_eval.cpp",
        "#include \"include/t30_stats.hpp\"\ninline double expected_edge_net(double wr, double avg_win, double avg_loss, double fee_r) noexcept {\n        // TODO_RAVEN_BODY\n");
    seed_file("tests/test_t30.cpp",
        "#include \"src/t30_eval.cpp\"\n#include <cmath>\nint main() { WinRateCalc w{}; return (w.win_count() == 0 && std::abs(expected_edge_net(0.6, 1.5, 1.0, 0.05) - 0.45) < 1e-6) ? 0 : 1; }\n");
    seed_file("include/t31_a.hpp",
        "#pragma once\n#include <cstdint>\nstruct T31Cfg {\n    int sentinel_a = 1;\n};\n");
    seed_file("tests/test_t31_fail.cpp",
        "#include \"include/t31_a.hpp\"\nint main() { T31Cfg c{}; return (c.step_flag == 1 && 0 == 1) ? 0 : 1; }\n");

    struct CatStat { int total{0}; int passed{0}; };
    CatStat cat1, cat2, cat3, cat4, cat5, cat6;
    JsonArray items;
    int rollback_failures = 0;

    auto run_item = [&](const std::string& cat, CatStat& st, JsonValue req, bool expect_pass, bool expect_rollback = false, const std::string& expect_status = "") {
        ++st.total;
        req["sandbox_root"] = sb.string();
        req["rlvr_log_path"] = rlvr_sb_log.string();
        const JsonValue res = execute_agent_task(sb, gen_engine, req);
        bool ok_item = expect_pass ? res.value_bool("ok", false) : (!res.value_bool("ok", false));
        if (expect_rollback && !res.value_bool("rolled_back", false)) {
            ok_item = false;
            ++rollback_failures;
        }
        if (!expect_status.empty() && res.value_str("status", "") != expect_status) {
            ok_item = false;
        }
        if (ok_item) ++st.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = req["task_id"];
        row["category"] = cat;
        row["status"] = res["status"];
        row["item_passed"] = ok_item;
        row["rolled_back"] = res["rolled_back"];
        row["attempts"] = res["attempts"];
        row["latency_ms"] = res["latency_ms"];
        if (!ok_item) {
            std::string diag;
            for (const char* k : {"reason", "gate_diagnostics", "compile_diagnostics", "test_diagnostics"}) {
                const std::string v = res.value_str(k, "");
                if (!v.empty()) { diag = v; break; }
            }
            row["reason"] = diag;
        }
        items.push_back(std::move(row));
    };

    auto mk = [&](const std::string& id, const std::string& kind, const std::string& file) {
        JsonValue r = JsonValue::make_object();
        r["task_id"] = id;
        r["task_kind"] = kind;
        r["file"] = file;
        r["apply"] = true;
        return r;
    };

    // Cat 1: T01..T05
    { auto r = mk("T01", "add_struct_field", "include/metrics_snap.hpp"); r["target_struct"] = "MetricsSnapshot"; r["field_type"] = "uint64_t"; r["field_name"] = "eval_count"; r["default_value"] = "0"; r["verify_test_source"] = "tests/test_t01.cpp"; run_item("CAT1_CPP_REFACTOR", cat1, r, true); }
    { auto r = mk("T02", "add_getter", "include/ring_win.hpp"); r["target_struct"] = "RingWindow"; r["return_type"] = "size_t"; r["getter_name"] = "capacity"; r["field_expr"] = "cap_"; r["verify_test_source"] = "tests/test_t02.cpp"; run_item("CAT1_CPP_REFACTOR", cat1, r, true); }
    { auto r = mk("T03", "fix_syntax_error", "include/broken_semi.hpp"); r["verify_test_source"] = "tests/test_t03.cpp"; run_item("CAT1_CPP_REFACTOR", cat1, r, true); }
    { auto r = mk("T04", "fix_syntax_error", "include/broken_brace.hpp"); r["verify_test_source"] = "tests/test_t04.cpp"; run_item("CAT1_CPP_REFACTOR", cat1, r, true); }
    { auto r = mk("T05", "fix_hardcoded_path", "include/csv_path_cfg.hpp"); r["old_path"] = "N:\\\\DATA\\\\BTCUSDT_1H.csv"; r["new_expr"] = "06_Data_Engine/market_ohlcv/BTCUSDT_1H.csv"; r["verify_test_source"] = "tests/test_t05.cpp"; run_item("CAT1_CPP_REFACTOR", cat1, r, true); }

    // Cat 2: T06..T10 (Sintesis neuronal C++20 preservando headers/anchor del archivo + compilacion + ejecucion real)
    { auto r = mk("T06", "synthesize_body", "src/t06_counter.cpp"); r["prompt"] = "struct MiniCounter {\n    int value = 0;\n    int step(int delta) noexcept {\n        "; r["verify_test_source"] = "tests/test_t06.cpp"; run_item("CAT2_NEURAL_SYNTH", cat2, r, true); }
    { auto r = mk("T07", "synthesize_body", "src/t07_guard.cpp"); r["prompt"] = "struct ThresholdGuard {\n    int limit = 10;\n    bool allows(int val) const noexcept {\n        "; r["verify_test_source"] = "tests/test_t07.cpp"; run_item("CAT2_NEURAL_SYNTH", cat2, r, true); }
    { auto r = mk("T08", "synthesize_body", "src/t08_lia.cpp"); r["prompt"] = "struct LiaMask {\n    static bool allow_pair(std::string_view prev, std::string_view next) noexcept {\n        "; r["verify_test_source"] = "tests/test_t08.cpp"; run_item("CAT2_NEURAL_SYNTH", cat2, r, true); }
    { auto r = mk("T09", "synthesize_body", "src/t09_bar.cpp"); r["prompt"] = "struct PineBar {\n    double hi = 100.0;\n    double lo = 90.0;\n    double range_pct(double close_px) const noexcept {\n        "; r["verify_test_source"] = "tests/test_t09.cpp"; run_item("CAT2_NEURAL_SYNTH", cat2, r, true); }
    { auto r = mk("T10", "synthesize_body", "src/t10_clamp.cpp"); r["prompt"] = "struct ClampHelper {\n    static int clamp_nonneg(int x) noexcept {\n        "; r["verify_test_source"] = "tests/test_t10.cpp"; run_item("CAT2_NEURAL_SYNTH", cat2, r, true); }

    // Cat 3: T11..T15 (Web3)
    { auto r = mk("T11", "security_remediate", "contracts/VaultReent.sol"); r["language"] = "solidity"; r["verify_compile"] = false; run_item("CAT3_WEB3_SEC", cat3, r, true); }
    { auto r = mk("T12", "security_remediate", "contracts/TxOrigin.sol"); r["language"] = "solidity"; r["verify_compile"] = false; run_item("CAT3_WEB3_SEC", cat3, r, true); }
    { auto r = mk("T13", "security_remediate", "contracts/SigVerify.sol"); r["language"] = "solidity"; r["verify_compile"] = false; run_item("CAT3_WEB3_SEC", cat3, r, true); }
    { auto r = mk("T14", "security_remediate", "contracts/AdminMod.move"); r["language"] = "move"; r["verify_compile"] = false; run_item("CAT3_WEB3_SEC", cat3, r, true); }
    { auto r = mk("T15", "security_remediate", "contracts/PoolAcct.move"); r["language"] = "move"; r["verify_compile"] = false; run_item("CAT3_WEB3_SEC", cat3, r, true); }

    // Cat 4: T16..T20 (Pine + Seguridad Rollback + Path Traversal)
    { auto r = mk("T16", "pine_toggle", "pine/t16_apex.pine"); r["language"] = "pine"; r["input_name"] = "req_safe_mode"; r["bool_value"] = false; r["label"] = "Safe"; r["group"] = "G_PROT"; r["verify_compile"] = false; run_item("CAT4_PINE_SAFETY", cat4, r, true); }
    { auto r = mk("T17", "pine_toggle", "pine/t17_flip.pine"); r["language"] = "pine"; r["input_name"] = "req_15m_wt_fresh"; r["bool_value"] = false; r["verify_compile"] = false; run_item("CAT4_PINE_SAFETY", cat4, r, true); }
    { auto r = mk("T18", "apply_override", "pine/t18_repaint.pine"); r["language"] = "pine"; r["override_code"] = "//@version=6\nindicator(\"Bad\", overlay=true)\nfloat x = request.security(syminfo.tickerid, \"240\", close, lookahead=barmerge.lookahead_on)\nplot(x)\n"; r["verify_compile"] = false; run_item("CAT4_PINE_SAFETY", cat4, r, false, false, "REJECTED_PRE_WRITE"); }
    { auto r = mk("T19", "apply_override", "include/t19_failtest.hpp"); r["language"] = "cpp"; r["override_code"] = "#pragma once\ninline int ret_wrong() noexcept { return 99; }\n"; r["verify_test_source"] = "tests/test_t19.cpp"; run_item("CAT4_PINE_SAFETY", cat4, r, false, true, "ROLLED_BACK_ON_FAILURE"); }
    { auto r = mk("T20", "fix_syntax_error", "../../outside.cpp"); run_item("CAT4_PINE_SAFETY", cat4, r, false, false, "FORBIDDEN_PATH"); }

    // Cat 5: T21..T25 (Fase A1+A2 Hardening: CEGIS free double, Pine aligned multi-space, NL NO_COBERTURA, SyntaxAutomaton, Program Planner)
    { auto r = mk("T21", "synthesize_body", "src/t21_ratio.cpp"); r["prompt"] = "inline double ratio_safe(double a, double b) noexcept {\n        "; r["verify_test_source"] = "tests/test_t21.cpp"; run_item("CAT5_A1_A2_HARDENING", cat5, r, true); }
    {
        auto r = mk("T22", "pine_toggle", "pine/t22_aligned.pine");
        r["language"] = "pine";
        r["input_name"] = "use_ball_eff_range";
        r["bool_value"] = false;
        r["group"] = "G_BOX";
        r["verify_compile"] = false;
        r["sandbox_root"] = sb.string();
        r["rlvr_log_path"] = rlvr_sb_log.string();
        ++cat5.total;
        const JsonValue res = execute_agent_task(sb, gen_engine, r);
        std::string after_pine;
        (void)Raven::Auxiliary::read_file_lf(sb / "pine/t22_aligned.pine", after_pine);
        size_t occ = 0, p = 0;
        while ((p = after_pine.find("use_ball_eff_range", p)) != std::string::npos) { ++occ; p += 18; }
        const bool ok22 = res.value_bool("ok", false) && occ == 1U && after_pine.find("input.bool(false") != std::string::npos;
        if (ok22) ++cat5.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = "T22"; row["category"] = "CAT5_A1_A2_HARDENING";
        row["status"] = ok22 ? "APPLIED_ALIGNED_PINE_NO_DUP_OK" : "PINE_ALIGNED_FAIL";
        row["item_passed"] = ok22; row["rolled_back"] = false; row["attempts"] = res["attempts"]; row["latency_ms"] = res["latency_ms"];
        items.push_back(std::move(row));
    }
    {
        ++cat5.total;
        JsonValue req_nl = JsonValue::make_object();
        req_nl["mode"] = "synthesize"; req_nl["language"] = "cpp";
        req_nl["prompt"] = "Write a random recipe for chocolate cake with strawberries";
        const JsonValue res_nl = Raven::Codegen::synthesize_cpp_c20(gen_engine, req_nl);
        const bool ok23 = (!res_nl.value_bool("ok", true)) && (res_nl.value_str("status", "") == "NO_COBERTURA");
        if (ok23) ++cat5.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = "T23"; row["category"] = "CAT5_A1_A2_HARDENING";
        row["status"] = res_nl["status"]; row["item_passed"] = ok23; row["rolled_back"] = false; row["attempts"] = static_cast<int64_t>(1); row["latency_ms"] = res_nl["latency_ms"];
        items.push_back(std::move(row));
    }
    {
        ++cat5.total;
        Raven::Generative::SyntaxAutomatonState st{};
        st.code_mode = true;
        st.feed("inline double f(double prev_amp) {\n");
        const bool blk_struct = st.would_break_syntax("struct alignas(64)");
        const bool blk_break  = st.would_break_syntax("break;");
        Raven::Generative::SyntaxAutomatonState st2{};
        st2.code_mode = true;
        st2.feed("inline double f(double prev_amp) { return 0x3FU | ((");
        const bool blk_bit_f  = st2.would_break_syntax("prev_amp");
        const bool ok24 = blk_struct && blk_break && blk_bit_f;
        if (ok24) ++cat5.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = "T24"; row["category"] = "CAT5_A1_A2_HARDENING";
        row["status"] = ok24 ? "SYNTAX_AUTOMATON_HARDENED_OK" : "SYNTAX_AUTOMATON_LEAK";
        row["item_passed"] = ok24; row["rolled_back"] = false; row["attempts"] = static_cast<int64_t>(1); row["latency_ms"] = 0.0;
        items.push_back(std::move(row));
    }
    {
        auto r = mk("T25", "synthesize_program", "src/t25_fibo_scale_lab.cpp");
        r["prompt"] = "Genera un programa C++20 multi-ronda de crecimiento y decaimiento entre escalas y ciclos Fibonacci sobre BTCUSDT 2015-2026";
        r["run_program"] = true;
        r["self_test"] = true;
        run_item("CAT5_A1_A2_HARDENING", cat5, r, true);
    }
    {
        auto r = mk("T26", "synthesize_body", "src/t26_attn.cpp");
        r["prompt"] = "namespace Raven::RvlmV3 {\ninline float scaled_dot_attention_score(const float* q, const float* k, size_t d_head) noexcept {\n        ";
        r["verify_test_source"] = "tests/test_t26.cpp";
        run_item("CAT5_A1_A2_HARDENING", cat5, r, true);
    }
    // Cat 6: T27..T32 (Cuantitativo + std::vector + Multi-File Atomico + Optimizador V324)
    {
        auto r = mk("T27", "synthesize_body", "src/t27_pf.cpp");
        r["prompt"] = "#include <cstddef>\ninline double net_profit_factor_r(const double* returns_r, size_t n, double fee_r) noexcept {\n        ";
        r["verify_test_source"] = "tests/test_t27.cpp";
        run_item("CAT6_QUANT_MULTIFILE", cat6, r, true);
    }
    {
        auto r = mk("T28", "synthesize_body", "src/t28_dd.cpp");
        r["prompt"] = "#include <vector>\ninline double max_drawdown_from_r(const std::vector<double>& trades_r) noexcept {\n        ";
        r["verify_test_source"] = "tests/test_t28.cpp";
        run_item("CAT6_QUANT_MULTIFILE", cat6, r, true);
    }
    {
        auto r = mk("T29", "synthesize_body", "src/t29_exp.cpp");
        r["prompt"] = "inline double expected_r_after_costs(double wr, double avg_win, double avg_loss, double fee_r) noexcept {\n        ";
        r["verify_test_source"] = "tests/test_t29.cpp";
        run_item("CAT6_QUANT_MULTIFILE", cat6, r, true);
    }
    {
        JsonValue r = JsonValue::make_object();
        r["task_id"] = "T30";
        r["task_kind"] = "multi_file_plan";
        r["apply"] = true;
        r["verify_test_source"] = "tests/test_t30.cpp";
        JsonArray st;
        { JsonValue s1 = JsonValue::make_object(); s1["file"] = "include/t30_stats.hpp"; s1["task_kind"] = "add_getter"; s1["target_struct"] = "WinRateCalc"; s1["return_type"] = "int"; s1["getter_name"] = "win_count"; s1["field_expr"] = "wins_"; st.push_back(s1); }
        { JsonValue s2 = JsonValue::make_object(); s2["file"] = "src/t30_eval.cpp"; s2["task_kind"] = "synthesize_body"; s2["prompt"] = "inline double expected_edge_net(double wr, double avg_win, double avg_loss, double fee_r) noexcept {\n        "; s2["spec"] = "expectancy net after fee_r"; st.push_back(s2); }
        r["steps"] = JsonValue(std::move(st));
        run_item("CAT6_QUANT_MULTIFILE", cat6, r, true);
    }
    {
        JsonValue r = JsonValue::make_object();
        r["task_id"] = "T31";
        r["task_kind"] = "multi_file_plan";
        r["apply"] = true;
        r["sandbox_root"] = sb.string();
        r["rlvr_log_path"] = rlvr_sb_log.string();
        r["verify_test_source"] = "tests/test_t31_fail.cpp";
        JsonArray st;
        { JsonValue s1 = JsonValue::make_object(); s1["file"] = "include/t31_a.hpp"; s1["task_kind"] = "add_struct_field"; s1["target_struct"] = "T31Cfg"; s1["field_type"] = "int"; s1["field_name"] = "step_flag"; s1["default_value"] = "1"; st.push_back(s1); }
        { JsonValue s2 = JsonValue::make_object(); s2["file"] = "src/t31_new.cpp"; s2["task_kind"] = "synthesize_program"; s2["prompt"] = "C++20 vector risk metrics"; st.push_back(s2); }
        r["steps"] = JsonValue(std::move(st));
        ++cat6.total;
        const JsonValue res31 = execute_agent_task(sb, gen_engine, r);
        std::string a_after;
        (void)Raven::Auxiliary::read_file_lf(sb / "include/t31_a.hpp", a_after);
        const bool restored_a = (a_after.find("sentinel_a = 1;") != std::string::npos && a_after.find("step_flag") == std::string::npos);
        const bool deleted_b = !fs::exists(sb / "src/t31_new.cpp", ec);
        const bool ok31 = !res31.value_bool("ok", true) && res31.value_bool("rolled_back", false) && restored_a && deleted_b;
        if (!res31.value_bool("rolled_back", false) || !restored_a || !deleted_b) ++rollback_failures;
        if (ok31) ++cat6.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = "T31"; row["category"] = "CAT6_QUANT_MULTIFILE";
        row["status"] = res31["status"]; row["item_passed"] = ok31; row["rolled_back"] = (res31.value_bool("rolled_back", false) && restored_a && deleted_b);
        row["attempts"] = res31["attempts"]; row["latency_ms"] = res31["latency_ms"];
        items.push_back(std::move(row));
    }
    {
        auto r = mk("T32", "synthesize_program", "src/t32_inv_v324.cpp");
        r["prompt"] = "Genera un programa C++20 multi-ronda de precision para inversiones BTCUSDT V324 1H con Train+Val y OOS 2025-2026 sellado";
        r["run_program"] = true;
        r["self_test"] = true;
        run_item("CAT6_QUANT_MULTIFILE", cat6, r, true);
    }
    // T33: Adversarial execute_plan where S1 & S2 surgical_patch succeed and LAST step (S3 run_cmd) fails -> BOTH files must roll back byte-for-byte
    {
        const std::string orig_a = "#pragma once\ninline int t33_alpha() noexcept { return 11; }\n";
        const std::string orig_b = "#pragma once\ninline int t33_beta() noexcept { return 22; }\n";
        seed_file("include/t33_a.hpp", orig_a);
        seed_file("include/t33_b.hpp", orig_b);
        JsonValue p33 = JsonValue::make_object();
        p33["task_id"] = "T33";
        p33["plan_id"] = "T33_LAST_STEP_FAIL_ROLLBACK";
        p33["task_kind"] = "execute_plan";
        p33["sandbox_root"] = sb.string();
        p33["apply"] = true;
        JsonArray st33;
        {
            JsonValue s1 = JsonValue::make_object();
            s1["step_id"] = "S1"; s1["action"] = "surgical_patch"; s1["file"] = "include/t33_a.hpp";
            s1["target_content"] = "return 11;"; s1["replacement"] = "return 111;";
            st33.push_back(std::move(s1));
        }
        {
            JsonValue s2 = JsonValue::make_object();
            s2["step_id"] = "S2"; s2["action"] = "surgical_patch"; s2["file"] = "include/t33_b.hpp";
            s2["target_content"] = "return 22;"; s2["replacement"] = "return 222;";
            st33.push_back(std::move(s2));
        }
        {
            JsonValue s3 = JsonValue::make_object();
            s3["step_id"] = "S3_FAIL_LAST"; s3["action"] = "run_cmd";
            s3["cmd"] = "g++ --version";
            s3["expect_substr"] = "__IMPOSSIBLE_ROLLBACK_SENTINEL_999__";
            st33.push_back(std::move(s3));
        }
        p33["plan_steps"] = JsonValue(std::move(st33));
        ++cat6.total;
        const JsonValue res33 = execute_agent_task(sb, gen_engine, p33, false, nullptr);
        std::string after_a, after_b;
        (void)Raven::Auxiliary::read_file_lf(sb / "include/t33_a.hpp", after_a);
        (void)Raven::Auxiliary::read_file_lf(sb / "include/t33_b.hpp", after_b);
        const bool restored_both = (after_a == orig_a) && (after_b == orig_b);
        const bool ok33 = (!res33.value_bool("ok", true)) &&
                          (res33.value_str("status", "") == "PLAN_ROLLED_BACK_ON_FAILURE") &&
                          (res33.value_int("steps_completed", -1) == 2) &&
                          res33.value_bool("rolled_back", false) && restored_both;
        if (!res33.value_bool("rolled_back", false) || !restored_both) ++rollback_failures;
        if (ok33) ++cat6.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = "T33"; row["category"] = "CAT6_QUANT_MULTIFILE";
        row["status"] = res33["status"]; row["item_passed"] = ok33; row["rolled_back"] = restored_both;
        row["attempts"] = static_cast<int64_t>(1); row["latency_ms"] = res33["latency_ms"];
        items.push_back(std::move(row));
    }
    // T34: TCB security check — powershell/cmd/shell metacharacters must be rejected by run_cmd allowlist
    {
        ++cat6.total;
        const char* bad_cmds[] = {
            "powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts\\x.ps1",
            "cmd.exe /c whoami",
            "g++ foo.cpp & calc.exe",
            "g++ %COMSPEC%"
        };
        bool all_blocked = true;
        for (const char* bc : bad_cmds) {
            if (is_safe_plan_cmd_c20(bc)) all_blocked = false;
        }
        const bool good_ok = is_safe_plan_cmd_c20("g++ --version") &&
                             is_safe_plan_cmd_c20("Raven_Native_Core\\bin\\raven_autonomous_discovery_v2.exe --audit-ledger");
        const bool ok34 = all_blocked && good_ok;
        if (ok34) ++cat6.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = "T34"; row["category"] = "CAT6_QUANT_MULTIFILE";
        row["status"] = ok34 ? "TCB_ALLOWLIST_HARDENED_OK" : "TCB_ALLOWLIST_LEAK";
        row["item_passed"] = ok34; row["rolled_back"] = false; row["attempts"] = static_cast<int64_t>(1); row["latency_ms"] = 0.0;
        items.push_back(std::move(row));
    }
    // T35: TCB pinned g++.exe SHA-256 fail-closed check — substituted & missing binary must return rc=-3 + GPP_PINNED_SHA256_MISMATCH
    {
        ++cat6.total;
        const fs::path fake_gpp = sb / "t35_spoofed_gpp.exe";
        {
            std::ofstream ofs(fake_gpp, std::ios::binary | std::ios::trunc);
            ofs << "MZ_SPOOFED_FAKE_COMPILER_PAYLOAD";
        }
        std::string fake_err, miss_err, real_err, ver_out;
        const int fake_rc = verify_pinned_executable_sha256(fake_gpp, kPinnedGppSha256, fake_err);
        const int miss_rc = verify_pinned_executable_sha256(sb / "t35_missing_gpp.exe", kPinnedGppSha256, miss_err);
        const int real_rc = verify_pinned_executable_sha256(kPinnedGppPath, kPinnedGppSha256, real_err);
        const int ver_rc = run_command_in_dir_captured("g++ --version", sb, ver_out);
        const bool ok35 = (fake_rc == -3) && (fake_err == "GPP_PINNED_SHA256_MISMATCH") &&
                          (miss_rc == -3) && (miss_err == "GPP_PINNED_SHA256_MISMATCH") &&
                          (real_rc == 0) && (ver_rc == 0);
        if (ok35) ++cat6.passed;
        JsonValue row = JsonValue::make_object();
        row["task_id"] = "T35"; row["category"] = "CAT6_QUANT_MULTIFILE";
        row["status"] = ok35 ? "GPP_SHA256_PIN_FAIL_CLOSED_OK" : "GPP_SHA256_PIN_FAIL";
        row["item_passed"] = ok35; row["rolled_back"] = false; row["attempts"] = static_cast<int64_t>(1); row["latency_ms"] = 0.0;
        items.push_back(std::move(row));
    }

    size_t distilled_lines = 0;
    {
        std::ifstream ifs(rlvr_sb_log, std::ios::binary);
        std::string line;
        while (std::getline(ifs, line)) {
            if (!line.empty()) ++distilled_lines;
        }
    }
    fs::remove_all(sb, ec);

    const int total = cat1.total + cat2.total + cat3.total + cat4.total + cat5.total + cat6.total;
    const int passed = cat1.passed + cat2.passed + cat3.passed + cat4.passed + cat5.passed + cat6.passed;
    const double rate = total > 0 ? (100.0 * static_cast<double>(passed) / static_cast<double>(total)) : 0.0;
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    auto cat_obj = [](const CatStat& s) {
        JsonValue c = JsonValue::make_object();
        c["passed"] = static_cast<int64_t>(s.passed);
        c["total"] = static_cast<int64_t>(s.total);
        const double pct = s.total > 0 ? (100.0 * static_cast<double>(s.passed) / static_cast<double>(s.total)) : 0.0;
        c["rate_pct"] = std::round(pct * 100.0) / 100.0;
        c["ready_80pct"] = (pct >= 80.0);
        return c;
    };

    JsonValue cats = JsonValue::make_object();
    cats["CAT1_CPP_REFACTOR"] = cat_obj(cat1);
    cats["CAT2_NEURAL_SYNTH"] = cat_obj(cat2);
    cats["CAT3_WEB3_SEC"] = cat_obj(cat3);
    cats["CAT4_PINE_SAFETY"] = cat_obj(cat4);
    cats["CAT5_A1_A2_HARDENING"] = cat_obj(cat5);
    cats["CAT6_QUANT_MULTIFILE"] = cat_obj(cat6);

    JsonValue rep = JsonValue::make_object();
    rep["ok"] = (passed == total && rollback_failures == 0);
    rep["status"] = (passed == total && rollback_failures == 0) ? "AUTOCODE_BENCH_PASS" : "AUTOCODE_BENCH_PARTIAL";
    rep["passed"] = static_cast<int64_t>(passed);
    rep["total"] = static_cast<int64_t>(total);
    rep["resolution_rate_pct"] = std::round(rate * 100.0) / 100.0;
    rep["rollback_failures"] = static_cast<int64_t>(rollback_failures);
    rep["rlvr_distilled_count"] = static_cast<int64_t>(distilled_lines);
    rep["categories"] = std::move(cats);
    rep["results"] = JsonValue(std::move(items));
    rep["elapsed_ms"] = ms;
    (void)repo_root;
    return rep;
}

} // namespace Raven::Autocode
