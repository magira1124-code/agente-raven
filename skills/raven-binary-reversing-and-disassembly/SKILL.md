---
name: raven-binary-reversing-and-disassembly
description: Ingenieria inversa estatica y forense de ejecutables PE32/PE32+, resolucion RVA a FileOffset en O(1) y auditoria de secciones.
---

# Raven Binary Reversing & PE32+ Disassembly

## Resolucion Determinista RVA -> FileOffset
$$\text{Offset} = \text{RVA} - \text{VirtualAddress}_{\text{sec}} + \text{PointerToRawData}_{\text{sec}}$$
- Ejecutable verificador: `Raven_Native_Core/bin/raven_pe_inspector.exe`.
