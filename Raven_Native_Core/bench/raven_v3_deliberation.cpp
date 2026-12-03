#include <windows.h>
#include <winhttp.h>
#include <iostream>
#include <fstream>
#include <string>
#include <chrono>

#pragma comment(lib, "winhttp.lib")

int main() {
    HINTERNET hSession = WinHttpOpen(L"RavenSovereignAuditV3/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return 1;
    WinHttpSetTimeouts(hSession, 5000, 5000, 120000, 120000);
    HINTERNET hConnect = WinHttpConnect(hSession, L"127.0.0.1", 1234, 0);
    if (!hConnect) return 1;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", L"/completion", NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!hRequest) return 1;

    std::string body = R"({
        "prompt": "<|im_start|>system\nEres RAVEN, nucleo soberano en C++20. Evalua el PDF v2.0 de Grok sobre las 6 Invariantes de $TUMI / Phygital y dicta las especificaciones matematicas para endurecer la Invariante 5 (caducidad TTL, un solo uso y recuperacion de boleta perdida) y la Invariante 6 (ventana de 48h para liberar los 3 personajes y fondo autofinanciado de $15 USD para el polo fisico de premio consuelo).<|im_end|>\n<|im_start|>user\nDicta el veredicto tecnico de Raven para el motor C++20 v3.0.<|im_end|>\n<|im_start|>assistant\n",
        "n_predict": 220,
        "temperature": 0.25,
        "repeat_penalty": 1.28,
        "repeat_last_n": 128,
        "stop": ["<|im_end|>"]
    })";

    std::wstring headers = L"Content-Type: application/json\r\n";
    auto t0 = std::chrono::high_resolution_clock::now();
    BOOL bResults = WinHttpSendRequest(hRequest, headers.c_str(), (DWORD)-1L, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0);
    if (bResults) bResults = WinHttpReceiveResponse(hRequest, NULL);

    std::string response;
    if (bResults) {
        DWORD dwSize = 0;
        do {
            WinHttpQueryDataAvailable(hRequest, &dwSize);
            if (!dwSize) break;
            std::string buf(dwSize, '\0');
            DWORD dwDownloaded = 0;
            WinHttpReadData(hRequest, &buf[0], dwSize, &dwDownloaded);
            response.append(buf, 0, dwDownloaded);
        } while (dwSize > 0);
    }
    auto t1 = std::chrono::high_resolution_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    std::ofstream out("./06_Data_Engine\\raven_v3_grok_pdf_verdict.json");
    out << response;
    out.close();

    std::cout << "[RAVEN TITAN SERVER 127.0.0.1:1234] Respuesta recibida en " << ms << " ms (" << response.size() << " bytes)\n";
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return 0;
}
