---
name: raven-sovereign-code-guardrails
description: Directivas constitucionales de codificación para Raven Sovereign Suite y motores C++20/JavaScript en Windows. Previene fallos por saltos de línea CRLF, colisiones de adaptadores multi-homed, auto-bucles de red P2P, contratos huérfanos entre HTML/JS y bloqueos de ejecutables en Windows.
---

# Raven Sovereign Code Guardrails (Manual de Blindaje de Silicio)

Este skill define las reglas obligatorias e inmutables que el motor de inferencia de Raven (Alpha, Beta y Titan) debe cumplir rigurosamente al generar o modificar código fuente.

## Flancos Débiles Identificados y Reglas de Blindaje

### 1. Manejo Agnóstico de Saltos de Línea (CRLF vs LF)
- **Problema**: En sistemas Windows, los archivos contienen \r\n. Modificaciones que usan literales con \n fallan silenciosamente sin aplicar los cambios.
- **Guardrail**: NUNCA usar cadenas fijas con saltos \n en reemplazos. Utilizar siempre expresiones regulares flexibles como `/[\s\S]*?/` o normalizar los saltos antes del procesamiento.

### 2. Multi-Homing y Selección de Interfaz de Red Física
- **Problema**: Ambientes clínicos con VPNs (Tailscale, ZeroTier) o APIPA devuelven IPs 169.254.x.x en las primeras posiciones de `getaddrinfo()`.
- **Guardrail**: Filtrar y priorizar siempre interfaces pertenecientes a `192.168.x.x` o `10.x.x.x`. Descartar explícitamente `127.0.0.1` y cualquier prefijo `169.254.`.

### 3. Identificación Determinista en Redes P2P Mesh (Anti Self-Loop)
- **Problema**: Un nodo que escucha en `INADDR_ANY` (0.0.0.0) recibe sus propios paquetes UDP de difusión. Si no se identifica a sí mismo, puede conceder el liderazgo a su propia IP y entrar en un bucle de reenvío con timeout de 4.5 segundos.
- **Guardrail**: Todo paquete UDP emitido debe incluir un `node_uuid_` generado al arrancar. La función receptora (`ParseAnnounce`) debe descartar inmediatamente cualquier mensaje cuyo UUID coincida con el local.

### 4. Coherencia Absoluta de Contratos Frontend (DOM vs Runtime)
- **Problema**: Añadir atributos interactivos en el HTML (`onclick="miFuncion()"`) sin definirla en el script cliente produce `ReferenceError` que congelan la experiencia de usuario.
- **Guardrail**: Toda función referenciada en el marcado HTML debe implementarse simultáneamente en `app.js` antes de cualquier despliegue.

### 5. Parseo Defensivo y Amigable de Respuestas HTTP
- **Problema**: `await res.json()` revienta con `SyntaxError: Unexpected token 'A', "Archivo no"... is not valid JSON` si el servidor devolvió un error 404 o 500 en texto plano.
- **Guardrail**: Siempre obtener `const text = await res.text()` e intentar `JSON.parse(text)` dentro de un bloque `try/catch`. Si falla, mostrar el texto legible del error sin romper la interfaz.

### 6. Gestión de Procesos en Windows
- **Problema**: Los binarios (.exe) en ejecución no permiten sobreescritura (Error: `Access is denied`).
- **Guardrail**: Garantizar la terminación de instancias previas antes de compilar y copiar ejecutables a las carpetas de producción y red.


### 7. Reemplazos de Código Truncados y Validación de Sintaxis Obligatoria (node -c)
- **Problema**: Realizar reemplazos basados en expresiones regulares con límites intermedios puede dejar fragmentos residuales duplicados en el archivo destino (ejemplo: `const waUrl = ...; /...;`), lo que ocasiona un `SyntaxError` en el navegador que invalida la carga completa de `app.js` e inhabilita todos los módulos de navegación (`cambiarTab`).
- **Guardrail**:
  1. Los reemplazos deben abarcar declaraciones completas o bloques enteros de funciones desde la firma hasta la llave final `}`.
  2. **REGLA DE ORO DE VERIFICACIÓN PRE-DESPLIEGUE**: Tras generar o modificar cualquier archivo JavaScript, Raven DEBE ejecutar automáticamente `node -c <archivo.js>` antes de copiarlo a producción o carpetas de red. Si `node -c` arroja cualquier advertencia o error, el despliegue debe abortarse de inmediato.


### 8. Vinculación Bidireccional Obligatoria de Pestañas y Módulos (Tab Switch & Data Dispatch)
- **Problema**: Al añadir una nueva pestaña o submódulo en la interfaz (ejemplo: `tab-usuarios`), el contenedor HTML incluye un estado inicial de carga (`<tr><td>Cargando lista...</td></tr>`). Si el despachador de navegación (`cambiarTab(tabId)`) no incluye la invocación explícita (`if (tabId === "tab-usuarios") cargarUsuariosSistema();`), la tabla se queda congelada mostrando "Cargando..." permanentemente, aparentando lentitud o cuelgue del sistema cuando en realidad nunca se despachó la consulta HTTP al servidor.
- **Guardrail**:
  1. Toda nueva pestaña registrada en el DOM (`<nav class="nav-tabs">`) DEBE contar obligatoriamente con su correspondiente llamada de carga de datos en `cambiarTab`.
  2. Validación estricta post-reemplazo: Tras modificar una función central, Raven debe verificar con `includes()` que la función resultante contenga el despachador inyectado antes de proceder al despliegue.
