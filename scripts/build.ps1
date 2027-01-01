<#
.SYNOPSIS
    Build the Engine solution (or individual projects) from the CLI and optionally run unit tests or shader checks.

.EXAMPLE
    .\scripts\build.ps1
    .\scripts\build.ps1 -Config Release -RunTests
    .\scripts\build.ps1 -Project Tests -RunTests -TestFilter "Matrix*"
    .\scripts\build.ps1 -NoBuild -RunTests -TestFilter "Vector*"
    .\scripts\build.ps1 -CheckShaders
    .\scripts\build.ps1 -CheckShaders -NoShaderCache
    .\scripts\build.ps1 -Target Rebuild
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Config = 'Debug',

    [ValidateSet('x64', 'Win32')]
    [string]$Platform = 'x64',

    [ValidateSet('Build', 'Rebuild', 'Clean')]
    [string]$Target = 'Build',

    [ValidateSet('All', 'Engine', 'Math', 'Tests')]
    [string]$Project = 'All',

    [switch]$NoBuild,

    [switch]$RunTests,

    [string]$TestFilter = '',

    [switch]$CheckShaders,

    [switch]$NoShaderCache,

    [ValidateSet('quiet', 'minimal', 'normal', 'detailed')]
    [string]$Verbosity = 'minimal'
)

$ErrorActionPreference = 'Stop'
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        # Prefer 64-bit MSBuild (amd64) to match the 64-bit Visual Studio IDE
        # (VCToolArchitecture=Native64Bit) so IDE and CLI builds share intermediates.
        foreach ($pattern in @('MSBuild\Current\Bin\amd64\MSBuild.exe', 'MSBuild\**\Bin\MSBuild.exe')) {
            $found = & $vswhere -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find $pattern 2>$null | Select-Object -First 1
            if ($found -and (Test-Path $found)) {
                return $found
            }
        }
    }

    $roots = @(
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio'),
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio')
    )
    $candidates = foreach ($root in $roots) {
        if (Test-Path $root) {
            Get-ChildItem -Path $root -Filter 'MSBuild.exe' -Recurse -ErrorAction SilentlyContinue |
                Where-Object { $_.FullName -match 'MSBuild\\Current\\Bin\\(amd64\\)?MSBuild\.exe$' }
        }
    }
    $amd64Best = $candidates | Where-Object { $_.FullName -match '\\amd64\\MSBuild\.exe$' } | Sort-Object FullName -Descending | Select-Object -First 1
    if ($amd64Best) {
        return $amd64Best.FullName
    }
    $best = $candidates | Sort-Object FullName -Descending | Select-Object -First 1
    if ($best) {
        return $best.FullName
    }

    $onPath = Get-Command msbuild.exe -ErrorAction SilentlyContinue
    if ($onPath) {
        return $onPath.Source
    }

    throw 'MSBuild.exe not found. Install Visual Studio (Desktop development with C++) or add MSBuild to PATH.'
}

if (-not $NoBuild) {
    $msbuild = Find-MSBuild

    $targetFile = switch ($Project) {
        'All'    { Join-Path $RepoRoot 'Engine.sln' }
        'Engine' { Join-Path $RepoRoot 'Engine\Engine.vcxproj' }
        'Math'   { Join-Path $RepoRoot 'Math\Math.vcxproj' }
        'Tests'  { Join-Path $RepoRoot 'CommonTests\CommonTests.vcxproj' }
    }

    # Note: In Engine.sln, the 32-bit solution platform is named 'x86' while project platforms use 'Win32'.
    $msbuildPlatform = if ($Project -eq 'All' -and $Platform -eq 'Win32') { 'x86' } else { $Platform }

    # /m:1 /nr:false avoids PDB write collisions (C1041) across parallel CL batches without /FS
    # and avoids lingering MSBuild worker processes.
    # PreferredToolArchitecture=x64 ensures VCToolArchitecture=Native64Bit matches the 64-bit VS IDE
    # so IDE and CLI builds reuse the same intermediates without forcing full rebuilds.
    $argsList = @(
        $targetFile,
        "/t:$Target",
        "/p:Configuration=$Config",
        "/p:Platform=$msbuildPlatform",
        '/p:PreferredToolArchitecture=x64',
        '/m:1',
        '/nr:false',
        "/v:$Verbosity",
        '/nologo'
    )
    if ($Project -ne 'All') {
        $argsList += "/p:SolutionDir=$RepoRoot\"
    }

    Write-Host "Building $Project ($Config|$Platform) via $msbuild..." -ForegroundColor Cyan
    & $msbuild @argsList
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
} elseif (-not $RunTests -and -not $CheckShaders) {
    Write-Host 'Nothing to do: -NoBuild was specified without -RunTests or -CheckShaders.' -ForegroundColor Yellow
}

if ($RunTests) {
    if (-not $NoBuild -and $Target -eq 'Clean') {
        Write-Host 'Skipping tests after Clean target.' -ForegroundColor Yellow
    } elseif (-not $NoBuild -and $Project -notin @('All', 'Tests')) {
        Write-Host "Skipping tests because -Project is '$Project' (use 'All' or 'Tests')." -ForegroundColor Yellow
    } else {
        $testExe = Join-Path $RepoRoot "bin\CommonTests\$Platform\$Config\CommonTests.exe"
        if (-not (Test-Path $testExe)) {
            throw "Test executable not found at: $testExe"
        }

        $testArgs = @()
        if (-not [string]::IsNullOrWhiteSpace($TestFilter)) {
            $testArgs += "--gtest_filter=$TestFilter"
        }

        $filterNote = if ($testArgs.Count -gt 0) { " [$($testArgs -join ' ')]" } else { '' }
        Write-Host "Running CommonTests ($Config|$Platform)$filterNote..." -ForegroundColor Cyan
        & $testExe @testArgs
        if ($LASTEXITCODE -ne 0) {
            exit $LASTEXITCODE
        }
    }
}

if ($CheckShaders) {
    if (-not $NoBuild -and $Target -eq 'Clean') {
        Write-Host 'Skipping shader check after Clean target.' -ForegroundColor Yellow
    } elseif (-not $NoBuild -and $Project -notin @('All', 'Engine')) {
        Write-Host "Skipping shader check because -Project is '$Project' (use 'All' or 'Engine')." -ForegroundColor Yellow
    } else {
        $engineExe = Join-Path $RepoRoot "bin\Engine\$Platform\$Config\Engine.exe"
        if (-not (Test-Path $engineExe)) {
            throw "Engine executable not found at: $engineExe"
        }

        $engineWorkDir = Join-Path $RepoRoot 'Engine'
        $shaderArgs = @('--check-shaders')
        if ($NoShaderCache) {
            $shaderArgs += '--no-cache'
        }

        Write-Host "Checking shaders ($Config|$Platform): $($shaderArgs -join ' ')..." -ForegroundColor Cyan
        $proc = Start-Process -FilePath $engineExe `
            -ArgumentList $shaderArgs `
            -WorkingDirectory $engineWorkDir `
            -Wait `
            -PassThru `
            -NoNewWindow

        $logPath = Join-Path $engineWorkDir 'Engine.log'
        if (Test-Path $logPath) {
            Write-Host "--- Engine.log ---" -ForegroundColor DarkGray
            Get-Content -Path $logPath
            Write-Host "------------------" -ForegroundColor DarkGray
        }

        if ($proc.ExitCode -ne 0) {
            Write-Host "Shader check failed (exit code $($proc.ExitCode))." -ForegroundColor Red
            exit $proc.ExitCode
        }
    }
}
