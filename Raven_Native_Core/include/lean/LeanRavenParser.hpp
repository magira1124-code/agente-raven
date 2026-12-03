// NIRVEN_SOVEREIGN_GENESIS_CORE
// ============================================================================
// Module: LeanRavenParser.hpp (RVFL / RFV v2.13 - Hardened Parser & RLVR Oracle)
// Specification: Recursive-Descent Parser, Scoped Namespace Elaborator &
//                Goal-Locked RLVR Witness Oracle (`verifyRLVRTarget`).
// Security:
//   1. Rejects numeric literal overflow (> MAX_PEANO_LITERAL) using uint64_t.
//   2. Enforces AST/parser recursion depth bounds (MAX_PARSER_DEPTH = 256, MAX_TERM_DEPTH = 1024).
//   3. Forbids `axiom`, `constant`, and `variable` in Verifier/RLVR mode.
//   4. Enforces real lexical `namespace` / `end` scope resolution & prefixing.
//   5. Distinguishes anonymous `example` from named `theorem` witnesses.
//   6. Provides `verifyRLVRTarget(src, targetName, expectedPropSrc)` to verify
//      an exact named theorem against a sealed-prelude target proposition in Sort(0).
//   7. Rejects invisible zero-width UTF-8 characters outside comments (allows BOM only at i == 0).
//   8. Dedicated 8 MB stack thread execution for RLVR oracle verification (runWithDedicatedStack).
//   9. MAX_SOURCE_BYTES = 1 MB and 5000 ms silicon watchdog timeout protection.
// Architecture: Pure C++20 | Zero Dependencies | Zero Telemetry
// Autor Principal & Creador: NirvenLabs
// Co-Disenado por: Nirven Node Labs + Raven Titan + Antigravity
// Watermark: 0x4E495256454E
// ============================================================================

#pragma once

#include "lean/LeanRavenKernel.hpp"
#include "security/Sha256.hpp"
#include <string>
#include <vector>
#include <cctype>
#include <stdexcept>
#include <sstream>
#include <iostream>
#include <chrono>
#include <functional>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

namespace Raven::Core::Lean {

enum class TokenKind {
    Ident,
    Number,
    UInt64Number, // e.g. 4096u64
    Colon,        // :
    Assign,       // :=
    Arrow,        // -> or →
    FatArrow,     // => or ⇒
    LParen,       // (
    RParen,       // )
    Comma,        // ,
    Plus,         // +
    Star,         // *
    Equal,        // =
    HashCheck,    // #check
    HashReduce,   // #reduce
    HashPrint,    // #print
    KwNamespace,  // namespace
    KwEnd,        // end
    KwVariable,   // variable
    KwAxiom,      // axiom
    KwDef,        // def
    KwTheorem,    // theorem or lemma
    KwExample,    // example (anonymous verification; never satisfies a named RLVR target)
    KwFun,        // fun or λ
    KwForall,     // forall or ∀
    KwLet,        // let
    KwIn,         // in
    KwProp,       // Prop
    KwType,       // Type
    Eof
};

struct Token {
    TokenKind kind{TokenKind::Eof};
    std::string text;
    uint32_t numVal{0};
    uint64_t u64Val{0};
    size_t line{1};
};

class LeanLexer {
public:
    static std::vector<Token> tokenize(const std::string& src) {
        std::vector<Token> tokens;
        size_t i = 0;
        size_t n = src.size();
        size_t line = 1;

        // Allow optional UTF-8 BOM (EF BB BF) strictly at byte 0 of the stream
        if (n >= 3 &&
            static_cast<unsigned char>(src[0]) == 0xEF &&
            static_cast<unsigned char>(src[1]) == 0xBB &&
            static_cast<unsigned char>(src[2]) == 0xBF) {
            i = 3;
        }

        while (i < n) {
            unsigned char c = static_cast<unsigned char>(src[i]);
            if (std::isspace(c)) {
                if (c == '\n') line++;
                i++;
                continue;
            }
            // Reject invisible zero-width UTF-8 sequences outside comments (anti-spoofing / anti-trojan-source)
            if (c == 0xEF && i + 2 < n &&
                static_cast<unsigned char>(src[i + 1]) == 0xBB &&
                static_cast<unsigned char>(src[i + 2]) == 0xBF) {
                throw TypeError("Error lexico (linea " + std::to_string(line) +
                                "): caracter invisible UTF-8 BOM (U+FEFF) prohibido fuera del inicio del archivo");
            }
            if (c == 0xE2 && i + 2 < n) {
                unsigned char c1 = static_cast<unsigned char>(src[i + 1]);
                unsigned char c2 = static_cast<unsigned char>(src[i + 2]);
                if ((c1 == 0x80 && (c2 >= 0x8B && c2 <= 0x8F)) ||
                    (c1 == 0x81 && (c2 >= 0xA0 && c2 <= 0xAF))) {
                    throw TypeError("Error lexico (linea " + std::to_string(line) +
                                    "): caracter invisible zero-width UTF-8 prohibido fuera de comentarios");
                }
            }
            // Line comment: -- ...
            if (src[i] == '-' && i + 1 < n && src[i + 1] == '-') {
                i += 2;
                while (i < n && src[i] != '\n') i++;
                continue;
            }
            // Block comment: /- ... -/
            if (src[i] == '/' && i + 1 < n && src[i + 1] == '-') {
                size_t startLine = line;
                i += 2;
                int depth = 1;
                while (i < n && depth > 0) {
                    if (src[i] == '\n') line++;
                    if (src[i] == '/' && i + 1 < n && src[i + 1] == '-') {
                        depth++;
                        i += 2;
                    } else if (src[i] == '-' && i + 1 < n && src[i + 1] == '/') {
                        depth--;
                        i += 2;
                    } else {
                        i++;
                    }
                }
                if (depth > 0) {
                    throw TypeError("Comentario de bloque '/-' sin cerrar iniciado en linea " + std::to_string(startLine));
                }
                continue;
            }
            // Unicode arrows & quantifiers
            if (c == 0xE2 && i + 2 < n &&
                static_cast<unsigned char>(src[i + 1]) == 0x86 &&
                static_cast<unsigned char>(src[i + 2]) == 0x92) {
                tokens.push_back({TokenKind::Arrow, "->", 0, line});
                i += 3;
                continue;
            }
            if (c == 0xE2 && i + 2 < n &&
                static_cast<unsigned char>(src[i + 1]) == 0x87 &&
                static_cast<unsigned char>(src[i + 2]) == 0x92) {
                tokens.push_back({TokenKind::FatArrow, "=>", 0, line});
                i += 3;
                continue;
            }
            if (c == 0xE2 && i + 2 < n &&
                static_cast<unsigned char>(src[i + 1]) == 0x88 &&
                static_cast<unsigned char>(src[i + 2]) == 0x80) {
                tokens.push_back({TokenKind::KwForall, "forall", 0, line});
                i += 3;
                continue;
            }
            if (c == 0xCE && i + 1 < n &&
                static_cast<unsigned char>(src[i + 1]) == 0xBB) {
                tokens.push_back({TokenKind::KwFun, "fun", 0, line});
                i += 2;
                continue;
            }

            // Multi-char ASCII operators
            if (src[i] == ':' && i + 1 < n && src[i + 1] == '=') {
                tokens.push_back({TokenKind::Assign, ":=", 0, line});
                i += 2;
                continue;
            }
            if (src[i] == '-' && i + 1 < n && src[i + 1] == '>') {
                tokens.push_back({TokenKind::Arrow, "->", 0, line});
                i += 2;
                continue;
            }
            if (src[i] == '=' && i + 1 < n && src[i + 1] == '>') {
                tokens.push_back({TokenKind::FatArrow, "=>", 0, line});
                i += 2;
                continue;
            }

            // Single-char punctuation
            if (src[i] == ':') { tokens.push_back({TokenKind::Colon, ":", 0, line}); i++; continue; }
            if (src[i] == '(') { tokens.push_back({TokenKind::LParen, "(", 0, line}); i++; continue; }
            if (src[i] == ')') { tokens.push_back({TokenKind::RParen, ")", 0, line}); i++; continue; }
            if (src[i] == ',') { tokens.push_back({TokenKind::Comma, ",", 0, line}); i++; continue; }
            if (src[i] == '+') { tokens.push_back({TokenKind::Plus, "+", 0, line}); i++; continue; }
            if (src[i] == '*') { tokens.push_back({TokenKind::Star, "*", 0, line}); i++; continue; }
            if (src[i] == '=') { tokens.push_back({TokenKind::Equal, "=", 0, line}); i++; continue; }

            // Directives (#check, #reduce, #print)
            if (src[i] == '#') {
                size_t start = i++;
                while (i < n && std::isalpha(static_cast<unsigned char>(src[i]))) i++;
                std::string word = src.substr(start, i - start);
                if (word == "#check") tokens.push_back({TokenKind::HashCheck, word, 0, line});
                else if (word == "#reduce" || word == "#eval") tokens.push_back({TokenKind::HashReduce, word, 0, line});
                else if (word == "#print") tokens.push_back({TokenKind::HashPrint, word, 0, line});
                else throw TypeError("Directiva desconocida en linea " + std::to_string(line) + ": " + word);
                continue;
            }

            // Numbers: <N>u64 -> UInt64Lit (uint64_t overflow checked); otherwise Peano Nat (<= MAX_PEANO_LITERAL)
            if (std::isdigit(c)) {
                size_t start = i;
                size_t digEnd = i;
                while (digEnd < n && std::isdigit(static_cast<unsigned char>(src[digEnd]))) digEnd++;
                const bool hasU64Suffix =
                    (digEnd + 3 <= n) &&
                    (src[digEnd] == 'u' || src[digEnd] == 'U') &&
                    src[digEnd + 1] == '6' && src[digEnd + 2] == '4' &&
                    (digEnd + 3 == n || (!std::isalnum(static_cast<unsigned char>(src[digEnd + 3])) && src[digEnd + 3] != '_'));
                if (hasU64Suffix) {
                    uint64_t val64 = 0ULL;
                    for (size_t k = start; k < digEnd; ++k) {
                        uint64_t d = static_cast<uint64_t>(src[k] - '0');
                        if (val64 > (UINT64_MAX - d) / 10ULL) {
                            throw TypeError("Desbordamiento uint64_t en literal u64 (linea " +
                                            std::to_string(line) + "): '" + src.substr(start, digEnd + 3 - start) + "'");
                        }
                        val64 = val64 * 10ULL + d;
                    }
                    i = digEnd + 3;
                    tokens.push_back({TokenKind::UInt64Number, src.substr(start, i - start), 0U, val64, line});
                    continue;
                }
                uint64_t val = 0;
                while (i < n && std::isdigit(static_cast<unsigned char>(src[i]))) {
                    val = val * 10ULL + static_cast<uint64_t>(src[i] - '0');
                    if (val > static_cast<uint64_t>(MAX_PEANO_LITERAL)) {
                        while (i < n && std::isdigit(static_cast<unsigned char>(src[i]))) i++;
                        throw TypeError("Desbordamiento de literal numerico en lexer (linea " +
                                        std::to_string(line) + "): '" + src.substr(start, i - start) +
                                        "' excede MAX_PEANO_LITERAL (" + std::to_string(MAX_PEANO_LITERAL) + ")");
                    }
                    i++;
                }
                tokens.push_back({TokenKind::Number, src.substr(start, i - start), static_cast<uint32_t>(val), 0ULL, line});
                continue;
            }

            // Identifiers & Keywords
            if (std::isalpha(c) || c == '_') {
                size_t start = i;
                while (i < n) {
                    unsigned char ch = static_cast<unsigned char>(src[i]);
                    if (std::isalnum(ch) || ch == '_' || ch == '.' || ch == '\'') {
                        i++;
                    } else {
                        break;
                    }
                }
                std::string word = src.substr(start, i - start);
                if (word.front() == '.' || word.back() == '.' || word.find("..") != std::string::npos) {
                    throw TypeError("Identificador con formato de punto invalido en linea " + std::to_string(line) + ": '" + word + "'");
                }
                if (word == "namespace") tokens.push_back({TokenKind::KwNamespace, word, 0, line});
                else if (word == "end") tokens.push_back({TokenKind::KwEnd, word, 0, line});
                else if (word == "variable" || word == "variables") tokens.push_back({TokenKind::KwVariable, word, 0, line});
                else if (word == "axiom" || word == "constant") tokens.push_back({TokenKind::KwAxiom, word, 0, line});
                else if (word == "def" || word == "abbrev") tokens.push_back({TokenKind::KwDef, word, 0, line});
                else if (word == "theorem" || word == "lemma") tokens.push_back({TokenKind::KwTheorem, word, 0, line});
                else if (word == "example") tokens.push_back({TokenKind::KwExample, word, 0, line});
                else if (word == "fun") tokens.push_back({TokenKind::KwFun, word, 0, line});
                else if (word == "forall") tokens.push_back({TokenKind::KwForall, word, 0, line});
                else if (word == "let") tokens.push_back({TokenKind::KwLet, word, 0, line});
                else if (word == "in") tokens.push_back({TokenKind::KwIn, word, 0, line});
                else if (word == "Prop") tokens.push_back({TokenKind::KwProp, word, 0, line});
                else if (word == "Type") tokens.push_back({TokenKind::KwType, word, 0, line});
                else tokens.push_back({TokenKind::Ident, word, 0, line});
                continue;
            }

            throw TypeError("Caracter inesperado en archivo Lean (linea " + std::to_string(line) + "): '" + std::string(1, src[i]) + "'");
        }

        tokens.push_back({TokenKind::Eof, "", 0, line});
        return tokens;
    }
};

struct BinderGroup {
    std::vector<std::string> names;
    TermPtr type;
};

struct ParseStats {
    uint32_t axiomsAdded{0};
    uint32_t defsVerified{0};
    uint32_t theoremsVerified{0};
    uint32_t examplesVerified{0};
    uint32_t commandsExecuted{0};
    std::vector<std::string> logs;
};

// Maximum parser expression recursion depth. Since recursive descent traverses
// ~7 C++ function calls per precedence level (parseExpr -> parseArrowExpr -> parseEqExpr ->
// parseAddExpr -> parseMulExpr -> parseAppExpr -> parseAtom), MAX_PARSER_DEPTH is sized at 256
// (~1800 stack frames, ~220 KB), safely within the 1 MB default Windows thread stack.
static constexpr uint32_t MAX_PARSER_DEPTH = 256U;

// Deterministic limits for the RLVR oracle and parser
static constexpr size_t DEFAULT_ORACLE_STACK_SIZE = 8 * 1024 * 1024; // 8 MB dedicated thread stack
static constexpr size_t MAX_SOURCE_BYTES = 1024 * 1024; // 1 MB source code limit
static constexpr uint64_t DEFAULT_WATCHDOG_TIMEOUT_MS = 5000; // 5000 ms silicon watchdog timeout

// OS-level thread invocation with a dedicated, custom-sized stack (Win32 CreateThread / POSIX pthread)
template <typename Func>
inline void runWithDedicatedStack(size_t stackSizeBytes, Func&& fn) {
#if defined(_WIN32)
    struct ThreadPayload {
        std::function<void()> task;
        std::exception_ptr excPtr{nullptr};
    };
    ThreadPayload payload{std::forward<Func>(fn), nullptr};

    auto threadProc = [](LPVOID param) -> DWORD {
        auto* p = static_cast<ThreadPayload*>(param);
        try {
            p->task();
        } catch (...) {
            p->excPtr = std::current_exception();
        }
        return 0;
    };

    HANDLE hThread = CreateThread(
        nullptr,
        stackSizeBytes,
        threadProc,
        &payload,
        STACK_SIZE_PARAM_IS_A_RESERVATION,
        nullptr
    );

    if (!hThread) {
        std::thread fallbackTh(std::forward<Func>(fn));
        fallbackTh.join();
        return;
    }

    WaitForSingleObject(hThread, INFINITE);
    CloseHandle(hThread);

    if (payload.excPtr) {
        std::rethrow_exception(payload.excPtr);
    }
#else
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, stackSizeBytes);

    struct ThreadPayload {
        std::function<void()> task;
        std::exception_ptr excPtr{nullptr};
    };
    ThreadPayload payload{std::forward<Func>(fn), nullptr};

    auto threadProc = [](void* param) -> void* {
        auto* p = static_cast<ThreadPayload*>(param);
        try {
            p->task();
        } catch (...) {
            p->excPtr = std::current_exception();
        }
        return nullptr;
    };

    if (pthread_create(&thread, &attr, threadProc, &payload) != 0) {
        pthread_attr_destroy(&attr);
        std::thread fallbackTh(std::forward<Func>(fn));
        fallbackTh.join();
        return;
    }
    pthread_attr_destroy(&attr);
    pthread_join(thread, nullptr);

    if (payload.excPtr) {
        std::rethrow_exception(payload.excPtr);
    }
#endif
}

// Structured result returned by the strict RLVR Oracle
struct RLVRVerificationResult {
    bool verified{false};
    std::string theoremName;
    std::string rawGoalProp;
    std::string elaboratedGoalProp;
    std::string elaboratedGoalHash; // FIPS PUB 180-4 SHA-256 in hexadecimal
    TermPtr expectedPropTerm{nullptr};
    ParseStats stats;
    double elapsedMs{0.0};
    uint64_t globalStepsUsed{0};

    // Forwarding fields for direct access from ParseStats
    uint32_t axiomsAdded{0};
    uint32_t defsVerified{0};
    uint32_t theoremsVerified{0};
    uint32_t examplesVerified{0};
    uint32_t commandsExecuted{0};
    std::vector<std::string> logs;

    // Implicit conversion to ParseStats for full backwards compatibility
    operator ParseStats() const { return stats; }
};

class LeanParser {
public:
    static constexpr uint32_t PARSER_DEPTH_LIMIT = MAX_PARSER_DEPTH;

private:
    std::vector<Token> tokens_;
    size_t pos_{0};
    Environment& env_;
    Context elabCtx_;
    std::vector<std::string> localBinders_;
    std::vector<std::string> namespaceStack_;
    uint32_t parseDepth_{0};

    struct DepthScope {
        uint32_t& d;
        explicit DepthScope(uint32_t& depthRef) : d(depthRef) {
            if (++d > MAX_PARSER_DEPTH) {
                --d;
                throw FuelExhaustedError("Maximum parser recursion depth exceeded");
            }
        }
        ~DepthScope() { --d; }
    };

    const Token& peek(size_t offset = 0) const {
        if (pos_ + offset >= tokens_.size()) return tokens_.back();
        return tokens_[pos_ + offset];
    }

    const Token& consume() {
        const Token& t = peek();
        if (pos_ < tokens_.size() - 1) pos_++;
        return t;
    }

    const Token& expect(TokenKind k, const std::string& msg) {
        if (peek().kind != k) {
            throw TypeError("Error de sintaxis Lean 4 (linea " + std::to_string(peek().line) +
                            "): se esperaba " + msg + ", se encontro '" + peek().text + "'");
        }
        return consume();
    }

    void pushLocal(const std::string& name, const TermPtr& type, const TermPtr& val = nullptr) {
        localBinders_.push_back(name);
        elabCtx_.push(name, type, val);
    }

    void popLocal() {
        if (!localBinders_.empty()) localBinders_.pop_back();
        elabCtx_.pop();
    }

    std::string qualifyName(const std::string& baseName) const {
        if (namespaceStack_.empty()) return baseName;
        std::string prefix;
        for (const auto& ns : namespaceStack_) {
            prefix += ns + ".";
        }
        return prefix + baseName;
    }

    std::string resolveGlobalName(const std::string& name) const {
        // Walk active namespaces from innermost to outermost
        for (size_t depth = namespaceStack_.size(); depth > 0; --depth) {
            std::string prefix;
            for (size_t j = 0; j < depth; ++j) {
                prefix += namespaceStack_[j] + ".";
            }
            std::string candidate = prefix + name;
            if (env_.find(candidate) != nullptr) {
                return candidate;
            }
        }
        return name;
    }

    TermPtr resolveIdent(const std::string& name) const {
        for (size_t i = localBinders_.size(); i > 0; --i) {
            if (localBinders_[i - 1] == name) {
                uint32_t dbIdx = static_cast<uint32_t>(localBinders_.size() - i);
                return Term::mkVar(dbIdx, name);
            }
        }
        return Term::mkConst(resolveGlobalName(name));
    }

    bool isTypedBinderAhead() const {
        if (peek().kind != TokenKind::LParen) return false;
        size_t k = 1;
        if (peek(k).kind != TokenKind::Ident) return false;
        while (peek(k).kind == TokenKind::Ident) k++;
        return peek(k).kind == TokenKind::Colon;
    }

    std::vector< std::pair<std::string, TermPtr> > parseBinderList() {
        std::vector< std::pair<std::string, TermPtr> > result;
        while (isTypedBinderAhead()) {
            consume(); // '('
            std::vector<std::string> names;
            while (peek().kind == TokenKind::Ident) {
                names.push_back(consume().text);
            }
            expect(TokenKind::Colon, "':' en declaracion de parametros");
            TermPtr baseType = parseExpr();
            expect(TokenKind::RParen, "')' al cerrar declaracion de parametros");

            for (size_t i = 0; i < names.size(); ++i) {
                TermPtr shiftedType = lift(baseType, static_cast<int64_t>(i), 0);
                result.push_back({names[i], shiftedType});
                pushLocal(names[i], shiftedType);
            }
        }
        return result;
    }

public:
    LeanParser(std::vector<Token> tokens, Environment& env)
        : tokens_(std::move(tokens)), env_(env) {}

    TermPtr parseExpr() {
        DepthScope scope(parseDepth_);

        if (peek().kind == TokenKind::KwFun) {
            consume(); // 'fun'
            std::vector< std::pair<std::string, TermPtr> > binders;
            if (isTypedBinderAhead()) {
                binders = parseBinderList();
            } else {
                throw TypeError("Se esperaba parametro tipado (x : T) despues de 'fun' en linea " + std::to_string(peek().line));
            }
            expect(TokenKind::FatArrow, "'=>' despues de parametros de 'fun'");
            TermPtr body = parseExpr();
            for (size_t i = binders.size(); i > 0; --i) {
                popLocal();
                body = Term::mkLam(binders[i - 1].first, binders[i - 1].second, body);
            }
            return body;
        }

        if (peek().kind == TokenKind::KwForall) {
            size_t kwLine = consume().line; // 'forall'
            auto binders = parseBinderList();
            if (binders.empty()) {
                throw TypeError("Se esperaba parametro tipado (x : T) despues de 'forall' en linea " + std::to_string(kwLine));
            }
            if (peek().kind == TokenKind::Comma) consume();
            TermPtr body = parseExpr();
            for (size_t i = binders.size(); i > 0; --i) {
                popLocal();
                body = Term::mkPi(binders[i - 1].first, binders[i - 1].second, body);
            }
            return body;
        }

        if (peek().kind == TokenKind::KwLet) {
            consume(); // 'let'
            std::string varName = expect(TokenKind::Ident, "nombre de variable en 'let'").text;
            expect(TokenKind::Colon, "':' en 'let'");
            TermPtr varType = parseExpr();
            expect(TokenKind::Assign, "':=' en 'let'");
            TermPtr varVal = parseExpr();
            expect(TokenKind::KwIn, "'in' en 'let'");
            pushLocal(varName, varType, varVal);
            TermPtr body = parseExpr();
            popLocal();
            return Term::mkLet(varName, varType, varVal, body);
        }

        if (isTypedBinderAhead()) {
            size_t savedPos = pos_;
            auto binders = parseBinderList();
            if (peek().kind == TokenKind::Arrow) {
                consume(); // '->'
                TermPtr body = parseExpr();
                for (size_t i = binders.size(); i > 0; --i) {
                    popLocal();
                    body = Term::mkPi(binders[i - 1].first, binders[i - 1].second, body);
                }
                return body;
            }
            for (size_t i = 0; i < binders.size(); ++i) popLocal();
            pos_ = savedPos;
        }

        return parseArrowExpr();
    }

    TermPtr parseArrowExpr() {
        TermPtr lhs = parseEqExpr();
        if (peek().kind == TokenKind::Arrow) {
            consume(); // '->'
            pushLocal("_", lhs);
            TermPtr rhs = parseExpr();
            popLocal();
            return Term::mkPi("_", lhs, rhs);
        }
        return lhs;
    }

    TermPtr parseEqExpr() {
        TermPtr lhs = parseAddExpr();
        if (peek().kind == TokenKind::Equal) {
            consume(); // '='
            TermPtr rhs = parseAddExpr();
            TermPtr eqType = LeanKernel::inferType(env_, elabCtx_, lhs);
            return Term::mkApps(Term::mkConst("Eq"), {eqType, lhs, rhs});
        }
        return lhs;
    }

    TermPtr parseAddExpr() {
        TermPtr lhs = parseMulExpr();
        while (peek().kind == TokenKind::Plus) {
            consume(); // '+'
            TermPtr rhs = parseMulExpr();
            lhs = Term::mkApps(Term::mkConst("Nat.add"), {lhs, rhs});
        }
        return lhs;
    }

    TermPtr parseMulExpr() {
        TermPtr lhs = parseAppExpr();
        while (peek().kind == TokenKind::Star) {
            consume(); // '*'
            TermPtr rhs = parseAppExpr();
            lhs = Term::mkApps(Term::mkConst("Nat.mul"), {lhs, rhs});
        }
        return lhs;
    }

    bool isAtomStart(TokenKind k) const {
        return k == TokenKind::Ident || k == TokenKind::Number ||
               k == TokenKind::UInt64Number ||
               k == TokenKind::KwProp || k == TokenKind::KwType ||
               k == TokenKind::LParen;
    }

    TermPtr parseAppExpr() {
        TermPtr fn = parseAtom();
        while (isAtomStart(peek().kind) && !isTypedBinderAhead()) {
            TermPtr arg = parseAtom();
            fn = Term::mkApp(fn, arg);
        }
        return fn;
    }

    TermPtr parseAtom() {
        const Token& tok = peek();
        if (tok.kind == TokenKind::KwProp) {
            consume();
            return Term::mkProp();
        }
        if (tok.kind == TokenKind::KwType) {
            consume();
            uint32_t u = 0;
            if (peek().kind == TokenKind::Number) {
                u = consume().numVal;
            }
            if (u >= MAX_UNIVERSE_LEVEL - 1) {
                throw TypeError("Nivel de universo Type excede MAX_UNIVERSE_LEVEL");
            }
            return Term::mkType(u + 1);
        }
        if (tok.kind == TokenKind::Number) {
            uint32_t n = consume().numVal;
            return LeanKernel::mkNatLiteral(n);
        }
        if (tok.kind == TokenKind::UInt64Number) {
            uint64_t v = consume().u64Val;
            return Term::mkUInt64(v);
        }
        if (tok.kind == TokenKind::Ident) {
            std::string name = consume().text;
            return resolveIdent(name);
        }
        if (tok.kind == TokenKind::LParen) {
            consume(); // '('
            TermPtr inside = parseExpr();
            expect(TokenKind::RParen, "')'");
            return inside;
        }
        throw TypeError("Expresion inesperada en linea " + std::to_string(tok.line) + ": '" + tok.text + "'");
    }

    TermPtr elaborateProofTerm(const TermPtr& rawProof, const TermPtr& expectedGoal) {
        if (rawProof && rawProof->kind == TermKind::Const && rawProof->name == "rfl") {
            TermPtr normGoal = LeanKernel::whnf(env_, elabCtx_, expectedGoal);
            std::vector<TermPtr> eqArgs;
            TermPtr head = LeanKernel::unpackSpine(normGoal, eqArgs);
            if (head && head->kind == TermKind::Const && head->name == "Eq" && eqArgs.size() == 3) {
                return Term::mkApps(Term::mkConst("Eq.refl"), {eqArgs[0], eqArgs[1]});
            }
        }
        return rawProof;
    }

    // By default (`allowAxioms = false`), `axiom`, `constant`, and `variable` are forbidden
    // so an untrusted .lean file / RLVR agent cannot axiomatize `False` or unproven hypotheses.
    ParseStats parseModule(bool verbose = true, bool allowAxioms = false) {
        auto startTime = std::chrono::steady_clock::now();
        ParseStats stats;
        while (peek().kind != TokenKind::Eof) {
            auto now = std::chrono::steady_clock::now();
            auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
            if (elapsedMs > static_cast<int64_t>(DEFAULT_WATCHDOG_TIMEOUT_MS)) {
                throw FuelExhaustedError("Limite de tiempo de silicio excedido (watchdog timeout: > " +
                                         std::to_string(DEFAULT_WATCHDOG_TIMEOUT_MS) + " ms)");
            }
            const Token& tok = peek();

            if (tok.kind == TokenKind::KwNamespace) {
                consume();
                std::string ns = expect(TokenKind::Ident, "nombre de namespace").text;
                namespaceStack_.push_back(ns);
                if (verbose) stats.logs.push_back("[NAMESPACE] Enter " + ns);
                continue;
            }

            if (tok.kind == TokenKind::KwEnd) {
                size_t errLine = tok.line;
                consume();
                std::string ns = expect(TokenKind::Ident, "nombre de namespace en 'end'").text;
                if (namespaceStack_.empty() || namespaceStack_.back() != ns) {
                    throw TypeError("Error de ambito namespace (linea " + std::to_string(errLine) +
                                    "): 'end " + ns + "' no coincide con el namespace activo" +
                                    (namespaceStack_.empty() ? " (ninguno abierto)" : (" '" + namespaceStack_.back() + "'")));
                }
                namespaceStack_.pop_back();
                if (verbose) stats.logs.push_back("[NAMESPACE] End " + ns);
                continue;
            }

            if (tok.kind == TokenKind::KwVariable) {
                if (!allowAxioms || env_.areAxiomsSealed()) {
                    throw TypeError("Modo Verificador/RLVR (linea " + std::to_string(tok.line) +
                                    "): prohibido declarar 'variable' global fuera del preludio; declare parametros explicitos en cada 'def'/'theorem'");
                }
                size_t kwLine = consume().line;
                if (!isTypedBinderAhead()) {
                    throw TypeError("Se esperaba parametro tipado (x : T) despues de 'variable' en linea " + std::to_string(kwLine));
                }
                while (isTypedBinderAhead()) {
                    consume(); // '('
                    std::vector<std::string> names;
                    while (peek().kind == TokenKind::Ident) {
                        names.push_back(consume().text);
                    }
                    expect(TokenKind::Colon, "':' en variable");
                    TermPtr varType = parseExpr();
                    expect(TokenKind::RParen, "')' en variable");
                    for (const auto& nm : names) {
                        env_.addAxiom(qualifyName(nm), varType);
                        stats.axiomsAdded++;
                    }
                }
                continue;
            }

            if (tok.kind == TokenKind::KwAxiom) {
                if (!allowAxioms || env_.areAxiomsSealed()) {
                    throw TypeError("Modo Verificador/RLVR (linea " + std::to_string(tok.line) +
                                    "): prohibido declarar '" + tok.text + "' fuera del preludio (solo 'def' y 'theorem' permitidos)");
                }
                consume();
                std::string rawName = expect(TokenKind::Ident, "nombre de axioma").text;
                std::string fullName = qualifyName(rawName);
                auto binders = parseBinderList();
                expect(TokenKind::Colon, "':' en axioma");
                TermPtr axType = parseExpr();
                for (size_t i = binders.size(); i > 0; --i) {
                    popLocal();
                    axType = Term::mkPi(binders[i - 1].first, binders[i - 1].second, axType);
                }
                env_.addAxiom(fullName, axType);
                stats.axiomsAdded++;
                if (verbose) {
                    stats.logs.push_back("[AXIOM] " + fullName + " : " + LeanKernel::toString(axType));
                }
                continue;
            }

            if (tok.kind == TokenKind::KwExample) {
                consume(); // 'example'
                auto binders = parseBinderList();
                expect(TokenKind::Colon, "':' en example");
                TermPtr retType = parseExpr();
                expect(TokenKind::Assign, "':=' en example");
                TermPtr rawBody = parseExpr();
                TermPtr body = elaborateProofTerm(rawBody, retType);

                for (size_t i = binders.size(); i > 0; --i) {
                    popLocal();
                    retType = Term::mkPi(binders[i - 1].first, binders[i - 1].second, retType);
                    body = Term::mkLam(binders[i - 1].first, binders[i - 1].second, body);
                }

                // Verify anonymous example in the kernel without polluting named theorem table
                if (hasLooseBVar(retType, 0) || hasLooseBVar(body, 0)) {
                    throw TypeError("Example contiene variables de Bruijn libres");
                }
                Context emptyCtx;
                TermPtr sortType = LeanKernel::whnf(env_, emptyCtx, LeanKernel::inferType(env_, emptyCtx, retType));
                if (!sortType || sortType->kind != TermKind::Sort) {
                    throw TypeError("El tipo de 'example' debe habitar un universo Sort");
                }
                LeanKernel::checkType(env_, emptyCtx, body, retType);
                stats.examplesVerified++;
                if (verbose) {
                    stats.logs.push_back("[EXAMPLE VERIFIED] : " + LeanKernel::toString(retType));
                }
                continue;
            }

            if (tok.kind == TokenKind::KwDef || tok.kind == TokenKind::KwTheorem) {
                bool isThm = (tok.kind == TokenKind::KwTheorem);
                std::string kwText = consume().text;
                std::string rawName = expect(TokenKind::Ident, "nombre de " + kwText).text;
                std::string fullName = qualifyName(rawName);

                auto binders = parseBinderList();
                expect(TokenKind::Colon, "':' en " + kwText + " " + fullName);
                TermPtr retType = parseExpr();
                expect(TokenKind::Assign, "':=' en " + kwText + " " + fullName);
                TermPtr rawBody = parseExpr();
                TermPtr body = elaborateProofTerm(rawBody, retType);

                for (size_t i = binders.size(); i > 0; --i) {
                    popLocal();
                    retType = Term::mkPi(binders[i - 1].first, binders[i - 1].second, retType);
                    body = Term::mkLam(binders[i - 1].first, binders[i - 1].second, body);
                }

                if (isThm) {
                    env_.addTheorem(fullName, retType, body);
                    stats.theoremsVerified++;
                    if (verbose) {
                        stats.logs.push_back("[THEOREM Q.E.D.] " + fullName + " : " + LeanKernel::toString(retType));
                    }
                } else {
                    env_.addDef(fullName, retType, body);
                    stats.defsVerified++;
                    if (verbose) {
                        stats.logs.push_back("[DEF VERIFIED] " + fullName + " : " + LeanKernel::toString(retType));
                    }
                }
                continue;
            }

            if (tok.kind == TokenKind::HashCheck) {
                consume();
                TermPtr expr = parseExpr();
                Context emptyCtx;
                TermPtr inferred = LeanKernel::inferType(env_, emptyCtx, expr);
                stats.commandsExecuted++;
                stats.logs.push_back("[#check] " + LeanKernel::toString(expr) + " : " + LeanKernel::toString(inferred));
                continue;
            }

            if (tok.kind == TokenKind::HashReduce) {
                consume();
                TermPtr expr = parseExpr();
                Context emptyCtx;
                LeanKernel::inferType(env_, emptyCtx, expr);
                TermPtr norm = LeanKernel::normalize(env_, expr);
                stats.commandsExecuted++;
                stats.logs.push_back("[#reduce] " + LeanKernel::toString(expr) + " ==> " + LeanKernel::toString(norm));
                continue;
            }

            if (tok.kind == TokenKind::HashPrint) {
                consume();
                std::string rawName = expect(TokenKind::Ident, "identificador en #print").text;
                std::string resolvedName = resolveGlobalName(rawName);
                const auto* d = env_.find(resolvedName);
                if (!d) throw TypeError("#print: constante desconocida '" + rawName + "'");
                stats.commandsExecuted++;
                std::string info = "[#print] " + d->name + " : " + LeanKernel::toString(d->type);
                if (d->value) info += " := " + LeanKernel::toString(d->value);
                stats.logs.push_back(info);
                continue;
            }

            throw TypeError("Token inesperado a nivel de modulo (linea " +
                            std::to_string(tok.line) + "): '" + tok.text + "'");
        }
        if (!namespaceStack_.empty()) {
            throw TypeError("Error de ambito namespace: falta 'end " + namespaceStack_.back() + "' al final del modulo");
        }
        return stats;
    }

    // Parses a standalone closed proposition expression against `env` (used to build the trusted RLVR target goal).
    // Strictly requires that the inferred universe normalizes to `Sort(0)` (`Prop`), rejecting data types (`Nat`)
    // and higher universes (`Prop`, `Type 0`).
    static TermPtr parseClosedProposition(Environment& env, const std::string& propSource) {
        auto tokens = LeanLexer::tokenize(propSource);
        LeanParser parser(std::move(tokens), env);
        TermPtr expr = parser.parseExpr();
        parser.expect(TokenKind::Eof, "fin de proposicion objetivo");
        if (hasLooseBVar(expr, 0)) {
            throw TypeError("La proposicion objetivo contiene variables de Bruijn libres");
        }
        Context emptyCtx;
        TermPtr sortType = LeanKernel::whnf(env, emptyCtx, LeanKernel::inferType(env, emptyCtx, expr));
        if (!sortType || sortType->kind != TermKind::Sort || sortType->level != 0) {
            throw TypeError("La proposicion objetivo debe habitar estrictamente en Prop (Sort 0), pero se infirio: " +
                            LeanKernel::toString(sortType));
        }
        return expr;
    }

    // Default `allowAxioms = false`: strictly rejects `axiom`, `constant`, and `variable` in .lean files
    static ParseStats verifyLeanSource(Environment& env, const std::string& leanSource, bool verbose = true, bool allowAxioms = false) {
        if (leanSource.size() > MAX_SOURCE_BYTES) {
            throw TypeError("El codigo fuente excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        auto tokens = LeanLexer::tokenize(leanSource);
        LeanParser parser(std::move(tokens), env);
        return parser.parseModule(verbose, allowAxioms);
    }

    // Strict RLVR Reward Witness Oracle:
    // 1. Enforces MAX_SOURCE_BYTES and watchdog execution limits.
    // 2. Executes on an OS-level dedicated thread with 8 MB stack (DEFAULT_ORACLE_STACK_SIZE)
    //    guaranteeing deterministic stack headroom without relying on 1 MB process defaults.
    // 3. Parses `expectedPropositionSrc` in an isolated, sealed prelude environment (`goalEnv`)
    //    so the expected goal statement cannot reference or be spoofed by agent-defined constants.
    // 4. Normalizes and elaborates the canonical goal AST string, generating its FIPS PUB 180-4 SHA-256 hash.
    // 5. Runs `verifyLeanSource` on `candidateLeanSrc` in an isolated, sealed prelude environment (`candidateEnv`)
    //    with `allowAxioms = false`.
    // 6. Requires that `targetTheoremName` exists in `candidateEnv` as a named `Theorem`
    //    (`d->isTheorem && !d->isAxiom && d->value != nullptr`; `def` and `example` are rejected).
    // 7. Verifies `isDefEq(candidateEnv, emptyCtx, d->type, expectedProp)` AND
    //    `checkType(candidateEnv, emptyCtx, d->value, expectedProp)`.
    static RLVRVerificationResult verifyRLVRTarget(
        const std::string& candidateLeanSrc,
        const std::string& targetTheoremName,
        const std::string& expectedPropositionSrc,
        bool verbose = false,
        bool useDedicatedStack = true) {

        if (candidateLeanSrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Archivo candidato excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        if (expectedPropositionSrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Proposicion objetivo excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        if (targetTheoremName.empty()) {
            throw TypeError("Oraculo RLVR: el nombre del teorema objetivo no puede ser vacio");
        }

        RLVRVerificationResult result;

        auto executeVerification = [&]() {
            auto t0 = std::chrono::high_resolution_clock::now();

            Environment goalEnv;
            goalEnv.loadStandardPrelude(true);
            TermPtr expectedProp = parseClosedProposition(goalEnv, expectedPropositionSrc);
            std::string elabGoalStr = LeanKernel::toString(expectedProp);

            Security::Sha256 hasher;
            hasher.update(reinterpret_cast<const uint8_t*>(elabGoalStr.data()), elabGoalStr.size());
            std::string goalHash = hasher.finalize();

            Environment candidateEnv;
            candidateEnv.loadStandardPrelude(true);
            ParseStats stats = verifyLeanSource(candidateEnv, candidateLeanSrc, verbose, false);

            const Declaration* d = candidateEnv.find(targetTheoremName);
            if (!d) {
                throw TypeError("Oraculo RLVR: el archivo candidato no declaro el teorema objetivo '" +
                                targetTheoremName + "'");
            }
            if (!d->isTheorem || d->isAxiom || !d->value) {
                throw TypeError("Oraculo RLVR: '" + targetTheoremName +
                                "' debe ser un 'theorem' con prueba constructiva (no se acepta 'def', 'axiom' ni 'example')");
            }

            Context emptyCtx;
            if (!LeanKernel::isDefEq(candidateEnv, emptyCtx, d->type, expectedProp)) {
                throw TypeError("Oraculo RLVR: el tipo del teorema '" + targetTheoremName + "' [" +
                                LeanKernel::toString(d->type) + "] no coincide con la proposicion objetivo [" +
                                elabGoalStr + "]");
            }
            LeanKernel::checkType(candidateEnv, emptyCtx, d->value, expectedProp);

            auto t1 = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

            result.verified = true;
            result.theoremName = targetTheoremName;
            result.rawGoalProp = expectedPropositionSrc;
            result.elaboratedGoalProp = elabGoalStr;
            result.elaboratedGoalHash = goalHash;
            result.expectedPropTerm = expectedProp;
            result.stats = stats;
            result.theoremsVerified = stats.theoremsVerified;
            result.defsVerified = stats.defsVerified;
            result.axiomsAdded = stats.axiomsAdded;
            result.examplesVerified = stats.examplesVerified;
            result.commandsExecuted = stats.commandsExecuted;
            result.logs = stats.logs;
            result.elapsedMs = ms;
            result.globalStepsUsed = candidateEnv.getGlobalStepsConsumed();
        };

        if (useDedicatedStack) {
            runWithDedicatedStack(DEFAULT_ORACLE_STACK_SIZE, executeVerification);
        } else {
            executeVerification();
        }

        return result;
    }

    // Incremental Cumulative-Library RLVR Witness Oracle (RVFL v2.14):
    // Type-checks `verifiedLibrarySrc` in a sealed prelude (`allowAxioms = false`,
    // forbidding any axioms inside the accumulated library), parses `expectedPropositionSrc`
    // against that verified environment, clones it to `candidateEnv`, and checks that
    // `candidateLeanSrc` constructs a named theorem matching `targetTheoremName` with 0 axioms.
    static RLVRVerificationResult verifyRLVRTargetWithLibrary(
        const std::string& verifiedLibrarySrc,
        const std::string& candidateLeanSrc,
        const std::string& targetTheoremName,
        const std::string& expectedPropositionSrc,
        bool verbose = false,
        bool useDedicatedStack = true) {

        if (verifiedLibrarySrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Biblioteca verificada excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        if (candidateLeanSrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Archivo candidato excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        if (expectedPropositionSrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Proposicion objetivo excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        if (targetTheoremName.empty()) {
            throw TypeError("Oraculo RLVR: el nombre del teorema objetivo no puede ser vacio");
        }

        RLVRVerificationResult result;

        auto executeVerification = [&]() {
            auto t0 = std::chrono::high_resolution_clock::now();

            Environment goalEnv;
            goalEnv.loadStandardPrelude(true);
            ParseStats libStats;
            if (!verifiedLibrarySrc.empty()) {
                libStats = verifyLeanSource(goalEnv, verifiedLibrarySrc, false, false);
            }
            TermPtr expectedProp = parseClosedProposition(goalEnv, expectedPropositionSrc);
            std::string elabGoalStr = LeanKernel::toString(expectedProp);

            Security::Sha256 hasher;
            hasher.update(reinterpret_cast<const uint8_t*>(elabGoalStr.data()), elabGoalStr.size());
            std::string goalHash = hasher.finalize();

            Environment candidateEnv = goalEnv;
            candidateEnv.resetGlobalSteps();
            ParseStats stats = verifyLeanSource(candidateEnv, candidateLeanSrc, verbose, false);

            const Declaration* d = candidateEnv.find(targetTheoremName);
            if (!d) {
                throw TypeError("Oraculo RLVR Incremental: el archivo candidato no declaro el teorema objetivo '" +
                                targetTheoremName + "'");
            }
            if (!d->isTheorem || d->isAxiom || !d->value) {
                throw TypeError("Oraculo RLVR Incremental: '" + targetTheoremName +
                                "' debe ser un 'theorem' con prueba constructiva");
            }

            Context emptyCtx;
            if (!LeanKernel::isDefEq(candidateEnv, emptyCtx, d->type, expectedProp)) {
                throw TypeError("Oraculo RLVR Incremental: el tipo del teorema '" + targetTheoremName + "' [" +
                                LeanKernel::toString(d->type) + "] no coincide con la proposicion objetivo [" +
                                elabGoalStr + "]");
            }
            LeanKernel::checkType(candidateEnv, emptyCtx, d->value, expectedProp);

            auto t1 = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

            result.verified = true;
            result.theoremName = targetTheoremName;
            result.rawGoalProp = expectedPropositionSrc;
            result.elaboratedGoalProp = elabGoalStr;
            result.elaboratedGoalHash = goalHash;
            result.expectedPropTerm = expectedProp;
            result.stats = stats;
            result.theoremsVerified = libStats.theoremsVerified + stats.theoremsVerified;
            result.defsVerified = libStats.defsVerified + stats.defsVerified;
            result.axiomsAdded = libStats.axiomsAdded + stats.axiomsAdded;
            result.examplesVerified = stats.examplesVerified;
            result.commandsExecuted = stats.commandsExecuted;
            result.logs = stats.logs;
            result.elapsedMs = ms;
            result.globalStepsUsed = candidateEnv.getGlobalStepsConsumed();
        };

        if (useDedicatedStack) {
            runWithDedicatedStack(DEFAULT_ORACLE_STACK_SIZE, executeVerification);
        } else {
            executeVerification();
        }

        return result;
    }

    static Environment buildVerifiedLibraryEnv(
        const std::string& verifiedLibrarySrc,
        ParseStats* outLibStats = nullptr,
        bool useDedicatedStack = true) {

        if (verifiedLibrarySrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Biblioteca verificada excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        Environment baseEnv;
        auto execBuild = [&]() {
            baseEnv.loadStandardPrelude(true);
            ParseStats libStats;
            if (!verifiedLibrarySrc.empty()) {
                libStats = verifyLeanSource(baseEnv, verifiedLibrarySrc, false, false);
            }
            if (outLibStats) *outLibStats = libStats;
        };
        if (useDedicatedStack) {
            runWithDedicatedStack(DEFAULT_ORACLE_STACK_SIZE, execBuild);
        } else {
            execBuild();
        }
        return baseEnv;
    }

    static RLVRVerificationResult verifyRLVRTargetAgainstEnv(
        const Environment& verifiedBaseEnv,
        const ParseStats& libStats,
        const std::string& candidateLeanSrc,
        const std::string& targetTheoremName,
        const std::string& expectedPropositionSrc,
        Environment* outUpdatedEnv = nullptr,
        bool verbose = false,
        bool useDedicatedStack = true) {

        if (candidateLeanSrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Archivo candidato excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        if (expectedPropositionSrc.size() > MAX_SOURCE_BYTES) {
            throw TypeError("Proposicion objetivo excede MAX_SOURCE_BYTES (" + std::to_string(MAX_SOURCE_BYTES) + " bytes)");
        }
        if (targetTheoremName.empty()) {
            throw TypeError("Oraculo RLVR: el nombre del teorema objetivo no puede ser vacio");
        }

        RLVRVerificationResult result;
        auto executeVerification = [&]() {
            auto t0 = std::chrono::high_resolution_clock::now();

            Environment goalEnv = verifiedBaseEnv;
            TermPtr expectedProp = parseClosedProposition(goalEnv, expectedPropositionSrc);
            std::string elabGoalStr = LeanKernel::toString(expectedProp);

            Security::Sha256 hasher;
            hasher.update(reinterpret_cast<const uint8_t*>(elabGoalStr.data()), elabGoalStr.size());
            std::string goalHash = hasher.finalize();

            Environment candidateEnv = verifiedBaseEnv;
            candidateEnv.resetGlobalSteps();
            ParseStats stats = verifyLeanSource(candidateEnv, candidateLeanSrc, verbose, false);

            const Declaration* d = candidateEnv.find(targetTheoremName);
            if (!d) {
                throw TypeError("Oraculo RLVR Incremental: el archivo candidato no declaro el teorema objetivo '" +
                                targetTheoremName + "'");
            }
            if (!d->isTheorem || d->isAxiom || !d->value) {
                throw TypeError("Oraculo RLVR Incremental: '" + targetTheoremName +
                                "' debe ser un 'theorem' con prueba constructiva");
            }

            Context emptyCtx;
            if (!LeanKernel::isDefEq(candidateEnv, emptyCtx, d->type, expectedProp)) {
                throw TypeError("Oraculo RLVR Incremental: el tipo del teorema '" + targetTheoremName + "' [" +
                                LeanKernel::toString(d->type) + "] no coincide con la proposicion objetivo [" +
                                elabGoalStr + "]");
            }
            LeanKernel::checkType(candidateEnv, emptyCtx, d->value, expectedProp);

            if (outUpdatedEnv) {
                *outUpdatedEnv = candidateEnv;
            }

            auto t1 = std::chrono::high_resolution_clock::now();
            double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

            result.verified = true;
            result.theoremName = targetTheoremName;
            result.rawGoalProp = expectedPropositionSrc;
            result.elaboratedGoalProp = elabGoalStr;
            result.elaboratedGoalHash = goalHash;
            result.expectedPropTerm = expectedProp;
            result.stats = stats;
            result.theoremsVerified = libStats.theoremsVerified + stats.theoremsVerified;
            result.defsVerified = libStats.defsVerified + stats.defsVerified;
            result.axiomsAdded = libStats.axiomsAdded + stats.axiomsAdded;
            result.examplesVerified = stats.examplesVerified;
            result.commandsExecuted = stats.commandsExecuted;
            result.logs = stats.logs;
            result.elapsedMs = ms;
            result.globalStepsUsed = candidateEnv.getGlobalStepsConsumed();
        };

        if (useDedicatedStack) {
            runWithDedicatedStack(DEFAULT_ORACLE_STACK_SIZE, executeVerification);
        } else {
            executeVerification();
        }
        return result;
    }
};

} // namespace Raven::Core::Lean
