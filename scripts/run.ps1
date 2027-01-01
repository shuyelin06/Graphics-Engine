<#
.SYNOPSIS
    Launch Engine.exe with the correct working directory (Engine\) and structured CLI flags.

.EXAMPLE
    .\scripts\run.ps1
    .\scripts\run.ps1 -Build -Config Debug
    .\scripts\run.ps1 -Frames 5 -Capture captures\frame.png
    .\scripts\run.ps1 -CheckShaders -NoShaderCache
    .\scripts\run.ps1 -Config Release -NoWait
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Config = 'Debug',

    [ValidateSet('x64', 'Win32')]
    [string]$Platform = 'x64',

    [switch]$Build,

    [uint64]$Frames = 0,

    [string]$Capture = '',

    [string]$Scene = '',

    [switch]$CheckShaders,

    [switch]$NoShaderCache,

    [string]$ExtraArgs = '',

    [switch]$ShowLog,

    [switch]$NoWait
)

$ErrorActionPreference = 'Stop'
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

if ($PSBoundParameters.ContainsKey('Frames') -and $Frames -lt 1) {
    throw '-Frames must be a positive integer.'
}

if ($Build) {
    $buildScript = Join-Path $PSScriptRoot 'build.ps1'
    & $buildScript -Config $Config -Platform $Platform -Project Engine
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

$engineExe = Join-Path $RepoRoot "bin\Engine\$Platform\$Config\Engine.exe"
if (-not (Test-Path $engineExe)) {
    throw "Engine executable not found at: $engineExe (build first or pass -Build)."
}

$engineWorkDir = Join-Path $RepoRoot 'Engine'

function Format-WindowsArg {
    param([string]$Value)
    if ($Value -match '[\s"]') {
        $escaped = $Value -replace '"', '\"'
        return "`"$escaped`""
    }
    return $Value
}

$engineArgs = New-Object System.Collections.Generic.List[string]

if ($CheckShaders) {
    $engineArgs.Add('--check-shaders')
}
if ($NoShaderCache) {
    $engineArgs.Add('--no-cache')
}
if ($PSBoundParameters.ContainsKey('Frames') -and $Frames -gt 0) {
    $engineArgs.Add('--frames')
    $engineArgs.Add($Frames.ToString())
}

$resolvedCapture = ''
if (-not [string]::IsNullOrWhiteSpace($Capture)) {
    if ([System.IO.Path]::IsPathRooted($Capture)) {
        $resolvedCapture = [System.IO.Path]::GetFullPath($Capture)
    } else {
        $resolvedCapture = [System.IO.Path]::GetFullPath((Join-Path $RepoRoot $Capture))
    }

    $captureDir = Split-Path -Parent $resolvedCapture
    if (-not [string]::IsNullOrWhiteSpace($captureDir) -and -not (Test-Path $captureDir)) {
        New-Item -ItemType Directory -Force -Path $captureDir | Out-Null
    }

    $engineArgs.Add('--capture')
    $engineArgs.Add($resolvedCapture)
}

if (-not [string]::IsNullOrWhiteSpace($Scene)) {
    $engineArgs.Add('--scene')
    $engineArgs.Add($Scene)
}

$formattedArgLine = ''
if ($engineArgs.Count -gt 0) {
    $formattedArgLine = ($engineArgs | ForEach-Object { Format-WindowsArg $_ }) -join ' '
}
if (-not [string]::IsNullOrWhiteSpace($ExtraArgs)) {
    $trimmedExtra = $ExtraArgs.Trim()
    $formattedArgLine = if ($formattedArgLine) { "$formattedArgLine $trimmedExtra" } else { $trimmedExtra }
}

$displayArgs = if ($formattedArgLine) { " $formattedArgLine" } else { '' }
Write-Host "Launching Engine ($Config|$Platform): $engineExe$displayArgs" -ForegroundColor Cyan
Write-Host "Working directory: $engineWorkDir" -ForegroundColor DarkGray

$shouldDetach = $NoWait -and (-not $CheckShaders) -and [string]::IsNullOrWhiteSpace($resolvedCapture) -and (-not $ShowLog)

$startParams = @{
    FilePath         = $engineExe
    WorkingDirectory = $engineWorkDir
    PassThru         = $true
}
if (-not $shouldDetach) {
    $startParams['Wait'] = $true
}
if ($formattedArgLine) {
    $startParams['ArgumentList'] = $formattedArgLine
}
if ($CheckShaders) {
    $startParams['NoNewWindow'] = $true
}

$proc = Start-Process @startParams

if ($shouldDetach) {
    Write-Host "Started Engine.exe (PID $($proc.Id))." -ForegroundColor Green
    exit 0
}

$exitCode = [int]$proc.ExitCode

$shouldPrintLog = $ShowLog -or $CheckShaders -or (-not [string]::IsNullOrWhiteSpace($resolvedCapture)) -or ($exitCode -ne 0)
if ($shouldPrintLog) {
    $logPath = Join-Path $engineWorkDir 'Engine.log'
    if (Test-Path $logPath) {
        Write-Host '--- Engine.log ---' -ForegroundColor DarkGray
        Get-Content -Path $logPath
        Write-Host '------------------' -ForegroundColor DarkGray
    }
}

if (-not [string]::IsNullOrWhiteSpace($resolvedCapture)) {
    if (Test-Path $resolvedCapture) {
        Write-Host "Capture saved: $resolvedCapture" -ForegroundColor Green
    } else {
        Write-Host "Expected capture not found: $resolvedCapture" -ForegroundColor Yellow
    }
}

if ($exitCode -ne 0) {
    Write-Host "Engine exited with code $exitCode." -ForegroundColor Red
    exit $exitCode
}

Write-Host 'Engine exited cleanly (code 0).' -ForegroundColor Green
exit 0
