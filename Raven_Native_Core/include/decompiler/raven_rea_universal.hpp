#pragma once
// ============================================================================
// RAVEN REA UNIVERSAL — SOVEREIGN REVERSE ENGINEERING & BINARY ENGINE (C++17..C++26)
// Co-Diseñado con Raven Local v3.0 (Alpha 4242 & Beta 4243)
//
// Fork Soberano y Re-imaginación Integral de REA ("Reverse Engineer Anything"):
//   - Cero Dependencias Externas (Sin Node.js, sin Java/Ghidra pesado, sin Python).
//   - Ingesta Universal de Formatos Binarios:
//       1. Windows PE / PE32+ (.exe, .dll) -> Juegos PC, Minecraft Bedrock, etc.
//       2. Java JAR Container & Class Bytecode -> Minecraft Java Edition.
//       3. PlayStation PS-X EXE & MIPS R3000 Disassembly -> Crash Bandicoot (1/2/3).
//       4. Linux / Android ELF (.elf, .so) -> Motores Móviles / Servidores.
//   - Análisis de Entropía de Shannon (Detección de Empaquetadores / Cifrado).
//   - Extracción de Subsisemas Gráficos (DirectX 9..12, Vulkan, OpenGL, GTE).
//   - Generador de Blueprint Arquitectónico para Síntesis Soberana de Código C++20.
// ============================================================================

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include "raven_descom_rea.hpp"

namespace Raven::REA {

enum class BinaryFormatType {
    UNKNOWN = 0,
    WINDOWS_PE,        // PE32 / PE32+ (x86, x64, ARM64)
    JAVA_JAR_ARCHIVE,  // ZIP / JAR (Minecraft Java Edition, APK)
    JAVA_CLASS_FILE,   // JVM Bytecode (0xCAFEBABE)
    PLAYSTATION_PSX,   // PS-X EXE (Crash Bandicoot, MIPS R3000)
    LINUX_ELF,         // ELF 32/64 bit
    MACHO_APPLE        // Mach-O (macOS / iOS)
};

#pragma pack(push, 1)
// --- Estructuras Windows PE ---
struct DosHeader {
    uint16_t e_magic;    // 0x5A4D ('MZ')
    uint16_t e_cblp, e_cp, e_crlc, e_cparhdr, e_minalloc, e_maxalloc, e_ss, e_sp, e_csum, e_ip, e_cs, e_lfarlc, e_ovno;
    uint16_t e_res[4], e_oemid, e_oeminfo, e_res2[10];
    uint32_t e_lfanew;   // Offset a PE Header
};

struct CoffFileHeader {
    uint16_t machine;              // 0x8664 = x64, 0x014c = x86, 0xaa64 = ARM64
    uint16_t number_of_sections;
    uint32_t time_date_stamp;
    uint32_t pointer_to_symbol_table;
    uint32_t number_of_symbols;
    uint16_t size_of_optional_header;
    uint16_t characteristics;
};

struct SectionHeader {
    char name[8];
    uint32_t virtual_size;
    uint32_t virtual_address;
    uint32_t size_of_raw_data;
    uint32_t pointer_to_raw_data;
    uint32_t pointer_to_relocations;
    uint32_t pointer_to_line_numbers;
    uint16_t number_of_relocations;
    uint16_t number_of_line_numbers;
    uint32_t characteristics;
};

// --- Estructuras PlayStation 1 PS-X EXE (Crash Bandicoot) ---
struct PsxExeHeader {
    char id[8];          // "PS-X EXE"
    uint32_t text_off;   // Salto de relleno
    uint32_t data_off;
    uint32_t initial_pc; // Contador de programa inicial (e.g. 0x80010000)
    uint32_t initial_gp; // Global Pointer (e.g. 0x8008XXXX)
    uint32_t text_addr;  // Dirección base de carga en memoria RAM
    uint32_t text_size;  // Tamaño en bytes de la sección .text ejecutable
    uint32_t data_addr;
    uint32_t data_size;
    uint32_t bss_addr;
    uint32_t bss_size;
    uint32_t sp_addr;    // Stack Pointer inicial
    uint32_t sp_size;
    uint32_t saved_sp;
    uint32_t saved_fp;
    uint32_t saved_gp;
    uint32_t saved_ra;
    uint32_t saved_s0;
};

// --- Estructuras ZIP / JAR (Minecraft) ---
struct ZipLocalFileHeader {
    uint32_t signature;          // 0x04034b50 ("PK\x03\x04")
    uint16_t version_needed;
    uint16_t general_purpose_bit_flag;
    uint16_t compression_method; // 0 = store, 8 = deflate
    uint16_t last_mod_file_time;
    uint16_t last_mod_file_date;
    uint32_t crc32;
    uint32_t compressed_size;
    uint32_t uncompressed_size;
    uint16_t file_name_length;
    uint16_t extra_field_length;
};

struct ZipCentralDirectoryRecord {
    uint32_t signature;          // 0x02014b50 ("PK\x01\x02")
    uint16_t version_made_by;
    uint16_t version_needed;
    uint16_t flag;
    uint16_t compression_method;
    uint16_t mod_time;
    uint16_t mod_date;
    uint32_t crc32;
    uint32_t compressed_size;
    uint32_t uncompressed_size;
    uint16_t file_name_length;
    uint16_t extra_field_length;
    uint16_t file_comment_length;
    uint16_t disk_number_start;
    uint16_t internal_file_attributes;
    uint32_t external_file_attributes;
    uint32_t relative_offset_of_local_header;
};
#pragma pack(pop)

// Estructuras de Reporte y Diagnóstico
struct UniversalSection {
    std::string name;
    uint64_t virtual_address{0};
    uint64_t size{0};
    double entropy{0.0};
    bool is_executable{false};
    bool is_writable{false};
    bool is_packed{false};
};

struct MinecraftJarManifest {
    bool is_valid_minecraft{false};
    std::string main_class;
    std::string minecraft_version;
    std::vector<std::string> detected_packages;
    size_t total_classes{0};
    size_t total_assets{0};
    bool uses_lwjgl{false};
    bool uses_forge_or_fabric{false};
};

struct CrashBandicootPsxProfile {
    bool is_valid_psx{false};
    std::string serial_title; // e.g. "SCUS-94900" (Crash 1), "SCES-00967" (Crash 2)
    uint32_t entry_point{0};
    uint32_t load_address{0};
    uint32_t code_size_bytes{0};
    size_t mips_instructions_scanned{0};
    size_t gte_geometry_calls{0}; // Llamadas Coprocesador 2 (GTE) para render 3D
    bool uses_naughty_dog_goal_engine{false};
};

struct UniversalAnalysisReport {
    std::string file_path;
    BinaryFormatType format{BinaryFormatType::UNKNOWN};
    std::string format_description;
    std::string architecture;
    std::string target_os;
    uint64_t file_size_bytes{0};
    double global_entropy{0.0};
    bool appears_packed{false};

    // Secciones universales
    std::vector<UniversalSection> sections;

    // Perfiles específicos de juego / app
    MinecraftJarManifest minecraft_profile;
    CrashBandicootPsxProfile crash_profile;

    // Subsistemas detectados
    std::string graphics_api{"None / Unknown"};
    std::string audio_api{"None / Unknown"};
    std::string physics_engine{"None / Built-in"};
    std::string detected_game_engine{"Custom Native Silicio"};
    std::vector<std::string> extracted_strings;

    // Recomendación de Síntesis C++20 para Raven
    std::string raven_synthesis_plan;
};

class UniversalReaEngine {
public:
    // 1. Entropía de Shannon en Silicio: H(X) = -sum(p_i * log2(p_i))
    static double ComputeEntropy(const uint8_t* data, size_t length) {
        if (!data || length == 0) return 0.0;
        uint32_t freq[256] = {0};
        for (size_t i = 0; i < length; ++i) freq[data[i]]++;
        double entropy = 0.0;
        const double total = static_cast<double>(length);
        for (int i = 0; i < 256; ++i) {
            if (freq[i] > 0) {
                double p = static_cast<double>(freq[i]) / total;
                entropy -= p * (std::log(p) / std::log(2.0));
            }
        }
        return entropy;
    }

    // 2. Analizador Universal de Archivo
    static UniversalAnalysisReport Analyze(const std::string& filepath) {
        UniversalAnalysisReport report;
        report.file_path = filepath;

        std::ifstream file(filepath, std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            report.format_description = "Error: No se pudo abrir el archivo especificado.";
            return report;
        }

        std::streamsize size = file.tellg();
        file.seekg(0, std::ios::beg);
        report.file_size_bytes = static_cast<uint64_t>(size);

        if (size < 16) {
            report.format_description = "Archivo demasiado pequeño para análisis de binario.";
            return report;
        }

        std::vector<uint8_t> buffer(size);
        if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
            report.format_description = "Error al leer bytes del binario.";
            return report;
        }

        report.global_entropy = ComputeEntropy(buffer.data(), std::min<size_t>(buffer.size(), 2 * 1024 * 1024));

        // Inspección de Número Mágico
        const uint16_t magic16 = *reinterpret_cast<const uint16_t*>(buffer.data());
        const uint32_t magic32 = *reinterpret_cast<const uint32_t*>(buffer.data());

        // A. Comprobar PSX-EXE (Crash Bandicoot)
        if (size >= static_cast<std::streamsize>(sizeof(PsxExeHeader))) {
            const auto* psx = reinterpret_cast<const PsxExeHeader*>(buffer.data());
            if (std::memcmp(psx->id, "PS-X EXE", 8) == 0) {
                report.format = BinaryFormatType::PLAYSTATION_PSX;
                report.format_description = "Sony PlayStation 1 Executable (PS-X EXE)";
                report.architecture = "MIPS R3000A (32-bit RISC @ 33.8688 MHz)";
                report.target_os = "PlayStation 1 BIOS / Native Hardware";
                AnalyzeCrashBandicoot(buffer, report);
                GenerateSynthesisPlan(report);
                return report;
            }
        }

        // B. Comprobar ZIP / JAR (Minecraft Java Edition)
        if (magic32 == 0x04034b50 || magic32 == 0x02014b50 || magic32 == 0x06054b50) {
            report.format = BinaryFormatType::JAVA_JAR_ARCHIVE;
            report.format_description = "Java Archive (.jar) / Zip Package";
            report.architecture = "JVM Bytecode (Cross-Platform)";
            report.target_os = "Java Virtual Machine (JVM 8..21+)";
            AnalyzeMinecraftJar(buffer, report);
            GenerateSynthesisPlan(report);
            return report;
        }

        // C. Comprobar JVM .class (Bytecode individual de Minecraft)
        if (magic32 == 0xBEBAFECA) { // 0xCAFEBABE en little-endian
            report.format = BinaryFormatType::JAVA_CLASS_FILE;
            report.format_description = "Compiled Java Class Bytecode (0xCAFEBABE)";
            report.architecture = "JVM Stack Machine";
            report.target_os = "Java Runtime Environment";
            report.graphics_api = "LWJGL / OpenGL (Standard Minecraft Client)";
            GenerateSynthesisPlan(report);
            return report;
        }

        // D. Comprobar Windows PE (.exe / .dll)
        if (magic16 == 0x5A4D) { // 'MZ'
            const auto* dos = reinterpret_cast<const DosHeader*>(buffer.data());
            if (dos->e_lfanew + 4 <= buffer.size()) {
                const uint32_t pe_sig = *reinterpret_cast<const uint32_t*>(buffer.data() + dos->e_lfanew);
                if (pe_sig == 0x00004550) { // 'PE\0\0'
                    report.format = BinaryFormatType::WINDOWS_PE;
                    report.format_description = "Microsoft Windows Portable Executable (PE/COFF)";
                    report.target_os = "Microsoft Windows NT/10/11";
                    AnalyzeWindowsPe(buffer, dos->e_lfanew, report);
                    GenerateSynthesisPlan(report);
                    return report;
                }
            }
        }

        // E. Comprobar Linux ELF
        if (magic32 == 0x464C457F) { // '\x7fELF'
            report.format = BinaryFormatType::LINUX_ELF;
            report.format_description = "Linux Executable and Linkable Format (ELF)";
            report.architecture = (buffer[4] == 2) ? "x86_64 / AArch64 (64-bit)" : "x86 / ARM (32-bit)";
            report.target_os = "Linux / Android / Posix";
            GenerateSynthesisPlan(report);
            return report;
        }

        report.format = BinaryFormatType::UNKNOWN;
        report.format_description = "Binario de Formato Desconocido o Raw Firmware";
        GenerateSynthesisPlan(report);
        return report;
    }

    // 3. Descompilador Universal Integrado (DEScom REA)
    static Decompiler::DecompilationReport DecompileSection(const std::string& filepath, uint64_t offset = 0, size_t size = 0) {
        auto rep = Analyze(filepath);
        std::string arch = "x86_64";
        if (rep.format == BinaryFormatType::PLAYSTATION_PSX) {
            arch = "PLAYSTATION_PSX";
            if (offset == 0) offset = 2048; // Saltar cabecera PSX-EXE
        } else if (rep.format == BinaryFormatType::JAVA_JAR_ARCHIVE || rep.format == BinaryFormatType::JAVA_CLASS_FILE) {
            arch = "JVM";
        } else if (rep.format == BinaryFormatType::WINDOWS_PE) {
            arch = "x86_64";
            if (offset == 0 && !rep.sections.empty()) {
                for (const auto& s : rep.sections) {
                    if (s.is_executable) {
                        offset = s.virtual_address;
                        break;
                    }
                }
            }
        }

        std::ifstream file(filepath, std::ios::binary);
        if (!file.is_open()) return {};

        file.seekg(0, std::ios::end);
        size_t total_size = static_cast<size_t>(file.tellg());
        if (offset >= total_size) offset = 0;

        file.seekg(offset, std::ios::beg);
        size_t read_bytes = (size > 0) ? std::min<size_t>(size, total_size - offset) : (total_size - offset);
        std::vector<uint8_t> buf(read_bytes);
        file.read(reinterpret_cast<char*>(buf.data()), read_bytes);

        return Decompiler::DescomEngine::Decompile(buf.data(), buf.size(), offset, arch);
    }

    // Exporta el reporte completo en formato JSON compatible con Raven Local
    static std::string ToJson(const UniversalAnalysisReport& r) {
        std::ostringstream j;
        j << "{\n"
          << "  \"file\": \"" << EscapeJson(r.file_path) << "\",\n"
          << "  \"format\": \"" << EscapeJson(r.format_description) << "\",\n"
          << "  \"architecture\": \"" << EscapeJson(r.architecture) << "\",\n"
          << "  \"target_os\": \"" << EscapeJson(r.target_os) << "\",\n"
          << "  \"file_size\": " << r.file_size_bytes << ",\n"
          << "  \"entropy\": " << std::fixed << std::setprecision(3) << r.global_entropy << ",\n"
          << "  \"is_packed\": " << (r.appears_packed ? "true" : "false") << ",\n"
          << "  \"subsystems\": {\n"
          << "    \"graphics\": \"" << EscapeJson(r.graphics_api) << "\",\n"
          << "    \"audio\": \"" << EscapeJson(r.audio_api) << "\",\n"
          << "    \"physics\": \"" << EscapeJson(r.physics_engine) << "\",\n"
          << "    \"engine\": \"" << EscapeJson(r.detected_game_engine) << "\"\n"
          << "  },\n";

        if (r.format == BinaryFormatType::PLAYSTATION_PSX) {
            j << "  \"crash_bandicoot_psx\": {\n"
              << "    \"serial\": \"" << EscapeJson(r.crash_profile.serial_title) << "\",\n"
              << "    \"entry_point\": \"0x" << std::hex << r.crash_profile.entry_point << std::dec << "\",\n"
              << "    \"load_address\": \"0x" << std::hex << r.crash_profile.load_address << std::dec << "\",\n"
              << "    \"code_size\": " << r.crash_profile.code_size_bytes << ",\n"
              << "    \"mips_instructions\": " << r.crash_profile.mips_instructions_scanned << ",\n"
              << "    \"gte_geometry_calls\": " << r.crash_profile.gte_geometry_calls << ",\n"
              << "    \"naughty_dog_goal\": " << (r.crash_profile.uses_naughty_dog_goal_engine ? "true" : "false") << "\n"
              << "  },\n";
        } else if (r.format == BinaryFormatType::JAVA_JAR_ARCHIVE) {
            j << "  \"minecraft_java\": {\n"
              << "    \"main_class\": \"" << EscapeJson(r.minecraft_profile.main_class) << "\",\n"
              << "    \"version\": \"" << EscapeJson(r.minecraft_profile.minecraft_version) << "\",\n"
              << "    \"total_classes\": " << r.minecraft_profile.total_classes << ",\n"
              << "    \"total_assets\": " << r.minecraft_profile.total_assets << ",\n"
              << "    \"uses_lwjgl\": " << (r.minecraft_profile.uses_lwjgl ? "true" : "false") << "\n"
              << "  },\n";
        }

        j << "  \"sections\": [\n";
        for (size_t i = 0; i < r.sections.size(); ++i) {
            const auto& s = r.sections[i];
            j << "    {\n"
              << "      \"name\": \"" << EscapeJson(s.name) << "\",\n"
              << "      \"address\": \"0x" << std::hex << s.virtual_address << std::dec << "\",\n"
              << "      \"size\": " << s.size << ",\n"
              << "      \"entropy\": " << std::fixed << std::setprecision(2) << s.entropy << ",\n"
              << "      \"executable\": " << (s.is_executable ? "true" : "false") << "\n"
              << "    }" << (i + 1 < r.sections.size() ? "," : "") << "\n";
        }
        j << "  ],\n"
          << "  \"synthesis_plan\": \"" << EscapeJson(r.raven_synthesis_plan) << "\"\n"
          << "}\n";
        return j.str();
    }

private:
    // Analizador específico para binarios de PlayStation 1 (Crash Bandicoot)
    static void AnalyzeCrashBandicoot(const std::vector<uint8_t>& buf, UniversalAnalysisReport& r) {
        const auto* psx = reinterpret_cast<const PsxExeHeader*>(buf.data());
        r.crash_profile.is_valid_psx = true;
        r.crash_profile.entry_point = psx->initial_pc;
        r.crash_profile.load_address = psx->text_addr;
        r.crash_profile.code_size_bytes = psx->text_size;

        UniversalSection text_sec;
        text_sec.name = ".text (PSX MIPS Code)";
        text_sec.virtual_address = psx->text_addr;
        text_sec.size = psx->text_size;
        text_sec.is_executable = true;

        const size_t header_size = 2048; // El encabezado estándar de PSX-EXE mide 2KB (1 sector CD-ROM)
        if (buf.size() > header_size) {
            const size_t code_bytes = std::min<size_t>(psx->text_size, buf.size() - header_size);
            text_sec.entropy = ComputeEntropy(buf.data() + header_size, code_bytes);
            r.sections.push_back(text_sec);

            // Escáner de Instrucciones MIPS R3000 y GTE (Geometry Transformation Engine)
            const uint32_t* opcodes = reinterpret_cast<const uint32_t*>(buf.data() + header_size);
            const size_t count = code_bytes / 4;
            r.crash_profile.mips_instructions_scanned = count;

            size_t gte_calls = 0;
            size_t goal_constructs = 0;

            for (size_t i = 0; i < count; ++i) {
                uint32_t op = opcodes[i];
                // COP2 opcodes en MIPS inician con 010010 (0x12) en los bits 31..26
                uint32_t opcode_primary = (op >> 26) & 0x3F;
                if (opcode_primary == 0x12) {
                    gte_calls++;
                }
                // Detectar llamadas a funciones de tabla GOAL / LISP de Sentinel Gavin
                if (opcode_primary == 0x03) { // JAL (Jump and Link)
                    goal_constructs++;
                }
            }

            r.crash_profile.gte_geometry_calls = gte_calls;
            r.crash_profile.uses_naughty_dog_goal_engine = (gte_calls > 100);

            // Búsqueda de Strings de Serial (e.g. SCUS-94900, CRASH, NAUGHTY DOG)
            std::string raw(buf.begin(), buf.end());
            if (raw.find("SCUS-94900") != std::string::npos || raw.find("CRASH") != std::string::npos) {
                r.crash_profile.serial_title = "Crash Bandicoot (Sony Computer Entertainment / Naughty Dog)";
                r.detected_game_engine = "Naughty Dog Custom GOAL/C Engine (Sentinel Gavin 3D Silicio)";
                r.graphics_api = "PlayStation 1 GTE (Geometry Transformation Engine) Hardware 3D";
                r.audio_api = "Sony SPU (Sound Processing Unit, 24-Voice ADPCM)";
                r.physics_engine = "Deterministic 3D Bounding Box & Vertex Morphing";
            } else {
                r.crash_profile.serial_title = "Generic PlayStation 1 Title";
                r.detected_game_engine = "PlayStation 1 Native C SDK";
                r.graphics_api = "Sony PS1 GPU & GTE";
                r.audio_api = "Sony SPU 24 Channels";
            }
        }
    }

    // Analizador específico para Java JAR (Minecraft Java Edition)
    static void AnalyzeMinecraftJar(const std::vector<uint8_t>& buf, UniversalAnalysisReport& r) {
        r.minecraft_profile.is_valid_minecraft = false;
        std::string raw(buf.begin(), buf.end());

        // Escanear Nombres de Archivo dentro del contenedor ZIP
        size_t class_count = 0;
        size_t asset_count = 0;

        size_t pos = 0;
        while ((pos = raw.find("PK\x03\x04", pos)) != std::string::npos) {
            if (pos + sizeof(ZipLocalFileHeader) <= buf.size()) {
                const auto* lfh = reinterpret_cast<const ZipLocalFileHeader*>(buf.data() + pos);
                size_t name_offset = pos + sizeof(ZipLocalFileHeader);
                if (name_offset + lfh->file_name_length <= buf.size()) {
                    std::string fname(reinterpret_cast<const char*>(buf.data() + name_offset), lfh->file_name_length);
                    if (fname.find(".class") != std::string::npos) class_count++;
                    if (fname.find("assets/") != std::string::npos || fname.find("textures/") != std::string::npos) asset_count++;

                    if (fname == "net/minecraft/client/main/Main.class" || fname.find("net/minecraft/") != std::string::npos) {
                        r.minecraft_profile.is_valid_minecraft = true;
                    }
                }
            }
            pos += 4;
        }

        r.minecraft_profile.total_classes = class_count;
        r.minecraft_profile.total_assets = asset_count;

        // Búsqueda de MANIFEST.MF
        size_t mpos = raw.find("Main-Class:");
        if (mpos != std::string::npos) {
            size_t val_start = mpos + 11;
            while (val_start < raw.size() && (raw[val_start] == ' ' || raw[val_start] == '\t')) {
                val_start++;
            }
            size_t endline = raw.find_first_of("\r\n", val_start);
            if (endline != std::string::npos) {
                r.minecraft_profile.main_class = raw.substr(val_start, endline - val_start);
            }
        }

        if (raw.find("org/lwjgl") != std::string::npos || raw.find("org.lwjgl") != std::string::npos) {
            r.minecraft_profile.uses_lwjgl = true;
            r.graphics_api = "OpenGL 3.2+ Core Profile vía LWJGL (Lightweight Java Game Library)";
            r.audio_api = "OpenAL 3D Audio vía LWJGL";
        }

        if (r.minecraft_profile.is_valid_minecraft || raw.find("minecraft") != std::string::npos) {
            r.detected_game_engine = "Mojang Minecraft Voxel Engine (Blaze3D / LWJGL)";
            r.physics_engine = "AABB (Axis-Aligned Bounding Box) Voxel Collision & Raycasting";
        }
    }

    // Analizador de Windows PE (Bedrock / PC Games)
    static void AnalyzeWindowsPe(const std::vector<uint8_t>& buf, uint32_t pe_offset, UniversalAnalysisReport& r) {
        const auto* coff = reinterpret_cast<const CoffFileHeader*>(buf.data() + pe_offset + 4);
        if (coff->machine == 0x8664) r.architecture = "x86_64 (AMD64 64-bit)";
        else if (coff->machine == 0x014c) r.architecture = "x86 (Intel 32-bit)";
        else r.architecture = "PE Machine 0x" + std::to_string(coff->machine);

        const size_t opt_offset = pe_offset + 4 + sizeof(CoffFileHeader);
        const size_t sec_offset = opt_offset + coff->size_of_optional_header;

        for (uint16_t i = 0; i < coff->number_of_sections; ++i) {
            size_t spos = sec_offset + (i * sizeof(SectionHeader));
            if (spos + sizeof(SectionHeader) > buf.size()) break;
            const auto* sec = reinterpret_cast<const SectionHeader*>(buf.data() + spos);
            UniversalSection s;
            char sname[9] = {0};
            std::memcpy(sname, sec->name, 8);
            s.name = std::string(sname);
            s.virtual_address = sec->virtual_address;
            s.size = sec->size_of_raw_data;
            s.is_executable = (sec->characteristics & 0x20000000) != 0;
            s.is_writable   = (sec->characteristics & 0x80000000) != 0;

            if (sec->pointer_to_raw_data + sec->size_of_raw_data <= buf.size()) {
                s.entropy = ComputeEntropy(buf.data() + sec->pointer_to_raw_data, sec->size_of_raw_data);
                if (s.entropy > 7.15) {
                    s.is_packed = true;
                    r.appears_packed = true;
                }
            }
            r.sections.push_back(s);
        }

        // Detección de firmas en PE
        std::string raw(buf.begin(), buf.end());
        std::transform(raw.begin(), raw.end(), raw.begin(), ::tolower);

        if (raw.find("d3d12") != std::string::npos) r.graphics_api = "DirectX 12 Low-Level Hardware API";
        else if (raw.find("d3d11") != std::string::npos) r.graphics_api = "DirectX 11 Hardware Rendering";
        else if (raw.find("vulkan") != std::string::npos) r.graphics_api = "Vulkan Cross-Platform Rendering";
        else if (raw.find("opengl32") != std::string::npos) r.graphics_api = "OpenGL 3.3+ Desktop";

        if (raw.find("xaudio2") != std::string::npos) r.audio_api = "XAudio2 Spatial Audio";
        else if (raw.find("fmod") != std::string::npos) r.audio_api = "FMOD Studio Sound Engine";

        if (raw.find("physx") != std::string::npos) r.physics_engine = "NVIDIA PhysX Core";
        else if (raw.find("havok") != std::string::npos) r.physics_engine = "Havok Physics Subsystem";
    }

    static void GenerateSynthesisPlan(UniversalAnalysisReport& r) {
        std::ostringstream ss;
        if (r.format == BinaryFormatType::PLAYSTATION_PSX) {
            ss << "PLAN CRASH BANDICOOT (C++20 SOBERANO):\n"
               << "  1. Sintetizar Rasterizador 3D de Silicio compatible con GTE (Geometry Transformation Engine)\n"
               << "     utilizando SIMD AVX2 para proyecciones de vértices de polígonos sin texturas complejas.\n"
               << "  2. Implementar máquina de estados determinista de movimiento (Salto parabólico, Giro 'Spin', Colisión AABB).\n"
               << "  3. Emular banco de sonido ADPCM usando generador senoidal/sintetizador nativo C++ sin DLLs externas.";
        } else if (r.format == BinaryFormatType::JAVA_JAR_ARCHIVE) {
            ss << "PLAN MINECRAFT (C++20 SOBERANO):\n"
               << "  1. Sintetizar Motor Voxel Soberano en C++20 con chunks de 16x16x256 bloques compactados en bitfields.\n"
               << "  2. Pipeline de Greedy Meshing para reducir vértices en un 80% antes del renderizado.\n"
               << "  3. Desacoplar bucle de ticks fijo (20 Hz / 50ms) del bucle de renderizado desbloqueado con interpolación.";
        } else if (r.format == BinaryFormatType::WINDOWS_PE) {
            ss << "PLAN EJECUTABLE PC (C++20 SOBERANO):\n"
               << "  1. Replicar pipeline detectado (" << r.graphics_api << ") mediante bucle nativo C++20 Win32/RawInput.\n"
               << "  2. Cero intermediarios de software: ejecución directa en procesador con optimizaciones AVX2 y FMA.";
        } else {
            ss << "PLAN GENÉRICO: Binario analizado. Sintetizar arquitectura desacoplada ECS en C++20 con estado determinista.";
        }
        r.raven_synthesis_plan = ss.str();
    }

    static std::string EscapeJson(const std::string& str) {
        std::ostringstream o;
        for (char c : str) {
            if (c == '"') o << "\\\"";
            else if (c == '\\') o << "\\\\";
            else if (c == '\n') o << "\\n";
            else if (c == '\r') o << "\\r";
            else if (c == '\t') o << "\\t";
            else o << c;
        }
        return o.str();
    }
};

} // namespace Raven::REA
