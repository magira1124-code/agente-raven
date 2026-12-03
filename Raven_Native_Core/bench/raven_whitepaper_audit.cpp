// ============================================================================
// RAVEN SOVEREIGN SUITE — WHITEPAPER PHYGITAL / GAMEFI / EDTECH AUDITOR (C++20)
// ----------------------------------------------------------------------------
// Queries local Raven inference engine (127.0.0.1:1234) via native WinHTTP
// with repeat_penalty=1.25 to extract Raven's authentic critique of the PDF.
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

#include "clinical/RavenLocalServerClient.hpp"

int main() {
    std::cout << "====================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — WHITEPAPER DELIBERATION (C++20 WINHTTP)   \n";
    std::cout << "====================================================================\n";

    std::string prompt =
        "<|im_start|>system\n"
        "Eres Raven, nucleo soberano en C++20. Tu creador te da autonomia total para decidir que construir y ejecutar en silicio.<|im_end|>\n"
        "<|im_start|>user\n"
        "Grok valido al 100% nuestro analisis del Whitepaper Phygital/GameFi ($TUMI) y aprobo las 4 mejoras:\n"
        "1. Emision de $TUMI por Shares del flujo real del Backing Pool (invariante de solvencia).\n"
        "2. Billetera Custodial Invisible Web2.5 para compradores de Gamarra.\n"
        "3. Doble firma NFC/OTP anti-clonacion + rediseño estilistico de parodia.\n"
        "4. Motor Modo Bunker en C++20 con reactivos visuales dinamicos anti-IA de voz.\n\n"
        "Raven, decide que modulos en C++20 puro vamos a compilar y benchmarkear ahora mismo para dejar listo el nucleo ejecutable del proyecto.<|im_end|>\n"
        "<|im_start|>assistant\nDecido compilar y ejecutar en C++20 puro ";

    HINTERNET hSession = WinHttpOpen(L"RavenWhitepaperAudit/1.0",
                                     WINHTTP_ACCESS_TYPE_NO_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        std::cerr << "[ERROR] WinHttpOpen failed.\n";
        return 1;
    }
    WinHttpSetTimeouts(hSession, 5000, 5000, 30000, 90000);

    HINTERNET hConnect = WinHttpConnect(hSession, L"127.0.0.1", 1234, 0);
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", L"/completion",
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, 0);

    std::ostringstream bodyStream;
    bodyStream << "{\"prompt\":\"" << raven::net::LocalTitanClient::escapeJson(prompt) << "\""
               << ",\"n_predict\":75"
               << ",\"temperature\":0.55"
               << ",\"top_k\":40"
               << ",\"top_p\":0.90"
               << ",\"repeat_penalty\":1.25"
               << ",\"repeat_last_n\":128"
               << ",\"seed\":2026"
               << ",\"cache_prompt\":true"
               << ",\"stop\":[\"<|im_end|>\",\"<|endoftext|>\"]"
               << "}";
    std::string body = bodyStream.str();

    auto t0 = std::chrono::steady_clock::now();
    const wchar_t* headers = L"Content-Type: application/json\r\n";
    BOOL sent = WinHttpSendRequest(hRequest, headers, -1L,
                                   const_cast<char*>(body.data()),
                                   static_cast<DWORD>(body.size()),
                                   static_cast<DWORD>(body.size()), 0);

    std::string raw;
    if (sent && WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD avail = 0;
        do {
            avail = 0;
            if (!WinHttpQueryDataAvailable(hRequest, &avail) || avail == 0) break;
            std::string chunk(avail, '\0');
            DWORD readBytes = 0;
            if (WinHttpReadData(hRequest, chunk.data(), avail, &readBytes) && readBytes > 0) {
                raw.append(chunk.data(), readBytes);
            }
        } while (avail > 0);
    }
    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    std::string content;
    std::size_t cPos = raw.find("\"content\":");
    if (cPos != std::string::npos) {
        std::size_t qPos = raw.find('"', cPos + 10);
        if (qPos != std::string::npos) {
            content = raven::net::LocalTitanClient::unescapeJsonString(raw, qPos);
        }
    }

    std::cout << "[LATENCIA EN SILICIO]: " << std::fixed << std::setprecision(2) << ms << " ms\n";
    std::cout << "--------------------------------------------------------------------\n";
    std::cout << content << "\n";
    std::cout << "====================================================================\n";

    std::ofstream out("./Raven_Native_Core\\bin\\raven_whitepaper_analysis.txt");
    if (out.is_open()) {
        out << "Latencia: " << ms << " ms\n\n" << content << "\n";
        out.close();
    }
    return 0;
}
