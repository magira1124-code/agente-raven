# ============================================================================
# NIRVEN LABS - SCRIPT EJECUTOR DEL PROTOCOLO PRE-VUELO HOSTIL
# Sello de Integridad: 0x4E495256454E
# ============================================================================

$ErrorActionPreference = "Stop"
Write-Host "===============================================================================" -ForegroundColor Cyan
Write-Host " INICIANDO AUDITORIA HOSTIL PRE-VUELO EN SILICIO (5 GATES)..." -ForegroundColor Cyan
Write-Host "===============================================================================" -ForegroundColor Cyan

Set-Location "./Raven_Native_Core"

# Ejecutar el binario de certificacion pre-vuelo compilado en C++20
$auditorBin = ".\bin\raven_preflight_auditor.exe"
if (-not (Test-Path $auditorBin)) {
    Write-Host "[*] Compilando auditor pre-vuelo nativo..." -ForegroundColor Yellow
    clang++ -std=c++20 -O3 -mavx2 -Iinclude -I"./01_Arena_y_Cerebro" tools\raven_preflight_auditor.cpp bin\SovereignDualNNUE.o bin\sf_*.o -lpthread -o bin\raven_preflight_auditor.exe
}

& $auditorBin
if ($LASTEXITCODE -eq 0) {
    Write-Host "`n[+] CERTIFICACION SOBERANA OBTENIDA: Todo informe y commit es formalmente consistente." -ForegroundColor Green
} else {
    Write-Host "`n[!] ALERTA: La auditoria pre-vuelo fallo. Prohibido reportar o persistir sin corregir." -ForegroundColor Red
    exit 1
}
