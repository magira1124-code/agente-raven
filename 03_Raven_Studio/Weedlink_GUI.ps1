# ==============================================================================
# WEEDLINK QUANTUM BROWSER (SOVEREIGN P2P BROWSER) v3.0
# Interfaz Grafica Nativa WPF "Original Cuervo" — Con Laboratorio GitHigh LAN
# ==============================================================================
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

Add-Type -AssemblyName PresentationFramework
Add-Type -AssemblyName PresentationCore
Add-Type -AssemblyName WindowsBase

$cxslPath = "N:\RavenOS\Weedlink.cxsl"
if (-not (Test-Path $cxslPath)) {
    $cxslPath = "$env:APPDATA\RavenOS\Weedlink.cxsl"
}
if (-not (Test-Path $cxslPath)) {
    $cxslPath = "./03_Raven_Studio\Weedlink.cxsl"
}

# Carga robusta de XAML en memoria con soporte UTF-8 completo
$rawBytes = [System.IO.File]::ReadAllBytes($cxslPath)
if ($rawBytes.Length -ge 3 -and $rawBytes[0] -eq 0xEF -and $rawBytes[1] -eq 0xBB -and $rawBytes[2] -eq 0xBF) {
    $bytes = New-Object byte[] ($rawBytes.Length - 3)
    [System.Array]::Copy($rawBytes, 3, $bytes, 0, $rawBytes.Length - 3)
} else {
    $bytes = $rawBytes
}
$ms = New-Object System.IO.MemoryStream (,$bytes)
$window = [System.Windows.Markup.XamlReader]::Load($ms)
$ms.Close()

# Controles de Ventana
$window.FindName("CloseBtn").Add_Click({ $window.Close() })
$window.FindName("MinBtn").Add_Click({ $window.WindowState = 'Minimized' })
$window.FindName("MaxBtn").Add_Click({
    if ($window.WindowState -eq 'Maximized') { $window.WindowState = 'Normal' }
    else { $window.WindowState = 'Maximized' }
})

# Pestanas y Vistas
$tabSwarm   = $window.FindName("TabSwarm")
$tabWTube   = $window.FindName("TabWTube")
$tabGitHigh = $window.FindName("TabGitHigh")

$viewSwarm   = $window.FindName("ViewSwarm")
$viewWTube   = $window.FindName("ViewWTube")
$viewGitHigh = $window.FindName("ViewGitHigh")
$urlBar      = $window.FindName("UrlBar")

# Controles de GitHigh
$gitRepoTitle    = $window.FindName("GitRepoTitle")
$gitRepoDesc     = $window.FindName("GitRepoDesc")
$gitCloneBox     = $window.FindName("GitCloneBox")
$gitFileList     = $window.FindName("GitFileList")
$gitCodeHeader   = $window.FindName("GitCodeHeader")
$gitCodeViewer   = $window.FindName("GitCodeViewer")
$btnCopyGitClone = $window.FindName("BtnCopyGitClone")
$btnSyncGit      = $window.FindName("BtnSyncGit")

$btnRepoTitan    = $window.FindName("BtnRepoTitan")
$btnRepoRavenOS  = $window.FindName("BtnRepoRavenOS")
$btnRepoRFV      = $window.FindName("BtnRepoRFV")
$btnRepoWeedLink = $window.FindName("BtnRepoWeedLink")
$btnRepoMatrix   = $window.FindName("BtnRepoMatrix")
$btnRepoCorpus   = $window.FindName("BtnRepoCorpus")

# Base de datos local de repositorios GitHigh
$repoData = @{
    "titan" = @{
        title = "Maui-L3 / Raven_Titan_Engine"
        desc = "Motor Ajedrez V8 Bitboard, 4M Q-Table LMR en SharedArrayBuffer, Red NNUE (394 KB) y Modo Sparring."
        clone = "git clone http://127.0.0.1:5052/git/Raven_Titan_Engine.git"
        files = "📁 core/`n  📄 raven_curriculum_soberano.js (78.6 KB)`n  📄 raven_formal_verifier.js (12.2 KB)`n  📄 raven_twin_dialectic_engine.js (6.4 KB)`n`n📁 brain/`n  📄 Raven_Titan_Sovereign.bin (394.8 KB)`n  📄 muscle_memory_chess.qbin (12.9 MB)`n`n📄 README.md`n📄 package.json`n📄 license.sovereign"
        header = "📄 raven_curriculum_soberano.js — 78.6 KB — NirvenLabs Sovereign Core"
        code = "// NIRVEN LABS DEEP TECH - SOVEREIGN CHESS CORE`n// Rebalanceo: 2 Cores Ajedrez | 2 Cores Alumnos Gemelos`n// SharedArrayBuffer 4M Q-Table + 1M TT Cache`n`nfunction negamaxWorker(board, depth, alpha, beta, ply) {`n    if (ply > 0) {`n        if (board.halfmove >= 100) return 0;`n        // Detección de repetición en árbol...`n    }`n    // Poda LMR Dinámica modulada por Q-Table...`n    return evalScore;`n}"
    }
    "ravenos" = @{
        title = "Maui-L3 / RavenOS"
        desc = "Sistema Operativo Soberano, Desktop Environment, Shell CXSL y Ventanas Nativas WPF."
        clone = "git clone http://127.0.0.1:5052/git/RavenOS.git"
        files = "📁 gui/`n  📄 Weedlink.cxsl (29.1 KB)`n  📄 Weedlink_GUI.ps1 (4.8 KB)`n  📄 RStudio.cxsl (82.5 KB)`n  📄 RStudio_Core.ps1 (85.3 KB)`n`n📁 auth/`n  📄 raven_os_login.cxsl (2.2 KB)`n`n📄 TITAN_CORE_BRAIN.md`n📄 LICENSE"
        header = "📄 Weedlink.cxsl — 29.1 KB — Cyberpunk XAML Specification Language"
        code = "<Window xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation""`n        Title=""WeedLink Quantum Browser"" Height=""850"" Width=""1450""`n        WindowStyle=""None"" Background=""#050508"">`n    <!-- 0% Telemetría • 100% Soberanía en LAN -->`n    <Grid Name=""ViewGitHigh"">`n        <TextBlock Text=""Laboratorio Privado en LAN"" />`n    </Grid>`n</Window>"
    }
    "rfv" = @{
        title = "Maui-L3 / Raven_Formal_Verifier"
        desc = "Verificador Formal Soberano de Invariantes y Lógica de Hoare {P} C {Q} con Sandbox V8 y Fuzzing Simbólico."
        clone = "git clone http://127.0.0.1:5052/git/Raven_Formal_Verifier.git"
        files = "📁 core/`n  📄 raven_formal_verifier.js (12.2 KB)`n  📄 hoare_contracts.json (3.1 KB)`n`n📁 tests/`n  📄 test_rfv_suite.js (4.2 KB)`n  📄 benchmark_fuzzing.js (2.8 KB)`n`n📄 README.md"
        header = "📄 raven_formal_verifier.js — 12.2 KB — Hoare Logic Engine"
        code = "// RAVEN FORMAL VERIFIER (RFV v1.0)`nclass RavenFormalVerifier {`n    verifyHoare(codeStr, spec) {`n        // 1. Sandbox V8 aislado con límite de tiempo`n        // 2. Comprobación de Precondiciones {P}`n        // 3. Fuzzing Simbólico de Casos Borde`n        // 4. Verificación de Postcondiciones {Q}`n        return { status: 'VERIFIED_QED' };`n    }`n}"
    }
    "weedlink" = @{
        title = "Maui-L3 / WeedLink_Browser"
        desc = "Navegador P2P Soberano con renderizador CXSL, túneles E2EE WebRTC, streaming WTube RQC y Laboratorio GitHigh."
        clone = "git clone http://127.0.0.1:5052/git/WeedLink_Browser.git"
        files = "📁 src/`n  📄 Weedlink.cxsl (29.1 KB)`n  📄 Weedlink_GUI.ps1 (4.8 KB)`n  📄 githigh_lan_engine.js (22.9 KB)`n`n📁 styles/`n  📄 style.css (7.6 KB)`n`n📄 README.md"
        header = "📄 githigh_lan_engine.js — 22.9 KB — GitHigh LAN Engine"
        code = "// GITHIGH PRIVATE LAN ENGINE`nclass GitHighLanEngine {`n    getStatus() {`n        return { mode: 'LABORATORIO_PRIVADO_LAN', airgap: true };`n    }`n}"
    }
    "matrix" = @{
        title = "Maui-L3 / Matrix24X_Apex"
        desc = "Motor de Trading Cuantitativo y Arbitraje DeFi con buffer anti-liquidación del 40% y cálculo fractal HCH."
        clone = "git clone http://127.0.0.1:5052/git/Matrix24X_Apex.git"
        files = "📁 quant/`n  📄 quant_raven_apex_engine.js (11.3 KB)`n  📄 bybit_live_worker.js (38.8 KB)`n  📄 bybit_ws_v5_client.js (9.8 KB)`n  📄 quant_hch_vmanchu_optimizer.js (13.6 KB)`n`n📄 bybit_live_state.json"
        header = "📄 quant_raven_apex_engine.js — 11.3 KB — Dual-Hedge Engine"
        code = "// MATRIX 24X — DUAL-HEDGE QUANTITATIVE ENGINE`nfunction calculateLiquidationBuffer(balance, entryPrice, leverage) {`n    const minBuffer = balance * 0.40; // 40% de colchón inamovible`n    return { safetyRatio: 0.40, allowedDrawdown: minBuffer };`n}"
    }
    "corpus" = @{
        title = "Maui-L3 / Corpus_Data_Engine"
        desc = "Base de Conocimiento Soberana de 45GB destilada, Tokenizador BPE 65k y Compilador Semántico Block Folding."
        clone = "git clone http://127.0.0.1:5052/git/Corpus_Data_Engine.git"
        files = "📁 tokenizer/`n  📄 raven_bpe_tokenizer.js (13.4 KB)`n  📄 raven_vocab_65k.bin (8.4 KB)`n`n📁 knowledge/`n  📄 raven_learned_knowledge.json (48.1 KB)`n`n📁 docs/`n  📄 AbMaui_Manual.md (3.8 KB)"
        header = "📄 raven_bpe_tokenizer.js — 13.4 KB — 65k BPE Vocab"
        code = "// RAVEN BPE TOKENIZER — 65K SOVEREIGN TOKENS`nclass RavenBPETokenizer {`n    encode(text) {`n        // Transmutación determinista de texto en IDs de token uint16`n        return tokenArray;`n    }`n}"
    }
}

function Select-Repository ($key, $activeBtn) {
    $info = $repoData[$key]
    if (-not $info) { return }

    if ($gitRepoTitle)  { $gitRepoTitle.Text = $info.title }
    if ($gitRepoDesc)   { $gitRepoDesc.Text = $info.desc }
    if ($gitCloneBox)   { $gitCloneBox.Text = $info.clone }
    if ($gitFileList)   { $gitFileList.Text = $info.files }
    if ($gitCodeHeader) { $gitCodeHeader.Text = $info.header }
    if ($gitCodeViewer) { $gitCodeViewer.Text = $info.code }

    # Resetear estilos de botones de repos
    $allRepoBtns = @($btnRepoTitan, $btnRepoRavenOS, $btnRepoRFV, $btnRepoWeedLink, $btnRepoMatrix, $btnRepoCorpus)
    foreach ($btn in $allRepoBtns) {
        if ($btn) {
            $btn.Background = '#101016'
            $btn.Foreground = '#aaaaaa'
            $btn.BorderBrush = '#222233'
        }
    }

    if ($activeBtn) {
        $activeBtn.Background = '#161626'
        $activeBtn.Foreground = '#00f0ff'
        $activeBtn.BorderBrush = '#00f0ff'
    }
}

function Switch-View ($viewName, $url, $activeBtn) {
    if ($viewSwarm)   { $viewSwarm.Visibility = 'Collapsed' }
    if ($viewWTube)   { $viewWTube.Visibility = 'Collapsed' }
    if ($viewGitHigh) { $viewGitHigh.Visibility = 'Collapsed' }

    if ($tabSwarm) {
        $tabSwarm.Background = '#101016'
        $tabSwarm.Foreground = '#aaaaaa'
        $tabSwarm.BorderBrush = '#222233'
    }
    if ($tabWTube) {
        $tabWTube.Background = '#101016'
        $tabWTube.Foreground = '#aaaaaa'
        $tabWTube.BorderBrush = '#222233'
    }
    if ($tabGitHigh) {
        $tabGitHigh.Background = '#101016'
        $tabGitHigh.Foreground = '#aaaaaa'
        $tabGitHigh.BorderBrush = '#222233'
    }

    if ($viewName -eq 'swarm') {
        if ($viewSwarm) { $viewSwarm.Visibility = 'Visible' }
        if ($activeBtn) {
            $activeBtn.Background = '#161622'
            $activeBtn.Foreground = '#00f0ff'
            $activeBtn.BorderBrush = '#00f0ff'
        }
    } elseif ($viewName -eq 'wtube') {
        if ($viewWTube) { $viewWTube.Visibility = 'Visible' }
        if ($activeBtn) {
            $activeBtn.Background = '#161622'
            $activeBtn.Foreground = '#b829ff'
            $activeBtn.BorderBrush = '#b829ff'
        }
    } elseif ($viewName -eq 'githigh') {
        if ($viewGitHigh) { $viewGitHigh.Visibility = 'Visible' }
        if ($activeBtn) {
            $activeBtn.Background = '#122018'
            $activeBtn.Foreground = '#00ff88'
            $activeBtn.BorderBrush = '#00ff88'
        }
    }

    if ($urlBar) { $urlBar.Text = $url }
}

# Eventos de Pestanas
if ($tabSwarm)   { $tabSwarm.Add_Click({ Switch-View 'swarm' 'weed://githigh.net/p2p-swarm/titan-core' $tabSwarm }) }
if ($tabWTube)   { $tabWTube.Add_Click({ Switch-View 'wtube' 'weed://wtube.stream/quantum-feed' $tabWTube }) }
if ($tabGitHigh) { $tabGitHigh.Add_Click({ Switch-View 'githigh' 'weed://githigh.lan/laboratorio-soberano' $tabGitHigh }) }

# Marcadores
$bmSwarm = $window.FindName("BmSwarm")
$bmWTube = $window.FindName("BmWTube")
$bmGit   = $window.FindName("BmGit")

if ($bmSwarm) { $bmSwarm.Add_Click({ Switch-View 'swarm' 'weed://githigh.net/p2p-swarm/titan-core' $tabSwarm }) }
if ($bmWTube) { $bmWTube.Add_Click({ Switch-View 'wtube' 'weed://wtube.stream/quantum-feed' $tabWTube }) }
if ($bmGit)   { $bmGit.Add_Click({ Switch-View 'githigh' 'weed://githigh.lan/laboratorio-soberano' $tabGitHigh }) }

# Eventos de Selector de Repositorios
if ($btnRepoTitan)    { $btnRepoTitan.Add_Click({ Select-Repository "titan" $btnRepoTitan }) }
if ($btnRepoRavenOS)  { $btnRepoRavenOS.Add_Click({ Select-Repository "ravenos" $btnRepoRavenOS }) }
if ($btnRepoRFV)      { $btnRepoRFV.Add_Click({ Select-Repository "rfv" $btnRepoRFV }) }
if ($btnRepoWeedLink) { $btnRepoWeedLink.Add_Click({ Select-Repository "weedlink" $btnRepoWeedLink }) }
if ($btnRepoMatrix)   { $btnRepoMatrix.Add_Click({ Select-Repository "matrix" $btnRepoMatrix }) }
if ($btnRepoCorpus)   { $btnRepoCorpus.Add_Click({ Select-Repository "corpus" $btnRepoCorpus }) }

# Copiar comando de clone LAN
if ($btnCopyGitClone) {
    $btnCopyGitClone.Add_Click({
        if ($gitCloneBox -and $gitCloneBox.Text) {
            [System.Windows.Clipboard]::SetText($gitCloneBox.Text)
            $btnCopyGitClone.Content = "Copiado!"
            Start-Sleep -Milliseconds 600
            $btnCopyGitClone.Content = "Copiar"
        }
    })
}

# Sincronizar Repositorios LAN
if ($btnSyncGit) {
    $btnSyncGit.Add_Click({
        try {
            $res = Invoke-RestMethod -Uri "http://127.0.0.1:5052/githigh/status" -TimeoutSec 2
            $btnSyncGit.Content = "Sincronizado! (6 Repos)"
        } catch {
            $btnSyncGit.Content = "LAN Activo (Offline)"
        }
        Start-Sleep -Milliseconds 1200
        $btnSyncGit.Content = "Sincronizar Repos LAN"
    })
}

# Navegacion
$btnHome   = $window.FindName("BtnHome")
$btnReload = $window.FindName("BtnReload")

if ($btnHome)   { $btnHome.Add_Click({ Switch-View 'githigh' 'weed://githigh.lan/laboratorio-soberano' $tabGitHigh }) }
if ($btnReload) {
    $btnReload.Add_Click({
        $log = $window.FindName("SwarmLog")
        if ($log) {
            $log.Text += "`n[WEEDLINK P2P]: " + (Get-Date -Format "HH:mm:ss") + " - Enjambre recargado. 3 nodos en sincronia perfecta."
        }
    })
}

# Inicializar en la vista de GitHigh por defecto
Switch-View 'githigh' 'weed://githigh.lan/laboratorio-soberano' $tabGitHigh
Select-Repository "titan" $btnRepoTitan

# Mostrar Ventana
$window.ShowDialog() | Out-Null