<#
.SYNOPSIS
    Builds, flashes, and monitors CrossPoint CookBook firmware on a connected Xteink X4.

.DESCRIPTION
    One-shot replacement for the manual sequence:

        $env:PYTHONIOENCODING = "utf-8"; $env:PYTHONUTF8 = "1"
        py -3.13 -m platformio run -e default -t upload -d <repo>
        py -3.13 -m platformio device monitor -d <repo>

    Sets the UTF-8 environment variables (required on Windows — without them
    PlatformIO's output thread crashes on cp1252 and the build hangs), resolves
    the repo root from this script's location, builds + uploads the chosen
    environment, and then opens the serial monitor.

    The PlatformIO invocation (e.g. "py -3.13 -m platformio") is resolved once
    and cached in bin/flash.local (gitignored). Edit that file to override.

.PARAMETER Env
    PlatformIO environment to build/upload. Default: default. (Others: slim,
    gh_release, gh_release_rc.)

.PARAMETER Port
    Serial port for upload and monitor (e.g. COM7). If omitted, PlatformIO
    auto-detects.

.PARAMETER NoMonitor
    Build and upload only; do not open the serial monitor afterward.

.PARAMETER MonitorOnly
    Skip build/upload; just open the serial monitor (useful to reconnect to a
    device that is already running the firmware).

.PARAMETER h
    Show this help text.

.EXAMPLE
    .\bin\flash.ps1
    Build + upload the default env, then monitor.

.EXAMPLE
    .\bin\flash.ps1 -Port COM7
    Same, pinned to COM7.

.EXAMPLE
    .\bin\flash.ps1 -NoMonitor
    Build + upload only.

.EXAMPLE
    .\bin\flash.ps1 -MonitorOnly -Port COM7
    Just attach the serial monitor.
#>

param(
    [string]$Env = 'default',
    [string]$Port,
    [switch]$NoMonitor,
    [switch]$MonitorOnly,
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
$configFile = Join-Path $PSScriptRoot 'flash.local'

# Candidate ways to invoke PlatformIO, in preference order. Each entry is the
# argument list that precedes the PlatformIO subcommand.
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
    # 1. Cached choice
    if (Test-Path $configFile) {
        $saved = (Get-Content $configFile -Raw).Trim()
        if ($saved) {
            $parts = $saved -split '\s+'
            if (Test-Invocation $parts) { return $parts }
            Write-Host "Cached PlatformIO invocation no longer works: $saved"
        }
    }
    # 2. Probe candidates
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

$pio = Resolve-Pio

function Invoke-Pio($pioArgs) {
    & $pio[0] @($pio[1..($pio.Length - 1)] + $pioArgs)
    return $LASTEXITCODE
}

if (-not $MonitorOnly) {
    $runArgs = @('run', '-e', $Env, '-t', 'upload', '-d', $repoRoot)
    if ($Port) { $runArgs += @('--upload-port', $Port) }

    Write-Host "==> Building + uploading env '$Env'$(if ($Port) { " to $Port" })..."
    $code = Invoke-Pio $runArgs
    if ($code -ne 0) {
        Write-Error "Build/upload failed (exit $code). Not starting monitor."
        exit $code
    }
    Write-Host '==> Upload complete.'
}

if (-not $NoMonitor) {
    $monArgs = @('device', 'monitor', '-d', $repoRoot)
    if ($Port) { $monArgs += @('--monitor-port', $Port) }
    Write-Host "==> Opening serial monitor$(if ($Port) { " on $Port" }) (Ctrl+C to exit)..."
    Invoke-Pio $monArgs | Out-Null
}
