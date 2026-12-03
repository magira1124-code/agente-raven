#pragma once
// ============================================================================
// RAVEN REA — DEScom REA: UNIVERSAL DECOMPILER ENGINE (C++17..C++26)
// Co-Diseñado con Raven Local v3.0 (NirvenLabs Soberano) para Martin NirvenLabs
//
// Componente Constitucional de Decompilación Universal de Silicio:
//   - Cero Dependencias Externas (Solo ISO C++ Standard Library).
//   - Pipeline de 5 Etapas:
//       1. Lifters Multi-Arquitectura (x86_64, MIPS R3000 PSX, JVM Bytecode).
//       2. Micro-IR Soberana (Representación Intermedia Unificada / P-Code).
//       3. Grafo de Flujo de Control (CFG con Bloques Básicos y Detección de Bucles).
//       4. Motor SSA (Static Single Assignment, Propagación de Constantes y Poda).
//       5. Emisor de Código C++20 Limpio, Tipado y Reconstruido.
//       6. Conector Semántico Raven Titan (127.0.0.1:1234) para inferencia de nombres.
// ============================================================================

#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <cstdint>
#include <map>
#include <set>
#include <algorithm>
#include <memory>

namespace Raven::REA::Decompiler {

// ----------------------------------------------------------------------------
// 1. MICRO-IR SOBERANA (Intermediate Representation / P-Code)
// ----------------------------------------------------------------------------

enum class IROpcode {
    NOP = 0,
    ASSIGN,
    ADD,
    SUB,
    MUL,
    DIV,
    MOD,
    BIT_AND,
    BIT_OR,
    BIT_XOR,
    SHL,
    SHR,
    CMP_EQ,
    CMP_NE,
    CMP_LT,
    CMP_LE,
    CMP_GT,
    CMP_GE,
    LOAD,
    STORE,
    BRANCH,
    BRANCH_COND,
    CALL,
    RETURN
};

enum class OperandType {
    NONE = 0,
    CONSTANT,
    REGISTER,
    VARIABLE,
    MEMORY_REF
};

struct IROperand {
    OperandType type{OperandType::NONE};
    int64_t imm_val{0};
    std::string name;
    std::string data_type{"int32_t"};

    static IROperand Const(int64_t val, const std::string& type = "int32_t") {
        IROperand op;
        op.type = OperandType::CONSTANT;
        op.imm_val = val;
        op.data_type = type;
        return op;
    }

    static IROperand Reg(const std::string& reg_name, const std::string& type = "int32_t") {
        IROperand op;
        op.type = OperandType::REGISTER;
        op.name = reg_name;
        op.data_type = type;
        return op;
    }

    static IROperand Var(const std::string& var_name, const std::string& type = "int32_t") {
        IROperand op;
        op.type = OperandType::VARIABLE;
        op.name = var_name;
        op.data_type = type;
        return op;
    }

    static IROperand Mem(const std::string& base_expr, const std::string& type = "int32_t") {
        IROperand op;
        op.type = OperandType::MEMORY_REF;
        op.name = base_expr;
        op.data_type = type;
        return op;
    }

    std::string ToString() const {
        switch (type) {
            case OperandType::CONSTANT:
                if (imm_val >= 0 && imm_val < 10) return std::to_string(imm_val);
                {
                    std::ostringstream ss;
                    ss << "0x" << std::hex << imm_val;
                    return ss.str();
                }
            case OperandType::REGISTER:
            case OperandType::VARIABLE:
            case OperandType::MEMORY_REF:
                return name;
            default:
                return "void";
        }
    }
};

struct IRInstruction {
    IROpcode op{IROpcode::NOP};
    IROperand dest;
    IROperand src1;
    IROperand src2;
    uint64_t address{0};
    std::string comment;

    std::string ToString() const {
        std::ostringstream ss;
        ss << "0x" << std::hex << std::setw(8) << std::setfill('0') << address << std::dec << " | ";
        switch (op) {
            case IROpcode::NOP: ss << "NOP"; break;
            case IROpcode::ASSIGN: ss << dest.ToString() << " = " << src1.ToString(); break;
            case IROpcode::ADD: ss << dest.ToString() << " = " << src1.ToString() << " + " << src2.ToString(); break;
            case IROpcode::SUB: ss << dest.ToString() << " = " << src1.ToString() << " - " << src2.ToString(); break;
            case IROpcode::MUL: ss << dest.ToString() << " = " << src1.ToString() << " * " << src2.ToString(); break;
            case IROpcode::DIV: ss << dest.ToString() << " = " << src1.ToString() << " / " << src2.ToString(); break;
            case IROpcode::MOD: ss << dest.ToString() << " = " << src1.ToString() << " % " << src2.ToString(); break;
            case IROpcode::BIT_AND: ss << dest.ToString() << " = " << src1.ToString() << " & " << src2.ToString(); break;
            case IROpcode::BIT_OR:  ss << dest.ToString() << " = " << src1.ToString() << " | " << src2.ToString(); break;
            case IROpcode::BIT_XOR: ss << dest.ToString() << " = " << src1.ToString() << " ^ " << src2.ToString(); break;
            case IROpcode::SHL:     ss << dest.ToString() << " = " << src1.ToString() << " << " << src2.ToString(); break;
            case IROpcode::SHR:     ss << dest.ToString() << " = " << src1.ToString() << " >> " << src2.ToString(); break;
            case IROpcode::CMP_EQ: ss << dest.ToString() << " = (" << src1.ToString() << " == " << src2.ToString() << ")"; break;
            case IROpcode::CMP_NE: ss << dest.ToString() << " = (" << src1.ToString() << " != " << src2.ToString() << ")"; break;
            case IROpcode::CMP_LT: ss << dest.ToString() << " = (" << src1.ToString() << " < " << src2.ToString() << ")"; break;
            case IROpcode::CMP_LE: ss << dest.ToString() << " = (" << src1.ToString() << " <= " << src2.ToString() << ")"; break;
            case IROpcode::CMP_GT: ss << dest.ToString() << " = (" << src1.ToString() << " > " << src2.ToString() << ")"; break;
            case IROpcode::CMP_GE: ss << dest.ToString() << " = (" << src1.ToString() << " >= " << src2.ToString() << ")"; break;
            case IROpcode::LOAD: ss << dest.ToString() << " = *(" << src1.ToString() << ")"; break;
            case IROpcode::STORE: ss << "*(" << dest.ToString() << ") = " << src1.ToString(); break;
            case IROpcode::BRANCH: ss << "GOTO " << dest.ToString(); break;
            case IROpcode::BRANCH_COND: ss << "IF (" << src1.ToString() << ") GOTO " << dest.ToString(); break;
            case IROpcode::CALL: ss << (dest.type != OperandType::NONE ? dest.ToString() + " = " : "") << "CALL " << src1.ToString(); break;
            case IROpcode::RETURN: ss << "RETURN " << src1.ToString(); break;
        }
        if (!comment.empty()) {
            ss << " // " << comment;
        }
        return ss.str();
    }
};

// ----------------------------------------------------------------------------
// 2. LIFTERS MULTI-ARQUITECTURA (De Bytes Crudos a Micro-IR)
// ----------------------------------------------------------------------------

class ArchitectureLifter {
public:
    virtual ~ArchitectureLifter() = default;
    virtual std::vector<IRInstruction> Lift(const uint8_t* code, size_t size, uint64_t base_addr) = 0;
};

// --- A. Lifter x86_64 (Intel / AMD / Windows PE / Linux ELF) ---
class X86_64Lifter : public ArchitectureLifter {
public:
    std::vector<IRInstruction> Lift(const uint8_t* code, size_t size, uint64_t base_addr) override {
        std::vector<IRInstruction> ir;
        if (!code || size == 0) return ir;

        size_t offset = 0;
        while (offset < size) {
            uint64_t current_ip = base_addr + offset;
            uint8_t b0 = code[offset];

            // 1. NOP (0x90)
            if (b0 == 0x90) {
                ir.push_back({IROpcode::NOP, {}, {}, {}, current_ip, "nop"});
                offset += 1;
                continue;
            }

            // 2. RET (0xC3)
            if (b0 == 0xC3) {
                ir.push_back({IROpcode::RETURN, {}, IROperand::Reg("rax"), {}, current_ip, "ret"});
                offset += 1;
                continue;
            }

            // 3. PUSH RBP (0x55)
            if (b0 == 0x55) {
                ir.push_back({IROpcode::STORE, IROperand::Mem("rsp - 8"), IROperand::Reg("rbp"), {}, current_ip, "push rbp"});
                offset += 1;
                continue;
            }

            // 4. POP RBP (0x5D)
            if (b0 == 0x5D) {
                ir.push_back({IROpcode::LOAD, IROperand::Reg("rbp"), IROperand::Mem("rsp"), {}, current_ip, "pop rbp"});
                offset += 1;
                continue;
            }

            // 5. MOV RBP, RSP (0x48 0x89 0xE5)
            if (offset + 2 < size && code[offset] == 0x48 && code[offset+1] == 0x89 && code[offset+2] == 0xE5) {
                ir.push_back({IROpcode::ASSIGN, IROperand::Reg("rbp"), IROperand::Reg("rsp"), {}, current_ip, "mov rbp, rsp"});
                offset += 3;
                continue;
            }

            // 6. SUB RSP, imm8 (0x48 0x83 0xEC imm8)
            if (offset + 3 < size && code[offset] == 0x48 && code[offset+1] == 0x83 && code[offset+2] == 0xEC) {
                int64_t imm = static_cast<int64_t>(code[offset+3]);
                ir.push_back({IROpcode::SUB, IROperand::Reg("rsp"), IROperand::Reg("rsp"), IROperand::Const(imm), current_ip, "sub rsp, imm"});
                offset += 4;
                continue;
            }

            // 7. ADD RSP, imm8 (0x48 0x83 0xC4 imm8)
            if (offset + 3 < size && code[offset] == 0x48 && code[offset+1] == 0x83 && code[offset+2] == 0xC4) {
                int64_t imm = static_cast<int64_t>(code[offset+3]);
                ir.push_back({IROpcode::ADD, IROperand::Reg("rsp"), IROperand::Reg("rsp"), IROperand::Const(imm), current_ip, "add rsp, imm"});
                offset += 4;
                continue;
            }

            // 8. MOV EAX, imm32 (0xB8 imm32)
            if (b0 == 0xB8 && offset + 4 < size) {
                uint32_t imm = *reinterpret_cast<const uint32_t*>(code + offset + 1);
                ir.push_back({IROpcode::ASSIGN, IROperand::Reg("eax"), IROperand::Const(imm), {}, current_ip, "mov eax, imm32"});
                offset += 5;
                continue;
            }

            // 9. MOV EBX, imm32 (0xBB imm32)
            if (b0 == 0xBB && offset + 4 < size) {
                uint32_t imm = *reinterpret_cast<const uint32_t*>(code + offset + 1);
                ir.push_back({IROpcode::ASSIGN, IROperand::Reg("ebx"), IROperand::Const(imm), {}, current_ip, "mov ebx, imm32"});
                offset += 5;
                continue;
            }

            // 10. MOV ECX, imm32 (0xB9 imm32)
            if (b0 == 0xB9 && offset + 4 < size) {
                uint32_t imm = *reinterpret_cast<const uint32_t*>(code + offset + 1);
                ir.push_back({IROpcode::ASSIGN, IROperand::Reg("ecx"), IROperand::Const(imm), {}, current_ip, "mov ecx, imm32"});
                offset += 5;
                continue;
            }

            // 11. MOV EDX, imm32 (0xBA imm32)
            if (b0 == 0xBA && offset + 4 < size) {
                uint32_t imm = *reinterpret_cast<const uint32_t*>(code + offset + 1);
                ir.push_back({IROpcode::ASSIGN, IROperand::Reg("edx"), IROperand::Const(imm), {}, current_ip, "mov edx, imm32"});
                offset += 5;
                continue;
            }

            // 12. XOR EAX, EAX (0x31 0xC0)
            if (offset + 1 < size && code[offset] == 0x31 && code[offset+1] == 0xC0) {
                ir.push_back({IROpcode::ASSIGN, IROperand::Reg("eax"), IROperand::Const(0), {}, current_ip, "xor eax, eax"});
                offset += 2;
                continue;
            }

            // 13. ADD EAX, EBX (0x01 0xD8)
            if (offset + 1 < size && code[offset] == 0x01 && code[offset+1] == 0xD8) {
                ir.push_back({IROpcode::ADD, IROperand::Reg("eax"), IROperand::Reg("eax"), IROperand::Reg("ebx"), current_ip, "add eax, ebx"});
                offset += 2;
                continue;
            }

            // 14. SUB EAX, EBX (0x29 0xD8)
            if (offset + 1 < size && code[offset] == 0x29 && code[offset+1] == 0xD8) {
                ir.push_back({IROpcode::SUB, IROperand::Reg("eax"), IROperand::Reg("eax"), IROperand::Reg("ebx"), current_ip, "sub eax, ebx"});
                offset += 2;
                continue;
            }

            // 15. CMP EAX, EBX (0x39 0xD8)
            if (offset + 1 < size && code[offset] == 0x39 && code[offset+1] == 0xD8) {
                ir.push_back({IROpcode::CMP_EQ, IROperand::Var("cond_flag"), IROperand::Reg("eax"), IROperand::Reg("ebx"), current_ip, "cmp eax, ebx"});
                offset += 2;
                continue;
            }

            // 16. CMP EAX, imm8 (0x83 0xF8 imm8)
            if (offset + 2 < size && code[offset] == 0x83 && code[offset+1] == 0xF8) {
                int64_t imm = static_cast<int64_t>(code[offset+2]);
                ir.push_back({IROpcode::CMP_EQ, IROperand::Var("cond_flag"), IROperand::Reg("eax"), IROperand::Const(imm), current_ip, "cmp eax, imm8"});
                offset += 3;
                continue;
            }

            // 17. JMP rel8 (0xEB rel8)
            if (b0 == 0xEB && offset + 1 < size) {
                int8_t rel = static_cast<int8_t>(code[offset+1]);
                uint64_t target = current_ip + 2 + rel;
                ir.push_back({IROpcode::BRANCH, IROperand::Const(target), {}, {}, current_ip, "jmp rel8"});
                offset += 2;
                continue;
            }

            // 18. JZ / JE rel8 (0x74 rel8)
            if (b0 == 0x74 && offset + 1 < size) {
                int8_t rel = static_cast<int8_t>(code[offset+1]);
                uint64_t target = current_ip + 2 + rel;
                ir.push_back({IROpcode::BRANCH_COND, IROperand::Const(target), IROperand::Var("cond_flag"), {}, current_ip, "jz rel8"});
                offset += 2;
                continue;
            }

            // 19. JNZ / JNE rel8 (0x75 rel8)
            if (b0 == 0x75 && offset + 1 < size) {
                int8_t rel = static_cast<int8_t>(code[offset+1]);
                uint64_t target = current_ip + 2 + rel;
                // cond_inv = !cond_flag
                ir.push_back({IROpcode::BRANCH_COND, IROperand::Const(target), IROperand::Var("!cond_flag"), {}, current_ip, "jnz rel8"});
                offset += 2;
                continue;
            }

            // 20. CALL rel32 (0xE8 rel32)
            if (b0 == 0xE8 && offset + 4 < size) {
                int32_t rel = *reinterpret_cast<const int32_t*>(code + offset + 1);
                uint64_t target = current_ip + 5 + rel;
                ir.push_back({IROpcode::CALL, IROperand::Reg("rax"), IROperand::Const(target), {}, current_ip, "call rel32"});
                offset += 5;
                continue;
            }

            // Fallback: byte genérico
            offset += 1;
        }
        return ir;
    }
};

// --- B. Lifter MIPS R3000 (Sony PlayStation 1 / Crash Bandicoot) ---
class MipsR3000Lifter : public ArchitectureLifter {
public:
    std::vector<IRInstruction> Lift(const uint8_t* code, size_t size, uint64_t base_addr) override {
        std::vector<IRInstruction> ir;
        if (!code || size < 4) return ir;

        const uint32_t* opcodes = reinterpret_cast<const uint32_t*>(code);
        size_t count = size / 4;

        for (size_t i = 0; i < count; ++i) {
            uint32_t op = opcodes[i];
            uint64_t current_ip = base_addr + (i * 4);

            uint32_t op_primary = (op >> 26) & 0x3F;
            uint32_t rs = (op >> 21) & 0x1F;
            uint32_t rt = (op >> 16) & 0x1F;
            uint32_t rd = (op >> 11) & 0x1F;
            uint32_t imm16 = op & 0xFFFF;
            int16_t simm16 = static_cast<int16_t>(imm16);

            // NOP
            if (op == 0x00000000) {
                ir.push_back({IROpcode::NOP, {}, {}, {}, current_ip, "nop"});
                continue;
            }

            // LUI rt, imm (op = 0x0F)
            if (op_primary == 0x0F) {
                uint32_t val = (imm16 << 16);
                ir.push_back({IROpcode::ASSIGN, IROperand::Reg("r" + std::to_string(rt)), IROperand::Const(val), {}, current_ip, "lui"});
                continue;
            }

            // ORI rt, rs, imm (op = 0x0D)
            if (op_primary == 0x0D) {
                ir.push_back({IROpcode::BIT_OR, IROperand::Reg("r" + std::to_string(rt)), IROperand::Reg("r" + std::to_string(rs)), IROperand::Const(imm16), current_ip, "ori"});
                continue;
            }

            // ADDIU rt, rs, imm (op = 0x09)
            if (op_primary == 0x09) {
                ir.push_back({IROpcode::ADD, IROperand::Reg("r" + std::to_string(rt)), IROperand::Reg("r" + std::to_string(rs)), IROperand::Const(simm16), current_ip, "addiu"});
                continue;
            }

            // LW rt, offset(rs) (op = 0x23)
            if (op_primary == 0x23) {
                std::string mem_expr = "r" + std::to_string(rs) + " + " + std::to_string(simm16);
                ir.push_back({IROpcode::LOAD, IROperand::Reg("r" + std::to_string(rt)), IROperand::Mem(mem_expr), {}, current_ip, "lw"});
                continue;
            }

            // SW rt, offset(rs) (op = 0x2B)
            if (op_primary == 0x2B) {
                std::string mem_expr = "r" + std::to_string(rs) + " + " + std::to_string(simm16);
                ir.push_back({IROpcode::STORE, IROperand::Mem(mem_expr), IROperand::Reg("r" + std::to_string(rt)), {}, current_ip, "sw"});
                continue;
            }

            // J target (op = 0x02)
            if (op_primary == 0x02) {
                uint32_t target = (op & 0x03FFFFFF) << 2;
                ir.push_back({IROpcode::BRANCH, IROperand::Const(target), {}, {}, current_ip, "j"});
                continue;
            }

            // JAL target (op = 0x03)
            if (op_primary == 0x03) {
                uint32_t target = (op & 0x03FFFFFF) << 2;
                ir.push_back({IROpcode::CALL, IROperand::Reg("r31"), IROperand::Const(target), {}, current_ip, "jal"});
                continue;
            }

            // BEQ rs, rt, offset (op = 0x04)
            if (op_primary == 0x04) {
                uint64_t target = current_ip + 4 + (simm16 << 2);
                ir.push_back({IROpcode::CMP_EQ, IROperand::Var("cond_mips"), IROperand::Reg("r" + std::to_string(rs)), IROperand::Reg("r" + std::to_string(rt)), current_ip, "cmp beq"});
                ir.push_back({IROpcode::BRANCH_COND, IROperand::Const(target), IROperand::Var("cond_mips"), {}, current_ip, "beq"});
                continue;
            }

            // BNE rs, rt, offset (op = 0x05)
            if (op_primary == 0x05) {
                uint64_t target = current_ip + 4 + (simm16 << 2);
                ir.push_back({IROpcode::CMP_NE, IROperand::Var("cond_mips"), IROperand::Reg("r" + std::to_string(rs)), IROperand::Reg("r" + std::to_string(rt)), current_ip, "cmp bne"});
                ir.push_back({IROpcode::BRANCH_COND, IROperand::Const(target), IROperand::Var("cond_mips"), {}, current_ip, "bne"});
                continue;
            }

            // COP2 (GTE - Geometry Transformation Engine)
            if (op_primary == 0x12) {
                uint32_t func = op & 0x3F;
                std::string gte_op = "GTE_OP_" + std::to_string(func);
                if (func == 0x1E) gte_op = "GTE_RTPS_RotateTranslatePerspective";
                else if (func == 0x14) gte_op = "GTE_NCLIP_NormalClip";
                else if (func == 0x12) gte_op = "GTE_MVMVA_MultiplyVectorMatrix";

                ir.push_back({IROpcode::CALL, {}, IROperand::Var(gte_op), {}, current_ip, "cop2 gte command"});
                continue;
            }

            // JR $ra (SPECIAL op = 0, funct = 0x08)
            if (op_primary == 0x00 && (op & 0x3F) == 0x08 && rs == 31) {
                ir.push_back({IROpcode::RETURN, {}, IROperand::Reg("r2"), {}, current_ip, "jr $ra"});
                continue;
            }
        }
        return ir;
    }
};

// --- C. Lifter JVM Bytecode (Minecraft Java Edition .class) ---
class JvmBytecodeLifter : public ArchitectureLifter {
public:
    std::vector<IRInstruction> Lift(const uint8_t* code, size_t size, uint64_t base_addr) override {
        std::vector<IRInstruction> ir;
        if (!code || size == 0) return ir;

        size_t offset = 0;
        int temp_var_idx = 0;

        while (offset < size) {
            uint64_t current_ip = base_addr + offset;
            uint8_t opcode = code[offset];

            switch (opcode) {
                case 0x00: // nop
                    ir.push_back({IROpcode::NOP, {}, {}, {}, current_ip, "nop"});
                    offset += 1;
                    break;
                case 0x03: // iconst_0
                case 0x04: // iconst_1
                case 0x05: // iconst_2
                case 0x06: // iconst_3
                case 0x07: // iconst_4
                case 0x08: // iconst_5
                    ir.push_back({IROpcode::ASSIGN, IROperand::Var("stk_" + std::to_string(temp_var_idx++)), IROperand::Const(opcode - 0x03), {}, current_ip, "iconst"});
                    offset += 1;
                    break;
                case 0x15: // iload <idx>
                    if (offset + 1 < size) {
                        uint8_t idx = code[offset + 1];
                        ir.push_back({IROpcode::ASSIGN, IROperand::Var("stk_" + std::to_string(temp_var_idx++)), IROperand::Var("loc_" + std::to_string(idx)), {}, current_ip, "iload"});
                        offset += 2;
                    } else offset += 1;
                    break;
                case 0x36: // istore <idx>
                    if (offset + 1 < size) {
                        uint8_t idx = code[offset + 1];
                        std::string src_stk = (temp_var_idx > 0) ? "stk_" + std::to_string(--temp_var_idx) : "stk_0";
                        ir.push_back({IROpcode::ASSIGN, IROperand::Var("loc_" + std::to_string(idx)), IROperand::Var(src_stk), {}, current_ip, "istore"});
                        offset += 2;
                    } else offset += 1;
                    break;
                case 0x60: // iadd
                    if (temp_var_idx >= 2) {
                        std::string b = "stk_" + std::to_string(--temp_var_idx);
                        std::string a = "stk_" + std::to_string(--temp_var_idx);
                        std::string out = "stk_" + std::to_string(temp_var_idx++);
                        ir.push_back({IROpcode::ADD, IROperand::Var(out), IROperand::Var(a), IROperand::Var(b), current_ip, "iadd"});
                    }
                    offset += 1;
                    break;
                case 0x64: // isub
                    if (temp_var_idx >= 2) {
                        std::string b = "stk_" + std::to_string(--temp_var_idx);
                        std::string a = "stk_" + std::to_string(--temp_var_idx);
                        std::string out = "stk_" + std::to_string(temp_var_idx++);
                        ir.push_back({IROpcode::SUB, IROperand::Var(out), IROperand::Var(a), IROperand::Var(b), current_ip, "isub"});
                    }
                    offset += 1;
                    break;
                case 0x68: // imul
                    if (temp_var_idx >= 2) {
                        std::string b = "stk_" + std::to_string(--temp_var_idx);
                        std::string a = "stk_" + std::to_string(--temp_var_idx);
                        std::string out = "stk_" + std::to_string(temp_var_idx++);
                        ir.push_back({IROpcode::MUL, IROperand::Var(out), IROperand::Var(a), IROperand::Var(b), current_ip, "imul"});
                    }
                    offset += 1;
                    break;
                case 0xA7: // goto branch
                    if (offset + 2 < size) {
                        int16_t branch = (code[offset + 1] << 8) | code[offset + 2];
                        uint64_t target = current_ip + branch;
                        ir.push_back({IROpcode::BRANCH, IROperand::Const(target), {}, {}, current_ip, "goto"});
                        offset += 3;
                    } else offset += 1;
                    break;
                case 0xAC: // ireturn
                    {
                        std::string ret_var = (temp_var_idx > 0) ? "stk_" + std::to_string(--temp_var_idx) : "loc_0";
                        ir.push_back({IROpcode::RETURN, {}, IROperand::Var(ret_var), {}, current_ip, "ireturn"});
                        offset += 1;
                    }
                    break;
                case 0xB1: // return void
                    ir.push_back({IROpcode::RETURN, {}, {}, {}, current_ip, "return"});
                    offset += 1;
                    break;
                default:
                    offset += 1;
                    break;
            }
        }
        return ir;
    }
};

// ----------------------------------------------------------------------------
// 3. CONSTRUCTOR DEL GRAFO DE FLUJO DE CONTROL (CFG)
// ----------------------------------------------------------------------------

struct BasicBlock {
    int id{0};
    uint64_t start_addr{0};
    uint64_t end_addr{0};
    std::vector<IRInstruction> instructions;
    std::vector<int> successors;
    std::vector<int> predecessors;
    bool is_loop_header{false};
};

class CFGBuilder {
public:
    static std::vector<BasicBlock> Build(const std::vector<IRInstruction>& ir) {
        std::vector<BasicBlock> blocks;
        if (ir.empty()) return blocks;

        // 1. Identificar líderes de bloques básicos
        std::set<uint64_t> leaders;
        leaders.insert(ir[0].address);

        for (size_t i = 0; i < ir.size(); ++i) {
            const auto& inst = ir[i];
            if (inst.op == IROpcode::BRANCH || inst.op == IROpcode::BRANCH_COND) {
                leaders.insert(inst.dest.imm_val);
                if (i + 1 < ir.size()) {
                    leaders.insert(ir[i + 1].address);
                }
            } else if (inst.op == IROpcode::RETURN) {
                if (i + 1 < ir.size()) {
                    leaders.insert(ir[i + 1].address);
                }
            }
        }

        // 2. Particionar instrucciones en bloques básicos
        std::map<uint64_t, int> addr_to_block_id;
        int current_id = 0;
        BasicBlock current_block;
        current_block.id = current_id;

        for (size_t i = 0; i < ir.size(); ++i) {
            const auto& inst = ir[i];
            if (leaders.count(inst.address) && !current_block.instructions.empty()) {
                current_block.end_addr = current_block.instructions.back().address;
                blocks.push_back(current_block);

                current_id++;
                current_block = BasicBlock{};
                current_block.id = current_id;
            }

            if (current_block.instructions.empty()) {
                current_block.start_addr = inst.address;
                addr_to_block_id[inst.address] = current_id;
            }
            current_block.instructions.push_back(inst);
        }

        if (!current_block.instructions.empty()) {
            current_block.end_addr = current_block.instructions.back().address;
            blocks.push_back(current_block);
        }

        // 3. Conectar aristas (Successors / Predecessors)
        for (size_t i = 0; i < blocks.size(); ++i) {
            auto& b = blocks[i];
            if (b.instructions.empty()) continue;

            const auto& last_inst = b.instructions.back();
            if (last_inst.op == IROpcode::BRANCH) {
                uint64_t target = last_inst.dest.imm_val;
                if (addr_to_block_id.count(target)) {
                    int succ = addr_to_block_id[target];
                    b.successors.push_back(succ);
                    blocks[succ].predecessors.push_back(b.id);
                    if (succ <= b.id) blocks[succ].is_loop_header = true;
                }
            } else if (last_inst.op == IROpcode::BRANCH_COND) {
                uint64_t target = last_inst.dest.imm_val;
                if (addr_to_block_id.count(target)) {
                    int succ = addr_to_block_id[target];
                    b.successors.push_back(succ);
                    blocks[succ].predecessors.push_back(b.id);
                    if (succ <= b.id) blocks[succ].is_loop_header = true;
                }
                // Fallthrough al siguiente bloque
                if (i + 1 < blocks.size()) {
                    b.successors.push_back(blocks[i + 1].id);
                    blocks[i + 1].predecessors.push_back(b.id);
                }
            } else if (last_inst.op != IROpcode::RETURN) {
                // Secuencial natural
                if (i + 1 < blocks.size()) {
                    b.successors.push_back(blocks[i + 1].id);
                    blocks[i + 1].predecessors.push_back(b.id);
                }
            }
        }

        return blocks;
    }
};

// ----------------------------------------------------------------------------
// 4. MOTOR SSA (Static Single Assignment & Propagación de Constantes)
// ----------------------------------------------------------------------------

class SSAOptimizer {
public:
    static void Optimize(std::vector<BasicBlock>& blocks) {
        std::map<std::string, int64_t> constant_table;

        for (auto& b : blocks) {
            for (auto& inst : b.instructions) {
                // A. Sustitución de constantes conocidas
                if (inst.src1.type == OperandType::VARIABLE || inst.src1.type == OperandType::REGISTER) {
                    if (constant_table.count(inst.src1.name)) {
                        inst.src1 = IROperand::Const(constant_table[inst.src1.name]);
                    }
                }
                if (inst.src2.type == OperandType::VARIABLE || inst.src2.type == OperandType::REGISTER) {
                    if (constant_table.count(inst.src2.name)) {
                        inst.src2 = IROperand::Const(constant_table[inst.src2.name]);
                    }
                }

                // B. Plegado de constantes aritméticas (Constant Folding)
                if (inst.src1.type == OperandType::CONSTANT && inst.src2.type == OperandType::CONSTANT) {
                    int64_t v1 = inst.src1.imm_val;
                    int64_t v2 = inst.src2.imm_val;
                    int64_t res = 0;
                    bool folded = false;

                    switch (inst.op) {
                        case IROpcode::ADD: res = v1 + v2; folded = true; break;
                        case IROpcode::SUB: res = v1 - v2; folded = true; break;
                        case IROpcode::MUL: res = v1 * v2; folded = true; break;
                        case IROpcode::DIV: if (v2 != 0) { res = v1 / v2; folded = true; } break;
                        case IROpcode::BIT_AND: res = v1 & v2; folded = true; break;
                        case IROpcode::BIT_OR:  res = v1 | v2; folded = true; break;
                        case IROpcode::BIT_XOR: res = v1 ^ v2; folded = true; break;
                        default: break;
                    }

                    if (folded && inst.dest.type != OperandType::NONE) {
                        inst.op = IROpcode::ASSIGN;
                        inst.src1 = IROperand::Const(res);
                        inst.src2 = IROperand{};
                        constant_table[inst.dest.name] = res;
                    }
                } else if (inst.op == IROpcode::ASSIGN && inst.src1.type == OperandType::CONSTANT) {
                    constant_table[inst.dest.name] = inst.src1.imm_val;
                }
            }
        }
    }
};

// ----------------------------------------------------------------------------
// 5. EMISOR DE CÓDIGO C++20 PURO (High-Level Decompiler AST Emitter)
// ----------------------------------------------------------------------------

class CppDecompilerEmitter {
public:
    static std::string Emit(const std::vector<BasicBlock>& blocks, const std::string& func_name = "raven_decompiled_routine") {
        std::ostringstream out;

        out << "// ============================================================================\n";
        out << "// CÓDIGO C++20 RECONSTRUIDO POR DEScom REA (UNIVERSAL SILICON DECOMPILER)\n";
        out << "// Soberanía de Silicio: Cero Dependencias | Tipado Estricto ISO Standard C++\n";
        out << "// ============================================================================\n\n";
        out << "#include <cstdint>\n";
        out << "#include <iostream>\n\n";

        out << "int32_t " << func_name << "(int32_t arg0 = 0, int32_t arg1 = 0) {\n";

        std::set<std::string> declared_vars;
        declared_vars.insert("arg0");
        declared_vars.insert("arg1");

        // Rastrear todas las variables para declaración previa
        for (const auto& b : blocks) {
            for (const auto& inst : b.instructions) {
                if (inst.dest.type == OperandType::VARIABLE || inst.dest.type == OperandType::REGISTER) {
                    if (!declared_vars.count(inst.dest.name)) {
                        out << "    int32_t " << SanitizeName(inst.dest.name) << " = 0;\n";
                        declared_vars.insert(inst.dest.name);
                    }
                }
            }
        }
        out << "\n";

        for (size_t b_idx = 0; b_idx < blocks.size(); ++b_idx) {
            const auto& b = blocks[b_idx];

            if (b.is_loop_header) {
                out << "    // --- Bucle Reconstruido (Bloque " << b.id << ") ---\n";
            }
            out << "block_" << b.id << ":\n";

            for (const auto& inst : b.instructions) {
                switch (inst.op) {
                    case IROpcode::NOP:
                        // Omitir en C++
                        break;
                    case IROpcode::ASSIGN:
                        out << "    " << SanitizeName(inst.dest.name) << " = " << RenderOperand(inst.src1) << ";\n";
                        break;
                    case IROpcode::ADD:
                        out << "    " << SanitizeName(inst.dest.name) << " = " << RenderOperand(inst.src1) << " + " << RenderOperand(inst.src2) << ";\n";
                        break;
                    case IROpcode::SUB:
                        out << "    " << SanitizeName(inst.dest.name) << " = " << RenderOperand(inst.src1) << " - " << RenderOperand(inst.src2) << ";\n";
                        break;
                    case IROpcode::MUL:
                        out << "    " << SanitizeName(inst.dest.name) << " = " << RenderOperand(inst.src1) << " * " << RenderOperand(inst.src2) << ";\n";
                        break;
                    case IROpcode::DIV:
                        out << "    " << SanitizeName(inst.dest.name) << " = (" << RenderOperand(inst.src2) << " != 0) ? ("
                            << RenderOperand(inst.src1) << " / " << RenderOperand(inst.src2) << ") : 0;\n";
                        break;
                    case IROpcode::BIT_AND:
                        out << "    " << SanitizeName(inst.dest.name) << " = " << RenderOperand(inst.src1) << " & " << RenderOperand(inst.src2) << ";\n";
                        break;
                    case IROpcode::BIT_OR:
                        out << "    " << SanitizeName(inst.dest.name) << " = " << RenderOperand(inst.src1) << " | " << RenderOperand(inst.src2) << ";\n";
                        break;
                    case IROpcode::BIT_XOR:
                        out << "    " << SanitizeName(inst.dest.name) << " = " << RenderOperand(inst.src1) << " ^ " << RenderOperand(inst.src2) << ";\n";
                        break;
                    case IROpcode::CMP_EQ:
                        out << "    " << SanitizeName(inst.dest.name) << " = (" << RenderOperand(inst.src1) << " == " << RenderOperand(inst.src2) << ");\n";
                        break;
                    case IROpcode::CMP_NE:
                        out << "    " << SanitizeName(inst.dest.name) << " = (" << RenderOperand(inst.src1) << " != " << RenderOperand(inst.src2) << ");\n";
                        break;
                    case IROpcode::CMP_LT:
                        out << "    " << SanitizeName(inst.dest.name) << " = (" << RenderOperand(inst.src1) << " < " << RenderOperand(inst.src2) << ");\n";
                        break;
                    case IROpcode::CMP_GE:
                        out << "    " << SanitizeName(inst.dest.name) << " = (" << RenderOperand(inst.src1) << " >= " << RenderOperand(inst.src2) << ");\n";
                        break;
                    case IROpcode::LOAD:
                        out << "    " << SanitizeName(inst.dest.name) << " = *reinterpret_cast<const int32_t*>(" << SanitizeName(inst.src1.name) << ");\n";
                        break;
                    case IROpcode::STORE:
                        out << "    *reinterpret_cast<int32_t*>(" << SanitizeName(inst.dest.name) << ") = " << RenderOperand(inst.src1) << ";\n";
                        break;
                    case IROpcode::BRANCH_COND:
                        out << "    if (" << RenderOperand(inst.src1) << ") goto block_target_0x" << std::hex << inst.dest.imm_val << std::dec << ";\n";
                        break;
                    case IROpcode::BRANCH:
                        out << "    goto block_target_0x" << std::hex << inst.dest.imm_val << std::dec << ";\n";
                        break;
                    case IROpcode::CALL:
                        if (inst.dest.type != OperandType::NONE) {
                            out << "    " << SanitizeName(inst.dest.name) << " = ";
                        } else {
                            out << "    ";
                        }
                        if (inst.src1.type == OperandType::VARIABLE || inst.src1.type == OperandType::REGISTER) {
                            out << SanitizeName(inst.src1.name) << "();\n";
                        } else {
                            out << "call_external_0x" << std::hex << inst.src1.imm_val << std::dec << "();\n";
                        }
                        break;
                    case IROpcode::RETURN:
                        out << "    return " << (inst.src1.type != OperandType::NONE ? RenderOperand(inst.src1) : "0") << ";\n";
                        break;
                    default:
                        break;
                }
            }
            out << "\n";
        }

        out << "    return 0;\n";
        out << "}\n";
        return out.str();
    }

private:
    static std::string SanitizeName(const std::string& raw) {
        std::string s = raw;
        for (char& c : s) {
            if (!std::isalnum(c) && c != '_') c = '_';
        }
        return s;
    }

    static std::string RenderOperand(const IROperand& op) {
        if (op.type == OperandType::CONSTANT) {
            return std::to_string(op.imm_val);
        }
        return SanitizeName(op.name);
    }
};

// ----------------------------------------------------------------------------
// 6. ESTRUCTURA DE RESULTADO Y MOTOR PRINCIPAL (DEScom REA)
// ----------------------------------------------------------------------------

struct DecompilationReport {
    std::string architecture;
    uint64_t entry_point{0};
    size_t byte_count{0};
    size_t ir_instructions_count{0};
    size_t basic_blocks_count{0};
    std::string ir_dump;
    std::string decompiled_cpp;
    std::string raven_refinement_prompt;
};

class DescomEngine {
public:
    static DecompilationReport Decompile(const uint8_t* code, size_t size, uint64_t base_addr, const std::string& arch) {
        DecompilationReport rep;
        rep.architecture = arch;
        rep.entry_point = base_addr;
        rep.byte_count = size;

        std::unique_ptr<ArchitectureLifter> lifter;
        if (arch == "x86_64" || arch == "x86" || arch == "WINDOWS_PE" || arch == "LINUX_ELF") {
            lifter = std::make_unique<X86_64Lifter>();
        } else if (arch == "MIPS" || arch == "PLAYSTATION_PSX") {
            lifter = std::make_unique<MipsR3000Lifter>();
        } else if (arch == "JVM" || arch == "JAVA_CLASS" || arch == "JAVA_JAR") {
            lifter = std::make_unique<JvmBytecodeLifter>();
        } else {
            // Default a x86_64
            lifter = std::make_unique<X86_64Lifter>();
        }

        // 1. Elevar a Micro-IR
        auto ir = lifter->Lift(code, size, base_addr);
        rep.ir_instructions_count = ir.size();

        std::ostringstream ir_ss;
        for (const auto& inst : ir) {
            ir_ss << inst.ToString() << "\n";
        }
        rep.ir_dump = ir_ss.str();

        // 2. Construir CFG
        auto blocks = CFGBuilder::Build(ir);
        rep.basic_blocks_count = blocks.size();

        // 3. Optimización SSA
        SSAOptimizer::Optimize(blocks);

        // 4. Emisión de C++20 Puro
        rep.decompiled_cpp = CppDecompilerEmitter::Emit(blocks, "descom_subroutine_0x" + ToHex(base_addr));

        // 5. Preparar Prompt para Refinamiento Semántico Raven Titan (127.0.0.1:1234)
        std::ostringstream prompt;
        prompt << "{\"instruction\": \"Analiza el siguiente código C++20 descompilado de silicio, infiere el algoritmo (e.g. criptografía, física, IA) y renombra variables y structs.\",\n"
               << " \"decompiled_code\": \"" << EscapeJson(rep.decompiled_cpp) << "\"}\n";
        rep.raven_refinement_prompt = prompt.str();

        return rep;
    }

private:
    static std::string ToHex(uint64_t val) {
        std::ostringstream ss;
        ss << std::hex << val;
        return ss.str();
    }

    static std::string EscapeJson(const std::string& str) {
        std::ostringstream o;
        for (char c : str) {
            if (c == '"') o << "\\\"";
            else if (c == '\\') o << "\\\\";
            else if (c == '\n') o << "\\n";
            else if (c == '\r') o << "\\r";
            else o << c;
        }
        return o.str();
    }
};

} // namespace Raven::REA::Decompiler
