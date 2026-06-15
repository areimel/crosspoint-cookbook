<#
.SYNOPSIS
    Serves the local ESP Web Tools flasher and stages the firmware binaries for it.

.DESCRIPTION
    Copies the build artifacts the web flasher needs into flasher/:

        bootloader.bin   <- .pio/build/<Env>/bootloader.bin   (flashed at 0x0)
        partitions.bin   <- .pio/build/<Env>/partitions.bin   (flashed at 0x8000)
        boot_app0.bin    <- framework tools/partitions/        (flashed at 0xe000)
        firmware.bin     <- .pio/build/<Env>/firmware.bin      (flashed at 0x10000)

    Then starts a local HTTP server rooted at flasher/ and opens the browser.
    Web Serial treats http://localhost as a secure context, so no HTTPS is needed.

    If the build artifacts are missing (or -Build is passed) it runs
    'platformio run -e <Env>' first, reusing the same PlatformIO-invocation
    resolution + UTF-8 workaround as bin/flash.ps1 (cached in bin/flash.local).

    Open the page in Chrome, Edge, or Opera — Web Serial is Chromium-only.

.PARAMETER Env
    PlatformIO environment to source binaries from. Default: default. (Others:
    slim, gh_release, gh_release_rc.)

.PARAMETER Port
    Local HTTP port to serve on. Default: 8000.

.PARAMETER Build
    Force a 'platformio run -e <Env>' before staging, even if binaries exist.

.PARAMETER NoOpen
    Do not open the browser automatically; just print the URL and serve.

.PARAMETER h
    Show this help text.

.EXAMPLE
    .\bin\serve-flasher.ps1
    Stage the default-env binaries and serve at http://localhost:8000.

.EXAMPLE
    .\bin\serve-flasher.ps1 -Env gh_release -Port 8080
    Stage the release binaries and serve at http://localhost:8080.
#>

param(
    [string]$Env = 'default',
    [int]$Port = 8000,
    [switch]$Build,
    [switch]$NoOpen,
    [switch]$h
)

if ($h) {
    Get-Help $PSCommandPath -Detailed
    return
}

$ErrorActionPreference = 'Stop'

# Required on Windows: without these PlatformIO's output thread can crash on
# cp1252 (UnicodeEncodeError) and the build hangs forever.
$env:PYTHONIOENCODING = 'utf-8'
$env:PYTHONUTF8 = '1'

$repoRoot = (Resolve-Path "$PSScriptRoot\..").Path
$flasherDir = Join-Path $repoRoot 'flasher'
$buildDir = Join-Path $repoRoot ".pio\build\$Env"
$configFile = Join-Path $PSScriptRoot 'flash.local'

# Candidate ways to invoke PlatformIO, in preference order (matches bin/flash.ps1).
$candidateInvocations = @(
    @('py', '-3.13', '-m', 'platformio'),
    @('py', '-3', '-m', 'platformio'),
    @('python', '-m', 'platformio'),
    @('pio')
)

function Test-Invocation($parts) {
    try {
        & $parts[0] @($parts[1..($parts.Length - 1)] + '--version') *> $null
        return ($LASTEXITCODE -eq 0)
    } catch {
        return $false
    }
}

function Resolve-Pio {
    if (Test-Path $configFile) {
        $saved = (Get-Content $configFile -Raw).Trim()
        if ($saved) {
            $parts = $saved -split '\s+'
            if (Test-Invocation $parts) { return $parts }
            Write-Host "Cached PlatformIO invocation no longer works: $saved"
        }
    }
    foreach ($parts in $candidateInvocations) {
        if (Test-Invocation $parts) {
            ($parts -join ' ') | Set-Content $configFile
            Write-Host "Using PlatformIO: $($parts -join ' ')  (cached to $configFile)"
            return $parts
        }
    }
    Write-Error "PlatformIO not found. Install it (py -3.13 -m pip install platformio) or add 'pio' to PATH."
    exit 1
}

function Invoke-Pio($pio, $pioArgs) {
    & $pio[0] @($pio[1..($pio.Length - 1)] + $pioArgs)
    return $LASTEXITCODE
}

# Resolve the Python launcher used for the static HTTP server (reuse PlatformIO's
# Python where possible; fall back to a plain python on PATH).
function Resolve-Python {
    foreach ($parts in @(@('py', '-3.13'), @('py', '-3'), @('python'))) {
        try {
            & $parts[0] @($parts[1..($parts.Length - 1)] + '--version') *> $null
            if ($LASTEXITCODE -eq 0) { return $parts }
        } catch { }
    }
    Write-Error "Python not found. Install Python 3.13 (the web flasher uses it for http.server)."
    exit 1
}

$buildFirmware = Join-Path $buildDir 'firmware.bin'

if ($Build -or -not (Test-Path $buildFirmware)) {
    if ($Build) {
        Write-Host "==> Building env '$Env' (forced)..."
    } else {
        Write-Host "==> firmware.bin not found for env '$Env'; building..."
    }
    $pio = Resolve-Pio
    $code = Invoke-Pio $pio @('run', '-e', $Env, '-d', $repoRoot)
    if ($code -ne 0) {
        Write-Error "Build failed (exit $code)."
        exit $code
    }
}

# Resolve the framework boot_app0.bin (sets otadata to boot the app0 partition).
$bootApp0 = Join-Path $env:USERPROFILE '.platformio\packages\framework-arduinoespressif32\tools\partitions\boot_app0.bin'
if (-not (Test-Path $bootApp0)) {
    Write-Error "boot_app0.bin not found at: $bootApp0`nIs the Arduino-ESP32 framework installed? Run a 'platformio run' once to fetch it."
    exit 1
}

# Stage the four binaries into flasher/.
$copies = @(
    @{ From = (Join-Path $buildDir 'bootloader.bin'); To = (Join-Path $flasherDir 'bootloader.bin') },
    @{ From = (Join-Path $buildDir 'partitions.bin'); To = (Join-Path $flasherDir 'partitions.bin') },
    @{ From = $bootApp0;                              To = (Join-Path $flasherDir 'boot_app0.bin') },
    @{ From = $buildFirmware;                         To = (Join-Path $flasherDir 'firmware.bin') }
)

foreach ($c in $copies) {
    if (-not (Test-Path $c.From)) {
        Write-Error "Missing build artifact: $($c.From)`nBuild env '$Env' first (e.g. .\bin\serve-flasher.ps1 -Build)."
        exit 1
    }
    Copy-Item -Path $c.From -Destination $c.To -Force
}
Write-Host "==> Staged bootloader.bin, partitions.bin, boot_app0.bin, firmware.bin into flasher/"

# Serve flasher/ over localhost. Chromium-only (Web Serial).
$py = Resolve-Python
$url = "http://localhost:$Port"
Write-Host ""
Write-Host "==> Serving flasher at $url  (root: $flasherDir)"
Write-Host "    Open in Chrome / Edge / Opera. Ctrl+C to stop."
if (-not $NoOpen) { Start-Process $url }

& $py[0] @($py[1..($py.Length - 1)] + @('-m', 'http.server', "$Port", '--directory', $flasherDir))
