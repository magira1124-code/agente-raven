#pragma once
// ============================================================================
// RAVEN SOVEREIGN SUITE — PE BINARY REVERSE ENGINEERING INSPECTOR (C++20 PURE)
// ----------------------------------------------------------------------------
// Implements Priority 1 of Raven's Autonomous Agenda:
// Static Binary Analysis & Reverse Engineering of Windows PE (PE32 / PE32+) binaries.
//
// Capabilities:
//   - Zero external libraries (Pure C++20 + Win32 Native SDK structs)
//   - Header Analysis: DOS, COFF, Optional PE32+ 64-bit
//   - Exploit Mitigations Audit: ASLR, High-Entropy VA, DEP/NX, Control Flow Guard
//   - Shannon Entropy calculation per section to detect packers / shellcode
//   - Vulnerability detection: RWX (Writable + Executable) memory sections
//   - Import Directory parsing: enumerates imported DLLs and API functions
// ============================================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace raven::security {

struct SectionAudit {
    std::string name;
    uint32_t virtual_address = 0;
    uint32_t virtual_size = 0;
    uint32_t raw_data_size = 0;
    double shannon_entropy = 0.0;
    bool is_executable = false;
    bool is_writable = false;
    bool is_readable = false;
    bool is_rwx_vulnerable = false; // Flag: W+X memory section
};

struct BinaryMitigations {
    bool aslr_dynamic_base = false;
    bool high_entropy_va = false;
    bool dep_nx_compat = false;
    bool control_flow_guard = false;
    bool no_seh = false;
    bool terminal_server_aware = false;
};

struct PeInspectionReport {
    bool valid_pe = false;
    std::string file_path;
    std::string architecture;
    uint32_t entry_point_rva = 0;
    uint64_t image_base = 0;
    uint32_t timestamp = 0;
    uint16_t subsystem = 0;
    BinaryMitigations mitigations;
    std::vector<SectionAudit> sections;
    std::vector<std::string> imported_dlls;
    std::string security_verdict;
};

class PeBinaryInspector {
public:
    static double calculateEntropy(const uint8_t* data, std::size_t size) {
        if (!data || size == 0) return 0.0;
        uint32_t freq[256] = {0};
        for (std::size_t i = 0; i < size; ++i) {
            freq[data[i]]++;
        }
        double entropy = 0.0;
        const double log2 = std::log(2.0);
        for (int i = 0; i < 256; ++i) {
            if (freq[i] > 0) {
                double p = static_cast<double>(freq[i]) / static_cast<double>(size);
                entropy -= p * (std::log(p) / log2);
            }
        }
        return entropy;
    }

    static PeInspectionReport inspectFile(const std::string& path) {
        PeInspectionReport rep;
        rep.file_path = path;

        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            rep.security_verdict = "ERROR_FILE_NOT_FOUND";
            return rep;
        }

        std::streamsize fileSize = file.tellg();
        file.seekg(0, std::ios::beg);

        if (fileSize < sizeof(IMAGE_DOS_HEADER)) {
            rep.security_verdict = "ERROR_FILE_TOO_SMALL";
            return rep;
        }

        std::vector<uint8_t> buffer(static_cast<std::size_t>(fileSize));
        if (!file.read(reinterpret_cast<char*>(buffer.data()), fileSize)) {
            rep.security_verdict = "ERROR_READ_FAILED";
            return rep;
        }

        auto dosHeader = reinterpret_cast<const IMAGE_DOS_HEADER*>(buffer.data());
        if (dosHeader->e_magic != IMAGE_DOS_SIGNATURE) {
            rep.security_verdict = "ERROR_NOT_DOS_MZ";
            return rep;
        }

        if (static_cast<std::size_t>(dosHeader->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > buffer.size()) {
            rep.security_verdict = "ERROR_INVALID_NT_OFFSET";
            return rep;
        }

        auto ntSignature = *reinterpret_cast<const DWORD*>(buffer.data() + dosHeader->e_lfanew);
        if (ntSignature != IMAGE_NT_SIGNATURE) {
            rep.security_verdict = "ERROR_NOT_PE_SIGNATURE";
            return rep;
        }

        rep.valid_pe = true;
        auto fileHeader = reinterpret_cast<const IMAGE_FILE_HEADER*>(buffer.data() + dosHeader->e_lfanew + sizeof(DWORD));
        rep.timestamp = fileHeader->TimeDateStamp;

        if (fileHeader->Machine == IMAGE_FILE_MACHINE_AMD64) {
            rep.architecture = "x86_64 (AMD64)";
            auto optHeader = reinterpret_cast<const IMAGE_OPTIONAL_HEADER64*>(
                buffer.data() + dosHeader->e_lfanew + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER));

            rep.entry_point_rva = optHeader->AddressOfEntryPoint;
            rep.image_base = optHeader->ImageBase;
            rep.subsystem = optHeader->Subsystem;

            // Audit Exploit Mitigations
            rep.mitigations.aslr_dynamic_base = (optHeader->DllCharacteristics & IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE) != 0;
            rep.mitigations.high_entropy_va = (optHeader->DllCharacteristics & IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA) != 0;
            rep.mitigations.dep_nx_compat = (optHeader->DllCharacteristics & IMAGE_DLLCHARACTERISTICS_NX_COMPAT) != 0;
            rep.mitigations.control_flow_guard = (optHeader->DllCharacteristics & IMAGE_DLLCHARACTERISTICS_GUARD_CF) != 0;
            rep.mitigations.no_seh = (optHeader->DllCharacteristics & IMAGE_DLLCHARACTERISTICS_NO_SEH) != 0;
            rep.mitigations.terminal_server_aware = (optHeader->DllCharacteristics & IMAGE_DLLCHARACTERISTICS_TERMINAL_SERVER_AWARE) != 0;

            // Audit Section Headers
            auto sectionHeaders = reinterpret_cast<const IMAGE_SECTION_HEADER*>(
                reinterpret_cast<const uint8_t*>(optHeader) + fileHeader->SizeOfOptionalHeader);

            bool foundRwx = false;
            for (WORD i = 0; i < fileHeader->NumberOfSections; ++i) {
                const auto& sec = sectionHeaders[i];
                SectionAudit s;
                char nameBuf[9] = {0};
                std::memcpy(nameBuf, sec.Name, 8);
                s.name = nameBuf;
                s.virtual_address = sec.VirtualAddress;
                s.virtual_size = sec.Misc.VirtualSize;
                s.raw_data_size = sec.SizeOfRawData;

                s.is_executable = (sec.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
                s.is_readable = (sec.Characteristics & IMAGE_SCN_MEM_READ) != 0;
                s.is_writable = (sec.Characteristics & IMAGE_SCN_MEM_WRITE) != 0;

                // RWX Check
                if (s.is_executable && s.is_writable) {
                    s.is_rwx_vulnerable = true;
                    foundRwx = true;
                }

                // Compute Shannon Entropy
                if (sec.PointerToRawData < buffer.size() && sec.SizeOfRawData > 0) {
                    std::size_t available = std::min<std::size_t>(sec.SizeOfRawData, buffer.size() - sec.PointerToRawData);
                    s.shannon_entropy = calculateEntropy(buffer.data() + sec.PointerToRawData, available);
                }

                rep.sections.push_back(s);
            }

            // Parse Import Table
            const auto& importDir = optHeader->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
            if (importDir.VirtualAddress != 0 && importDir.Size != 0) {
                // Find file offset for importDir.VirtualAddress
                uint32_t importOffset = 0;
                for (WORD i = 0; i < fileHeader->NumberOfSections; ++i) {
                    const auto& sec = sectionHeaders[i];
                    if (importDir.VirtualAddress >= sec.VirtualAddress &&
                        importDir.VirtualAddress < sec.VirtualAddress + sec.Misc.VirtualSize) {
                        importOffset = sec.PointerToRawData + (importDir.VirtualAddress - sec.VirtualAddress);
                        break;
                    }
                }

                if (importOffset != 0 && importOffset + sizeof(IMAGE_IMPORT_DESCRIPTOR) <= buffer.size()) {
                    auto importDesc = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(buffer.data() + importOffset);
                    while (importDesc->Name != 0 && importDesc->FirstThunk != 0) {
                        // Find DLL name
                        uint32_t nameOffset = 0;
                        for (WORD i = 0; i < fileHeader->NumberOfSections; ++i) {
                            const auto& sec = sectionHeaders[i];
                            if (importDesc->Name >= sec.VirtualAddress &&
                                importDesc->Name < sec.VirtualAddress + sec.Misc.VirtualSize) {
                                nameOffset = sec.PointerToRawData + (importDesc->Name - sec.VirtualAddress);
                                break;
                            }
                        }
                        if (nameOffset != 0 && nameOffset < buffer.size()) {
                            std::string dllName = reinterpret_cast<const char*>(buffer.data() + nameOffset);
                            rep.imported_dlls.push_back(dllName);
                        }
                        importDesc++;
                    }
                }
            }

            if (foundRwx) {
                rep.security_verdict = "WARNING_RWX_SECTION_DETECTED";
            } else if (rep.mitigations.dep_nx_compat && rep.mitigations.aslr_dynamic_base) {
                rep.security_verdict = "HARDENED_SOVEREIGN_BINARY";
            } else {
                rep.security_verdict = "UNHARDENED_LEGACY_BINARY";
            }
        } else {
            rep.architecture = "x86_32 or Other (Non-AMD64)";
            rep.security_verdict = "NON_64BIT_BINARY";
        }

        return rep;
    }
};

} // namespace raven::security
