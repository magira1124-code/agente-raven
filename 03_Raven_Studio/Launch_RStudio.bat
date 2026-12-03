@echo off
title RStudio Titan Core - NirvenLabs
color 0b

echo ========================================================
echo   INICIANDO RSTUDIO TITAN CORE (MOTOR NEURAL SOBERANO)
echo ========================================================
echo.

echo [*] Verificando NirvenEngineD Titan Core V5 en puerto 5052...
powershell -NoProfile -Command "try { $t = Invoke-RestMethod -Uri 'http://127.0.0.1:5052/health' -TimeoutSec 1 } catch { $node = 'node.exe'; if (-not (Test-Path $node)) { $node = 'node' }; Start-Process -FilePath $node -ArgumentList '\"%~dp0..\06_Data_Engine\NirvenEngineD\nirven_engine_d.js\"' -WindowStyle Hidden }"

echo [*] Verificando Raven Alpha & Beta en puertos 4242 y 4243...
powershell -NoProfile -Command "try { $t = Invoke-RestMethod -Uri 'http://127.0.0.1:4242/health' -TimeoutSec 1 } catch { $node = 'node.exe'; if (-not (Test-Path $node)) { $node = 'node' }; Start-Process -FilePath $node -ArgumentList '\"%~dp0..\06_Data_Engine\raven_local_server.js\"' -WindowStyle Hidden }"

echo [*] Desplegando interfaz grafica RStudio Titan...

if exist "%~dp0RStudio_Core.ps1" (
    start "" powershell.exe -ExecutionPolicy Bypass -File "%~dp0RStudio_Core.ps1"
) else if exist "%APPDATA%\RavenOS\RStudio_Core.ps1" (
    start "" powershell.exe -ExecutionPolicy Bypass -File "%APPDATA%\RavenOS\RStudio_Core.ps1"
) else if exist "./03_Raven_Studio\RStudio_Core.ps1" (
    start "" powershell.exe -ExecutionPolicy Bypass -File "./03_Raven_Studio\RStudio_Core.ps1"
)

exit /b 0
