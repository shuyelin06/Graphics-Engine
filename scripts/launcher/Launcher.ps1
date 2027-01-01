<#
.SYNOPSIS
    Native WPF Launcher frontend for Graphics-Engine.
    Delegates all build, test, shader-check, and run operations to scripts\build.ps1 and scripts\run.ps1.

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -STA -File .\scripts\launcher\Launcher.ps1
    powershell -NoProfile -ExecutionPolicy Bypass -STA -File .\scripts\launcher\Launcher.ps1 -ValidateOnly
#>
[CmdletBinding()]
param(
    [switch]$ValidateOnly
)

$ErrorActionPreference = 'Stop'

# Ensure STA apartment state for WPF
if ([System.Threading.Thread]::CurrentThread.ApartmentState -ne [System.Threading.ApartmentState]::STA) {
    $argsPass = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-STA', '-File', $PSCommandPath)
    if ($ValidateOnly) { $argsPass += '-ValidateOnly' }
    $p = Start-Process -FilePath 'powershell.exe' -ArgumentList $argsPass -Wait -PassThru -NoNewWindow
    exit $p.ExitCode
}

Add-Type -AssemblyName PresentationFramework
Add-Type -AssemblyName PresentationCore
Add-Type -AssemblyName WindowsBase
Add-Type -AssemblyName System.Windows.Forms

# Thread-safe async process runner in C# so background stdout/stderr callbacks
# never touch a PowerShell Runspace directly.
if (-not ('GraphicsEngine.LauncherProcessRunner' -as [type])) {
    Add-Type -Language CSharp -TypeDefinition @"
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;

namespace GraphicsEngine
{
    public sealed class LauncherProcessRunner
    {
        private Process _process;
        private readonly ConcurrentQueue<string> _lines = new ConcurrentQueue<string>();
        private readonly object _sync = new object();
        private DateTime _startUtc;
        private DateTime _endUtc;
        private bool _exited;
        private int _exitCode;

        public bool IsRunning
        {
            get { lock (_sync) { return _process != null && !_exited; } }
        }

        public bool HasExited
        {
            get { lock (_sync) { return _exited; } }
        }

        public int ExitCode
        {
            get { lock (_sync) { return _exitCode; } }
        }

        public int ProcessId
        {
            get
            {
                lock (_sync)
                {
                    try { return _process != null ? _process.Id : 0; }
                    catch { return 0; }
                }
            }
        }

        public TimeSpan Elapsed
        {
            get
            {
                lock (_sync)
                {
                    if (_process == null) return TimeSpan.Zero;
                    DateTime end = _exited ? _endUtc : DateTime.UtcNow;
                    return end - _startUtc;
                }
            }
        }

        public void Start(string fileName, string arguments, string workingDirectory)
        {
            lock (_sync)
            {
                if (_process != null && !_exited)
                    throw new InvalidOperationException("A process is already running.");

                string ignored;
                while (_lines.TryDequeue(out ignored)) { }

                _exited = false;
                _exitCode = 0;
                _startUtc = DateTime.UtcNow;

                var psi = new ProcessStartInfo
                {
                    FileName = fileName,
                    Arguments = arguments ?? string.Empty,
                    WorkingDirectory = workingDirectory,
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    CreateNoWindow = true
                };

                var p = new Process();
                p.StartInfo = psi;
                p.EnableRaisingEvents = true;

                p.OutputDataReceived += (s, e) =>
                {
                    if (e.Data != null)
                        _lines.Enqueue(e.Data);
                };
                p.ErrorDataReceived += (s, e) =>
                {
                    if (e.Data != null)
                        _lines.Enqueue("[stderr] " + e.Data);
                };
                p.Exited += (s, e) =>
                {
                    lock (_sync)
                    {
                        try { _exitCode = p.ExitCode; } catch { _exitCode = -1; }
                        _endUtc = DateTime.UtcNow;
                        _exited = true;
                    }
                };

                p.Start();
                p.BeginOutputReadLine();
                p.BeginErrorReadLine();
                _process = p;
            }
        }

        public string[] DrainLines()
        {
            var result = new List<string>();
            string line;
            while (_lines.TryDequeue(out line))
                result.Add(line);
            return result.ToArray();
        }

        public void KillTree()
        {
            int pid = ProcessId;
            if (pid <= 0) return;

            try
            {
                var killer = new ProcessStartInfo
                {
                    FileName = "taskkill.exe",
                    Arguments = "/PID " + pid + " /T /F",
                    UseShellExecute = false,
                    CreateNoWindow = true
                };
                using (var kp = Process.Start(killer))
                {
                    if (kp != null)
                        kp.WaitForExit(3000);
                }
            }
            catch
            {
                lock (_sync)
                {
                    try { if (_process != null && !_process.HasExited) _process.Kill(); } catch { }
                }
            }
        }
    }
}
"@
}

$LauncherDir = $PSScriptRoot
$ScriptsDir = (Resolve-Path (Join-Path $LauncherDir '..')).Path
$RepoRoot = (Resolve-Path (Join-Path $ScriptsDir '..')).Path
$BuildScript = Join-Path $ScriptsDir 'build.ps1'
$RunScript = Join-Path $ScriptsDir 'run.ps1'
$XamlPath = Join-Path $LauncherDir 'Launcher.xaml'
$StateFile = Join-Path $RepoRoot '.launcher.user.json'
$RenderDocExe = 'C:\Program Files\RenderDoc\qrenderdoc.exe'

# Load XAML
[xml]$xamlXml = Get-Content -Path $XamlPath -Raw
$reader = New-Object System.Xml.XmlNodeReader $xamlXml
$window = [Windows.Markup.XamlReader]::Load($reader)

# Bind all named controls in the window visual tree (excluding ControlTemplates under Window.Resources)
$ui = @{}
$namedNodes = $xamlXml.SelectNodes('//*[not(ancestor::*[local-name()="Window.Resources"]) and @*[local-name()="Name"]]')
foreach ($node in $namedNodes) {
    $name = $node.Attributes['x:Name']
    if ($null -eq $name) { $name = $node.Attributes['Name'] }
    if ($null -ne $name -and -not [string]::IsNullOrWhiteSpace($name.Value)) {
        $ctrl = $window.FindName($name.Value)
        if ($null -eq $ctrl) {
            throw "Failed to bind XAML control: $($name.Value)"
        }
        $ui[$name.Value] = $ctrl
    }
}

# Helper functions
function Get-ComboText {
    param([System.Windows.Controls.ComboBox]$Combo)
    if ($null -eq $Combo.SelectedItem) { return '' }
    if ($Combo.SelectedItem -is [System.Windows.Controls.ComboBoxItem]) {
        return [string]$Combo.SelectedItem.Content
    }
    if ($Combo.SelectedItem -is [psobject] -and $Combo.SelectedItem.PSObject.Properties['Label']) {
        return [string]$Combo.SelectedItem.Label
    }
    return [string]$Combo.SelectedItem
}

function Select-ComboByText {
    param([System.Windows.Controls.ComboBox]$Combo, [string]$Value)
    for ($i = 0; $i -lt $Combo.Items.Count; $i++) {
        $item = $Combo.Items[$i]
        $text = if ($item -is [System.Windows.Controls.ComboBoxItem]) { [string]$item.Content } else { [string]$item }
        if ($text -eq $Value) {
            $Combo.SelectedIndex = $i
            return $true
        }
    }
    if ($Combo.Items.Count -gt 0 -and $Combo.SelectedIndex -lt 0) {
        $Combo.SelectedIndex = 0
    }
    return $false
}

function Format-CliToken {
    param([string]$Value)
    if ($Value -match '[\s"]') {
        $escaped = $Value -replace '"', '\"'
        return "`"$escaped`""
    }
    return $Value
}

function Get-AvailableScenes {
    # Future-ready scene discovery hook:
    # 1. Always includes the default scene (empty id -> no --scene arg).
    # 2. Scans Engine\data\scenes\ once scene files exist.
    # 3. Reads scripts\launcher\scenes.json if a manifest is added later.
    $scenes = New-Object System.Collections.ArrayList
    [void]$scenes.Add([pscustomobject]@{ Id = ''; Label = 'Default (Hardcoded in Main.cpp)' })

    $seen = @{}
    $manifestPath = Join-Path $LauncherDir 'scenes.json'
    if (Test-Path $manifestPath) {
        try {
            $manifest = Get-Content -Path $manifestPath -Raw | ConvertFrom-Json
            foreach ($entry in @($manifest)) {
                if ($entry.id -and -not $seen.ContainsKey($entry.id)) {
                    $seen[$entry.id] = $true
                    $label = if ($entry.label) { [string]$entry.label } else { [string]$entry.id }
                    [void]$scenes.Add([pscustomobject]@{ Id = [string]$entry.id; Label = $label })
                }
            }
        } catch {
            # Ignore malformed optional manifest
        }
    }

    $scenesDir = Join-Path $RepoRoot 'Engine\data\scenes'
    if (Test-Path $scenesDir) {
        $files = Get-ChildItem -Path $scenesDir -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -in @('.scene', '.json', '.gltf', '.glb') } |
            Sort-Object Name
        foreach ($f in $files) {
            $id = [System.IO.Path]::GetFileNameWithoutExtension($f.Name)
            if (-not $seen.ContainsKey($id)) {
                $seen[$id] = $true
                [void]$scenes.Add([pscustomobject]@{ Id = $id; Label = "$id ($($f.Name))" })
            }
        }
    }

    return ,$scenes.ToArray()
}

function Get-SelectedSceneId {
    $sel = $ui['CmbScene'].SelectedItem
    if ($null -ne $sel -and $sel.PSObject.Properties['Id']) {
        return [string]$sel.Id
    }
    return ''
}

function Select-SceneById {
    param([string]$SceneId)
    $cmb = $ui['CmbScene']
    for ($i = 0; $i -lt $cmb.Items.Count; $i++) {
        if ($cmb.Items[$i].Id -eq $SceneId) {
            $cmb.SelectedIndex = $i
            return
        }
    }
    if ($cmb.Items.Count -gt 0) { $cmb.SelectedIndex = 0 }
}

function Populate-Scenes {
    $prevId = Get-SelectedSceneId
    $scenes = Get-AvailableScenes
    $ui['CmbScene'].Items.Clear()
    foreach ($s in $scenes) {
        [void]$ui['CmbScene'].Items.Add($s)
    }
    $ui['CmbScene'].DisplayMemberPath = 'Label'
    Select-SceneById -SceneId $prevId
}

# Built-in presets
$script:BuiltInPresets = @(
    [pscustomobject]@{
        Name = 'Interactive Debug'
        BuiltIn = $true
        Config = 'Debug'
        Platform = 'x64'
        Scene = ''
        BuildBeforeLaunch = $true
        LimitFrames = $false
        Frames = '5'
        Capture = $false
        CapturePath = 'captures\frame.png'
        ShowLog = $false
        ExtraArgs = ''
    },
    [pscustomobject]@{
        Name = 'Interactive Release'
        BuiltIn = $true
        Config = 'Release'
        Platform = 'x64'
        Scene = ''
        BuildBeforeLaunch = $true
        LimitFrames = $false
        Frames = '5'
        Capture = $false
        CapturePath = 'captures\frame.png'
        ShowLog = $false
        ExtraArgs = ''
    },
    [pscustomobject]@{
        Name = 'Quick Capture (5 frames)'
        BuiltIn = $true
        Config = 'Debug'
        Platform = 'x64'
        Scene = ''
        BuildBeforeLaunch = $true
        LimitFrames = $true
        Frames = '5'
        Capture = $true
        CapturePath = 'captures\frame.png'
        ShowLog = $true
        ExtraArgs = ''
    },
    [pscustomobject]@{
        Name = 'Fast Smoke (1 frame, no capture)'
        BuiltIn = $true
        Config = 'Debug'
        Platform = 'x64'
        Scene = ''
        BuildBeforeLaunch = $true
        LimitFrames = $true
        Frames = '1'
        Capture = $false
        CapturePath = 'captures\frame.png'
        ShowLog = $true
        ExtraArgs = ''
    }
)

$script:UserPresets = New-Object System.Collections.ArrayList
$script:PreviewMode = 'Launch'
$script:SuppressEvents = $false
$script:Runner = New-Object GraphicsEngine.LauncherProcessRunner
$script:ActiveRunContext = $null
$script:LastCapturePath = ''

function Get-AllPresets {
    $all = New-Object System.Collections.ArrayList
    foreach ($p in $script:BuiltInPresets) { [void]$all.Add($p) }
    foreach ($p in $script:UserPresets) { [void]$all.Add($p) }
    return ,$all.ToArray()
}

function Populate-Presets {
    param([string]$SelectName = '')
    $script:SuppressEvents = $true
    try {
        $cmb = $ui['CmbPreset']
        $cmb.Items.Clear()
        $all = Get-AllPresets
        foreach ($p in $all) {
            [void]$cmb.Items.Add($p)
        }
        $cmb.DisplayMemberPath = 'Name'

        $idx = 0
        if (-not [string]::IsNullOrWhiteSpace($SelectName)) {
            for ($i = 0; $i -lt $cmb.Items.Count; $i++) {
                if ($cmb.Items[$i].Name -eq $SelectName) {
                    $idx = $i
                    break
                }
            }
        }
        if ($cmb.Items.Count -gt 0) { $cmb.SelectedIndex = $idx }
    } finally {
        $script:SuppressEvents = $false
    }
    Update-PresetButtons
}

function Update-PresetButtons {
    $sel = $ui['CmbPreset'].SelectedItem
    $canDelete = ($null -ne $sel) -and (-not $sel.BuiltIn)
    $ui['BtnDeletePreset'].IsEnabled = $canDelete -and (-not $script:Runner.IsRunning)
}

function Apply-Preset {
    param($Preset)
    if ($null -eq $Preset) { return }
    $script:SuppressEvents = $true
    try {
        Select-ComboByText $ui['CmbConfig'] $Preset.Config | Out-Null
        Select-ComboByText $ui['CmbPlatform'] $Preset.Platform | Out-Null
        Select-SceneById -SceneId ([string]$Preset.Scene)
        $ui['ChkBuildBeforeLaunch'].IsChecked = [bool]$Preset.BuildBeforeLaunch
        $ui['ChkLimitFrames'].IsChecked = [bool]$Preset.LimitFrames
        $ui['TxtFrames'].Text = [string]$Preset.Frames
        $ui['ChkCapture'].IsChecked = [bool]$Preset.Capture
        if (-not [string]::IsNullOrWhiteSpace([string]$Preset.CapturePath)) {
            $ui['TxtCapturePath'].Text = [string]$Preset.CapturePath
        }
        $ui['ChkShowLog'].IsChecked = [bool]$Preset.ShowLog
        $ui['TxtExtraArgs'].Text = [string]$Preset.ExtraArgs
    } finally {
        $script:SuppressEvents = $false
    }
    $script:PreviewMode = 'Launch'
    Update-DependentControls
    Update-BinaryStatus
    Update-CommandPreview
}

function Get-BuildArgTokens {
    param(
        [string]$ProjectOverride = '',
        [string]$TargetOverride = '',
        [Nullable[bool]]$RunTestsOverride = $null,
        [Nullable[bool]]$CheckShadersOverride = $null,
        [Nullable[bool]]$NoBuildOverride = $null
    )

    $config = Get-ComboText $ui['CmbConfig']
    $platform = Get-ComboText $ui['CmbPlatform']
    $project = if ($ProjectOverride) { $ProjectOverride } else { Get-ComboText $ui['CmbProject'] }
    $target = if ($TargetOverride) { $TargetOverride } else { Get-ComboText $ui['CmbTarget'] }
    $verbosity = Get-ComboText $ui['CmbVerbosity']
    $runTests = if ($null -ne $RunTestsOverride) { [bool]$RunTestsOverride } else { [bool]$ui['ChkRunTests'].IsChecked }
    $checkShaders = if ($null -ne $CheckShadersOverride) { [bool]$CheckShadersOverride } else { [bool]$ui['ChkCheckShaders'].IsChecked }
    $noShaderCache = [bool]$ui['ChkNoShaderCache'].IsChecked
    $noBuild = if ($null -ne $NoBuildOverride) { [bool]$NoBuildOverride } else { [bool]$ui['ChkNoBuild'].IsChecked }
    $testFilter = $ui['TxtTestFilter'].Text.Trim()

    $tokens = New-Object System.Collections.Generic.List[string]
    if ($config -and $config -ne 'Debug') {
        $tokens.Add('-Config'); $tokens.Add($config)
    }
    if ($platform -and $platform -ne 'x64') {
        $tokens.Add('-Platform'); $tokens.Add($platform)
    }
    if (-not $noBuild) {
        if ($target -and $target -ne 'Build') {
            $tokens.Add('-Target'); $tokens.Add($target)
        }
        if ($project -and $project -ne 'All') {
            $tokens.Add('-Project'); $tokens.Add($project)
        }
        if ($verbosity -and $verbosity -ne 'minimal') {
            $tokens.Add('-Verbosity'); $tokens.Add($verbosity)
        }
    } else {
        $tokens.Add('-NoBuild')
    }

    if ($runTests) {
        $tokens.Add('-RunTests')
        if (-not [string]::IsNullOrWhiteSpace($testFilter)) {
            $tokens.Add('-TestFilter'); $tokens.Add($testFilter)
        }
    }
    if ($checkShaders) {
        $tokens.Add('-CheckShaders')
        if ($noShaderCache) {
            $tokens.Add('-NoShaderCache')
        }
    }

    return ,$tokens.ToArray()
}

function Get-RunArgTokens {
    param([Nullable[bool]]$BuildOverride = $null)

    $config = Get-ComboText $ui['CmbConfig']
    $platform = Get-ComboText $ui['CmbPlatform']
    $buildFirst = if ($null -ne $BuildOverride) { [bool]$BuildOverride } else { [bool]$ui['ChkBuildBeforeLaunch'].IsChecked }
    $limitFrames = [bool]$ui['ChkLimitFrames'].IsChecked
    $framesText = $ui['TxtFrames'].Text.Trim()
    $doCapture = [bool]$ui['ChkCapture'].IsChecked
    $capturePath = $ui['TxtCapturePath'].Text.Trim()
    $sceneId = Get-SelectedSceneId
    $showLog = [bool]$ui['ChkShowLog'].IsChecked
    $extraArgs = $ui['TxtExtraArgs'].Text.Trim()

    $tokens = New-Object System.Collections.Generic.List[string]
    if ($config -and $config -ne 'Debug') {
        $tokens.Add('-Config'); $tokens.Add($config)
    }
    if ($platform -and $platform -ne 'x64') {
        $tokens.Add('-Platform'); $tokens.Add($platform)
    }
    if ($buildFirst) {
        $tokens.Add('-Build')
    }
    if ($limitFrames -and -not [string]::IsNullOrWhiteSpace($framesText)) {
        $tokens.Add('-Frames'); $tokens.Add($framesText)
    }
    if ($doCapture -and -not [string]::IsNullOrWhiteSpace($capturePath)) {
        $tokens.Add('-Capture'); $tokens.Add($capturePath)
    }
    if (-not [string]::IsNullOrWhiteSpace($sceneId)) {
        $tokens.Add('-Scene'); $tokens.Add($sceneId)
    }
    if ($showLog) {
        $tokens.Add('-ShowLog')
    }
    if (-not [string]::IsNullOrWhiteSpace($extraArgs)) {
        $tokens.Add('-ExtraArgs'); $tokens.Add($extraArgs)
    }

    return ,$tokens.ToArray()
}

function Format-CommandString {
    param([string]$Prefix, [string[]]$Tokens)
    if ($null -eq $Tokens -or $Tokens.Count -eq 0) { return $Prefix }
    $formatted = ($Tokens | ForEach-Object { Format-CliToken $_ }) -join ' '
    return "$Prefix $formatted"
}

function Update-CommandPreview {
    if ($script:PreviewMode -eq 'Build') {
        $ui['TxtCmdPreviewLabel'].Text = 'Build command:'
        $tokens = Get-BuildArgTokens
        $ui['TxtCmdPreview'].Text = Format-CommandString -Prefix '.\scripts\build.cmd' -Tokens $tokens
    } else {
        $ui['TxtCmdPreviewLabel'].Text = 'Launch command:'
        $tokens = Get-RunArgTokens
        $ui['TxtCmdPreview'].Text = Format-CommandString -Prefix '.\scripts\run.cmd' -Tokens $tokens
    }
}

function Update-DependentControls {
    $isRunning = $script:Runner.IsRunning
    $noBuild = [bool]$ui['ChkNoBuild'].IsChecked

    $ui['CmbProject'].IsEnabled = (-not $isRunning) -and (-not $noBuild)
    $ui['CmbTarget'].IsEnabled = (-not $isRunning) -and (-not $noBuild)
    $ui['CmbVerbosity'].IsEnabled = (-not $isRunning) -and (-not $noBuild)
    $ui['ChkNoShaderCache'].IsEnabled = (-not $isRunning) -and ([bool]$ui['ChkCheckShaders'].IsChecked)
    $ui['TxtTestFilter'].IsEnabled = (-not $isRunning)

    $ui['TxtFrames'].IsEnabled = (-not $isRunning) -and ([bool]$ui['ChkLimitFrames'].IsChecked)
    $ui['TxtCapturePath'].IsEnabled = (-not $isRunning) -and ([bool]$ui['ChkCapture'].IsChecked)
    $ui['BtnTimestampCapture'].IsEnabled = (-not $isRunning) -and ([bool]$ui['ChkCapture'].IsChecked)
    $ui['BtnBrowseCapture'].IsEnabled = (-not $isRunning) -and ([bool]$ui['ChkCapture'].IsChecked)

    $ui['BtnBuild'].IsEnabled = -not $isRunning
    $ui['BtnQuickTests'].IsEnabled = -not $isRunning
    $ui['BtnQuickShaders'].IsEnabled = -not $isRunning
    $ui['BtnLaunch'].IsEnabled = -not $isRunning
    $ui['BtnLaunchNoBuild'].IsEnabled = -not $isRunning
    $ui['BtnClearShaderCache'].IsEnabled = -not $isRunning
    $ui['CmbConfig'].IsEnabled = -not $isRunning
    $ui['CmbPlatform'].IsEnabled = -not $isRunning
    $ui['CmbPreset'].IsEnabled = -not $isRunning
    $ui['BtnSavePreset'].IsEnabled = -not $isRunning
    $ui['BtnStop'].IsEnabled = $isRunning

    $ui['BtnOpenRenderDoc'].Visibility = if (Test-Path $RenderDocExe) { 'Visible' } else { 'Collapsed' }
    Update-PresetButtons
}

function Update-BinaryStatus {
    $config = Get-ComboText $ui['CmbConfig']
    $platform = Get-ComboText $ui['CmbPlatform']
    $engineExe = Join-Path $RepoRoot "bin\Engine\$platform\$config\Engine.exe"
    $testsExe = Join-Path $RepoRoot "bin\CommonTests\$platform\$config\CommonTests.exe"

    $enginePart = if (Test-Path $engineExe) {
        $ts = (Get-Item $engineExe).LastWriteTime.ToString('yyyy-MM-dd HH:mm')
        "Engine.exe: built $ts"
    } else {
        'Engine.exe: not built'
    }

    $testsPart = if (Test-Path $testsExe) {
        $ts = (Get-Item $testsExe).LastWriteTime.ToString('yyyy-MM-dd HH:mm')
        "CommonTests.exe: built $ts"
    } else {
        'CommonTests.exe: not built'
    }

    $ui['TxtBinaryStatus'].Text = "$enginePart   |   $testsPart"
}

function Append-ConsoleLine {
    param([string]$Line)
    $tb = $ui['TxtOutput']
    $tb.AppendText("$Line`r`n")
    if ([bool]$ui['ChkAutoScroll'].IsChecked) {
        $tb.ScrollToEnd()
    }
}

function Set-StatusIndicator {
    param([string]$State, [string]$Text, [string]$ElapsedText = '')
    $color = switch ($State) {
        'Running' { '#2F81F7' }
        'Success' { '#2EA043' }
        'Error'   { '#F85149' }
        'Stopped' { '#D29922' }
        default   { '#6E7681' }
    }
    $converter = New-Object System.Windows.Media.BrushConverter
    $ui['StatusDot'].Fill = $converter.ConvertFromString($color)
    $ui['TxtStatus'].Text = $Text
    $ui['TxtElapsed'].Text = $ElapsedText
}

function Show-CapturePreview {
    param([string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path) -or -not (Test-Path $Path)) {
        return
    }
    try {
        $bmp = New-Object System.Windows.Media.Imaging.BitmapImage
        $bmp.BeginInit()
        $bmp.CacheOption = [System.Windows.Media.Imaging.BitmapCacheOption]::OnLoad
        $bmp.UriSource = New-Object System.Uri($Path, [System.UriKind]::Absolute)
        $bmp.EndInit()
        $bmp.Freeze()

        $ui['ImgCapturePreview'].Source = $bmp
        $fileName = Split-Path -Leaf $Path
        $ui['TxtCaptureInfo'].Text = "$fileName ($($bmp.PixelWidth)x$($bmp.PixelHeight))"
        $ui['CapturePreviewPanel'].Visibility = 'Visible'
        $script:LastCapturePath = $Path
    } catch {
        Append-ConsoleLine "[launcher] Could not preview capture image: $($_.Exception.Message)"
    }
}

function Start-ScriptJob {
    param(
        [string]$Label,
        [string]$ScriptPath,
        [string[]]$ScriptTokens,
        [string]$ExpectedCapture = ''
    )

    if ($script:Runner.IsRunning) {
        Append-ConsoleLine '[launcher] A task is already running. Stop it before starting another.'
        return
    }

    $psArgs = New-Object System.Collections.Generic.List[string]
    $psArgs.Add('-NoProfile')
    $psArgs.Add('-ExecutionPolicy')
    $psArgs.Add('Bypass')
    $psArgs.Add('-File')
    $psArgs.Add($ScriptPath)
    foreach ($t in $ScriptTokens) {
        $psArgs.Add($t)
    }

    $argLine = ($psArgs | ForEach-Object { Format-CliToken $_ }) -join ' '
    $cmdPrefix = if ($ScriptPath -eq $BuildScript) { '.\scripts\build.cmd' } else { '.\scripts\run.cmd' }
    $displayCmd = Format-CommandString -Prefix $cmdPrefix -Tokens $ScriptTokens

    $ui['TxtOutput'].Clear()
    Append-ConsoleLine ">>> $displayCmd"
    Append-ConsoleLine ''

    $resolvedExpectedCapture = ''
    if (-not [string]::IsNullOrWhiteSpace($ExpectedCapture)) {
        if ([System.IO.Path]::IsPathRooted($ExpectedCapture)) {
            $resolvedExpectedCapture = [System.IO.Path]::GetFullPath($ExpectedCapture)
        } else {
            $resolvedExpectedCapture = [System.IO.Path]::GetFullPath((Join-Path $RepoRoot $ExpectedCapture))
        }
    }

    $script:ActiveRunContext = [pscustomobject]@{
        Label           = $Label
        Cancelled       = $false
        ExpectedCapture = $resolvedExpectedCapture
    }

    try {
        $script:Runner.Start('powershell.exe', $argLine, $RepoRoot)
        Set-StatusIndicator -State 'Running' -Text "Running: $Label" -ElapsedText '00:00'
        Update-DependentControls
        $script:PollTimer.Start()
    } catch {
        $script:ActiveRunContext = $null
        Set-StatusIndicator -State 'Error' -Text 'Failed to start'
        Append-ConsoleLine "[launcher] Error starting process: $($_.Exception.Message)"
        Update-DependentControls
    }
}

# Custom dark input dialog for saving presets
function Show-InputDialog {
    param([string]$Title, [string]$Prompt, [string]$DefaultValue = '')
    $dlgXaml = @"
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        Title="$Title"
        Width="380"
        Height="165"
        WindowStartupLocation="CenterOwner"
        ResizeMode="NoResize"
        Background="#1C2128"
        Foreground="#E6EDF3"
        FontFamily="Segoe UI"
        FontSize="13">
    <Grid Margin="16">
        <Grid.RowDefinitions>
            <RowDefinition Height="Auto" />
            <RowDefinition Height="Auto" />
            <RowDefinition Height="*" />
        </Grid.RowDefinitions>
        <TextBlock Grid.Row="0" Text="$Prompt" Margin="0,0,0,8" Foreground="#E6EDF3" />
        <TextBox x:Name="TxtInput" Grid.Row="1" Background="#0F1216" Foreground="#E6EDF3" BorderBrush="#30363D" Padding="8,5" />
        <StackPanel Grid.Row="2" Orientation="Horizontal" HorizontalAlignment="Right" VerticalAlignment="Bottom">
            <Button x:Name="BtnOk" Content="Save" Width="76" Height="28" Margin="0,0,8,0" IsDefault="True" Background="#2F81F7" Foreground="#FFFFFF" BorderBrush="#388BFD" />
            <Button x:Name="BtnCancel" Content="Cancel" Width="76" Height="28" IsCancel="True" Background="#22272E" Foreground="#E6EDF3" BorderBrush="#30363D" />
        </StackPanel>
    </Grid>
</Window>
"@
    [xml]$x = $dlgXaml
    $dlg = [Windows.Markup.XamlReader]::Load((New-Object System.Xml.XmlNodeReader $x))
    $dlg.Owner = $window
    $txt = $dlg.FindName('TxtInput')
    $txt.Text = $DefaultValue
    $txt.SelectAll()
    $txt.Focus() | Out-Null

    $okBtn = $dlg.FindName('BtnOk')
    $okBtn.Add_Click({ $dlg.DialogResult = $true; $dlg.Close() })

    if ($dlg.ShowDialog() -eq $true) {
        return $txt.Text.Trim()
    }
    return $null
}

function Save-LauncherState {
    $state = [ordered]@{
        Config            = Get-ComboText $ui['CmbConfig']
        Platform          = Get-ComboText $ui['CmbPlatform']
        Project           = Get-ComboText $ui['CmbProject']
        Target            = Get-ComboText $ui['CmbTarget']
        Verbosity         = Get-ComboText $ui['CmbVerbosity']
        RunTests          = [bool]$ui['ChkRunTests'].IsChecked
        CheckShaders      = [bool]$ui['ChkCheckShaders'].IsChecked
        NoShaderCache     = [bool]$ui['ChkNoShaderCache'].IsChecked
        NoBuild           = [bool]$ui['ChkNoBuild'].IsChecked
        TestFilter        = $ui['TxtTestFilter'].Text
        Scene             = Get-SelectedSceneId
        BuildBeforeLaunch = [bool]$ui['ChkBuildBeforeLaunch'].IsChecked
        LimitFrames       = [bool]$ui['ChkLimitFrames'].IsChecked
        Frames            = $ui['TxtFrames'].Text
        Capture           = [bool]$ui['ChkCapture'].IsChecked
        CapturePath       = $ui['TxtCapturePath'].Text
        ShowLog           = [bool]$ui['ChkShowLog'].IsChecked
        ExtraArgs         = $ui['TxtExtraArgs'].Text
        AutoScroll        = [bool]$ui['ChkAutoScroll'].IsChecked
        UserPresets       = @($script:UserPresets)
    }

    try {
        $json = $state | ConvertTo-Json -Depth 5
        Set-Content -Path $StateFile -Value $json -Encoding UTF8
    } catch {
        # Best-effort persistence
    }
}

function Load-LauncherState {
    $script:SuppressEvents = $true
    try {
        # Defaults
        Select-ComboByText $ui['CmbConfig'] 'Debug' | Out-Null
        Select-ComboByText $ui['CmbPlatform'] 'x64' | Out-Null
        Select-ComboByText $ui['CmbProject'] 'All' | Out-Null
        Select-ComboByText $ui['CmbTarget'] 'Build' | Out-Null
        Select-ComboByText $ui['CmbVerbosity'] 'minimal' | Out-Null
        $ui['ChkBuildBeforeLaunch'].IsChecked = $true
        $ui['ChkAutoScroll'].IsChecked = $true

        if (Test-Path $StateFile) {
            $raw = Get-Content -Path $StateFile -Raw | ConvertFrom-Json
            if ($raw.Config) { Select-ComboByText $ui['CmbConfig'] $raw.Config | Out-Null }
            if ($raw.Platform) { Select-ComboByText $ui['CmbPlatform'] $raw.Platform | Out-Null }
            if ($raw.Project) { Select-ComboByText $ui['CmbProject'] $raw.Project | Out-Null }
            if ($raw.Target) { Select-ComboByText $ui['CmbTarget'] $raw.Target | Out-Null }
            if ($raw.Verbosity) { Select-ComboByText $ui['CmbVerbosity'] $raw.Verbosity | Out-Null }
            if ($null -ne $raw.RunTests) { $ui['ChkRunTests'].IsChecked = [bool]$raw.RunTests }
            if ($null -ne $raw.CheckShaders) { $ui['ChkCheckShaders'].IsChecked = [bool]$raw.CheckShaders }
            if ($null -ne $raw.NoShaderCache) { $ui['ChkNoShaderCache'].IsChecked = [bool]$raw.NoShaderCache }
            if ($null -ne $raw.NoBuild) { $ui['ChkNoBuild'].IsChecked = [bool]$raw.NoBuild }
            if ($null -ne $raw.TestFilter) { $ui['TxtTestFilter'].Text = [string]$raw.TestFilter }
            if ($null -ne $raw.Scene) { Select-SceneById -SceneId ([string]$raw.Scene) }
            if ($null -ne $raw.BuildBeforeLaunch) { $ui['ChkBuildBeforeLaunch'].IsChecked = [bool]$raw.BuildBeforeLaunch }
            if ($null -ne $raw.LimitFrames) { $ui['ChkLimitFrames'].IsChecked = [bool]$raw.LimitFrames }
            if ($null -ne $raw.Frames) { $ui['TxtFrames'].Text = [string]$raw.Frames }
            if ($null -ne $raw.Capture) { $ui['ChkCapture'].IsChecked = [bool]$raw.Capture }
            if ($null -ne $raw.CapturePath) { $ui['TxtCapturePath'].Text = [string]$raw.CapturePath }
            if ($null -ne $raw.ShowLog) { $ui['ChkShowLog'].IsChecked = [bool]$raw.ShowLog }
            if ($null -ne $raw.ExtraArgs) { $ui['TxtExtraArgs'].Text = [string]$raw.ExtraArgs }
            if ($null -ne $raw.AutoScroll) { $ui['ChkAutoScroll'].IsChecked = [bool]$raw.AutoScroll }

            $script:UserPresets.Clear()
            foreach ($up in @($raw.UserPresets)) {
                if ($null -ne $up -and -not [string]::IsNullOrWhiteSpace([string]$up.Name)) {
                    [void]$script:UserPresets.Add([pscustomobject]@{
                        Name              = [string]$up.Name
                        BuiltIn           = $false
                        Config            = [string]$up.Config
                        Platform          = [string]$up.Platform
                        Scene             = [string]$up.Scene
                        BuildBeforeLaunch = [bool]$up.BuildBeforeLaunch
                        LimitFrames       = [bool]$up.LimitFrames
                        Frames            = [string]$up.Frames
                        Capture           = [bool]$up.Capture
                        CapturePath       = [string]$up.CapturePath
                        ShowLog           = [bool]$up.ShowLog
                        ExtraArgs         = [string]$up.ExtraArgs
                    })
                }
            }
        }
    } catch {
        # Fall back to defaults on corrupt local state file
    } finally {
        $script:SuppressEvents = $false
    }
}

# DispatcherTimer to drain process output and handle completion on the UI thread
$script:PollTimer = New-Object System.Windows.Threading.DispatcherTimer
$script:PollTimer.Interval = [TimeSpan]::FromMilliseconds(60)
$script:PollTimer.Add_Tick({
    $lines = $script:Runner.DrainLines()
    if ($lines.Length -gt 0) {
        $chunk = ($lines -join "`r`n") + "`r`n"
        $ui['TxtOutput'].AppendText($chunk)
        if ([bool]$ui['ChkAutoScroll'].IsChecked) {
            $ui['TxtOutput'].ScrollToEnd()
        }
    }

    $elapsed = $script:Runner.Elapsed
    $elapsedStr = '{0:00}:{1:00}' -f [int]$elapsed.TotalMinutes, $elapsed.Seconds

    if ($script:Runner.HasExited) {
        $script:PollTimer.Stop()

        # Drain any trailing output
        $tail = $script:Runner.DrainLines()
        if ($tail.Length -gt 0) {
            $ui['TxtOutput'].AppendText(($tail -join "`r`n") + "`r`n")
            if ([bool]$ui['ChkAutoScroll'].IsChecked) { $ui['TxtOutput'].ScrollToEnd() }
        }

        $ctx = $script:ActiveRunContext
        $code = $script:Runner.ExitCode
        $script:ActiveRunContext = $null

        if ($null -ne $ctx -and $ctx.Cancelled) {
            Set-StatusIndicator -State 'Stopped' -Text "Stopped: $($ctx.Label)" -ElapsedText $elapsedStr
            Append-ConsoleLine "`r`n[launcher] Task stopped by user."
        } elseif ($code -eq 0) {
            Set-StatusIndicator -State 'Success' -Text "Succeeded: $($ctx.Label)" -ElapsedText $elapsedStr
            if (-not [string]::IsNullOrWhiteSpace($ctx.ExpectedCapture) -and (Test-Path $ctx.ExpectedCapture)) {
                Show-CapturePreview -Path $ctx.ExpectedCapture
            }
        } else {
            Set-StatusIndicator -State 'Error' -Text "Failed (exit $code): $($ctx.Label)" -ElapsedText $elapsedStr
        }

        Update-BinaryStatus
        Update-DependentControls
    } else {
        $ui['TxtElapsed'].Text = $elapsedStr
    }
})

# Wire reactive preview & UI updates
$onBuildFieldChanged = {
    if ($script:SuppressEvents) { return }
    $script:PreviewMode = 'Build'
    Update-DependentControls
    Update-CommandPreview
}

$onLaunchFieldChanged = {
    if ($script:SuppressEvents) { return }
    $script:PreviewMode = 'Launch'
    $script:SuppressEvents = $true
    try {
        $ui['CmbPreset'].SelectedIndex = -1
    } finally {
        $script:SuppressEvents = $false
    }
    Update-DependentControls
    Update-CommandPreview
}

$onGlobalFieldChanged = {
    if ($script:SuppressEvents) { return }
    Update-BinaryStatus
    Update-DependentControls
    Update-CommandPreview
}

$ui['CmbConfig'].Add_SelectionChanged($onGlobalFieldChanged)
$ui['CmbPlatform'].Add_SelectionChanged($onGlobalFieldChanged)

$ui['CmbProject'].Add_SelectionChanged($onBuildFieldChanged)
$ui['CmbTarget'].Add_SelectionChanged($onBuildFieldChanged)
$ui['CmbVerbosity'].Add_SelectionChanged($onBuildFieldChanged)
$ui['ChkRunTests'].Add_Click($onBuildFieldChanged)
$ui['ChkCheckShaders'].Add_Click($onBuildFieldChanged)
$ui['ChkNoShaderCache'].Add_Click($onBuildFieldChanged)
$ui['ChkNoBuild'].Add_Click($onBuildFieldChanged)
$ui['TxtTestFilter'].Add_TextChanged($onBuildFieldChanged)

$ui['CmbScene'].Add_SelectionChanged($onLaunchFieldChanged)
$ui['ChkBuildBeforeLaunch'].Add_Click($onLaunchFieldChanged)
$ui['ChkLimitFrames'].Add_Click($onLaunchFieldChanged)
$ui['TxtFrames'].Add_TextChanged($onLaunchFieldChanged)
$ui['ChkCapture'].Add_Click($onLaunchFieldChanged)
$ui['TxtCapturePath'].Add_TextChanged($onLaunchFieldChanged)
$ui['ChkShowLog'].Add_Click($onLaunchFieldChanged)
$ui['TxtExtraArgs'].Add_TextChanged($onLaunchFieldChanged)

# Presets events
$ui['CmbPreset'].Add_SelectionChanged({
    if ($script:SuppressEvents) { return }
    Apply-Preset -Preset $ui['CmbPreset'].SelectedItem
})

$ui['BtnSavePreset'].Add_Click({
    $name = Show-InputDialog -Title 'Save Launch Preset' -Prompt 'Enter a name for this preset:' -DefaultValue 'My Preset'
    if ([string]::IsNullOrWhiteSpace($name)) { return }

    foreach ($bp in $script:BuiltInPresets) {
        if ($bp.Name -eq $name) {
            [System.Windows.MessageBox]::Show("'$name' is a built-in preset name. Choose a different name.", 'Save Preset', 'OK', 'Warning') | Out-Null
            return
        }
    }

    # Replace existing custom preset with same name if present
    for ($i = $script:UserPresets.Count - 1; $i -ge 0; $i--) {
        if ($script:UserPresets[$i].Name -eq $name) {
            $script:UserPresets.RemoveAt($i)
        }
    }

    $preset = [pscustomobject]@{
        Name              = $name
        BuiltIn           = $false
        Config            = Get-ComboText $ui['CmbConfig']
        Platform          = Get-ComboText $ui['CmbPlatform']
        Scene             = Get-SelectedSceneId
        BuildBeforeLaunch = [bool]$ui['ChkBuildBeforeLaunch'].IsChecked
        LimitFrames       = [bool]$ui['ChkLimitFrames'].IsChecked
        Frames            = $ui['TxtFrames'].Text.Trim()
        Capture           = [bool]$ui['ChkCapture'].IsChecked
        CapturePath       = $ui['TxtCapturePath'].Text.Trim()
        ShowLog           = [bool]$ui['ChkShowLog'].IsChecked
        ExtraArgs         = $ui['TxtExtraArgs'].Text.Trim()
    }
    [void]$script:UserPresets.Add($preset)
    Populate-Presets -SelectName $name
    Save-LauncherState
})

$ui['BtnDeletePreset'].Add_Click({
    $sel = $ui['CmbPreset'].SelectedItem
    if ($null -eq $sel -or $sel.BuiltIn) { return }
    for ($i = $script:UserPresets.Count - 1; $i -ge 0; $i--) {
        if ($script:UserPresets[$i].Name -eq $sel.Name) {
            $script:UserPresets.RemoveAt($i)
        }
    }
    Populate-Presets
    Save-LauncherState
})

$ui['BtnRefreshScenes'].Add_Click({
    Populate-Scenes
    Update-CommandPreview
    Append-ConsoleLine '[launcher] Scene list refreshed.'
})

# Capture path helpers
$ui['BtnTimestampCapture'].Add_Click({
    $stamp = (Get-Date).ToString('yyyyMMdd_HHmmss')
    $ui['TxtCapturePath'].Text = "captures\frame_$stamp.png"
    $script:PreviewMode = 'Launch'
    Update-CommandPreview
})

$ui['BtnBrowseCapture'].Add_Click({
    $dlg = New-Object Microsoft.Win32.SaveFileDialog
    $dlg.Filter = 'PNG Image (*.png)|*.png|All Files (*.*)|*.*'
    $dlg.DefaultExt = '.png'
    $capturesDir = Join-Path $RepoRoot 'captures'
    if (-not (Test-Path $capturesDir)) { New-Item -ItemType Directory -Force -Path $capturesDir | Out-Null }
    $dlg.InitialDirectory = $capturesDir
    $dlg.FileName = 'frame.png'
    if ($dlg.ShowDialog() -eq $true) {
        $chosen = $dlg.FileName
        if ($chosen.StartsWith($RepoRoot + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
            $chosen = $chosen.Substring($RepoRoot.Length + 1)
        }
        $ui['TxtCapturePath'].Text = $chosen
        $script:PreviewMode = 'Launch'
        Update-CommandPreview
    }
})

# Build action buttons
$ui['BtnBuild'].Add_Click({
    $script:PreviewMode = 'Build'
    Update-CommandPreview
    $tokens = Get-BuildArgTokens
    $label = "$(Get-ComboText $ui['CmbTarget']) $(Get-ComboText $ui['CmbProject']) ($(Get-ComboText $ui['CmbConfig'])|$(Get-ComboText $ui['CmbPlatform']))"
    Start-ScriptJob -Label $label -ScriptPath $BuildScript -ScriptTokens $tokens
})

$ui['BtnQuickTests'].Add_Click({
    $script:PreviewMode = 'Build'
    $tokens = Get-BuildArgTokens -ProjectOverride 'Tests' -TargetOverride 'Build' -RunTestsOverride $true -CheckShadersOverride $false -NoBuildOverride ([bool]$ui['ChkNoBuild'].IsChecked)
    $ui['TxtCmdPreviewLabel'].Text = 'Build command:'
    $ui['TxtCmdPreview'].Text = Format-CommandString -Prefix '.\scripts\build.cmd' -Tokens $tokens
    Start-ScriptJob -Label "Tests ($(Get-ComboText $ui['CmbConfig'])|$(Get-ComboText $ui['CmbPlatform']))" -ScriptPath $BuildScript -ScriptTokens $tokens
})

$ui['BtnQuickShaders'].Add_Click({
    $script:PreviewMode = 'Build'
    $tokens = Get-BuildArgTokens -ProjectOverride 'Engine' -TargetOverride 'Build' -RunTestsOverride $false -CheckShadersOverride $true -NoBuildOverride ([bool]$ui['ChkNoBuild'].IsChecked)
    $ui['TxtCmdPreviewLabel'].Text = 'Build command:'
    $ui['TxtCmdPreview'].Text = Format-CommandString -Prefix '.\scripts\build.cmd' -Tokens $tokens
    Start-ScriptJob -Label "Check Shaders ($(Get-ComboText $ui['CmbConfig'])|$(Get-ComboText $ui['CmbPlatform']))" -ScriptPath $BuildScript -ScriptTokens $tokens
})

# Launch action buttons
function Invoke-EngineLaunch {
    param([Nullable[bool]]$BuildOverride = $null)

    if ([bool]$ui['ChkLimitFrames'].IsChecked) {
        $parsed = [uint64]0
        if (-not [uint64]::TryParse($ui['TxtFrames'].Text.Trim(), [ref]$parsed) -or $parsed -lt 1) {
            [System.Windows.MessageBox]::Show('Frames must be a positive integer (>= 1).', 'Invalid Frames', 'OK', 'Warning') | Out-Null
            return
        }
    }

    $expectedCapture = ''
    if ([bool]$ui['ChkCapture'].IsChecked) {
        $expectedCapture = $ui['TxtCapturePath'].Text.Trim()
        if ([string]::IsNullOrWhiteSpace($expectedCapture)) {
            [System.Windows.MessageBox]::Show('Enter a capture PNG output path or uncheck Capture.', 'Missing Capture Path', 'OK', 'Warning') | Out-Null
            return
        }
    }

    $script:PreviewMode = 'Launch'
    $tokens = Get-RunArgTokens -BuildOverride $BuildOverride
    $ui['TxtCmdPreviewLabel'].Text = 'Launch command:'
    $ui['TxtCmdPreview'].Text = Format-CommandString -Prefix '.\scripts\run.cmd' -Tokens $tokens
    Start-ScriptJob -Label "Engine ($(Get-ComboText $ui['CmbConfig'])|$(Get-ComboText $ui['CmbPlatform']))" -ScriptPath $RunScript -ScriptTokens $tokens -ExpectedCapture $expectedCapture
}

$ui['BtnLaunch'].Add_Click({ Invoke-EngineLaunch })
$ui['BtnLaunchNoBuild'].Add_Click({ Invoke-EngineLaunch -BuildOverride $false })

# Stop / Clear / Copy
$ui['BtnStop'].Add_Click({
    if ($script:Runner.IsRunning) {
        if ($null -ne $script:ActiveRunContext) {
            $script:ActiveRunContext.Cancelled = $true
        }
        $script:Runner.KillTree()
    }
})

$ui['BtnClearLog'].Add_Click({
    $ui['TxtOutput'].Clear()
})

$ui['BtnCopyCmd'].Add_Click({
    if (-not [string]::IsNullOrWhiteSpace($ui['TxtCmdPreview'].Text)) {
        [System.Windows.Clipboard]::SetText($ui['TxtCmdPreview'].Text)
        Append-ConsoleLine "[launcher] Copied to clipboard: $($ui['TxtCmdPreview'].Text)"
    }
})

# Capture preview buttons
$ui['BtnClosePreview'].Add_Click({
    $ui['CapturePreviewPanel'].Visibility = 'Collapsed'
})

$ui['BtnOpenCaptureImage'].Add_Click({
    if (-not [string]::IsNullOrWhiteSpace($script:LastCapturePath) -and (Test-Path $script:LastCapturePath)) {
        Start-Process -FilePath $script:LastCapturePath
    }
})

$ui['BtnRevealCapture'].Add_Click({
    if (-not [string]::IsNullOrWhiteSpace($script:LastCapturePath) -and (Test-Path $script:LastCapturePath)) {
        Start-Process -FilePath 'explorer.exe' -ArgumentList "/select,`"$($script:LastCapturePath)`""
    }
})

# Quick toolbar actions
$ui['BtnClearShaderCache'].Add_Click({
    $cacheDir = Join-Path $RepoRoot 'Engine\bin_shaders'
    if (Test-Path $cacheDir) {
        $items = @(Get-ChildItem -Path $cacheDir -Force -ErrorAction SilentlyContinue)
        $count = $items.Count
        if ($count -gt 0) {
            Remove-Item -Path (Join-Path $cacheDir '*') -Recurse -Force
            Append-ConsoleLine "[launcher] Cleared $count item(s) from Engine\bin_shaders\."
        } else {
            Append-ConsoleLine '[launcher] Engine\bin_shaders\ is already empty.'
        }
    } else {
        Append-ConsoleLine '[launcher] Engine\bin_shaders\ does not exist yet.'
    }
})

$ui['BtnOpenLog'].Add_Click({
    $logPath = Join-Path $RepoRoot 'Engine\Engine.log'
    if (Test-Path $logPath) {
        Start-Process -FilePath $logPath
    } else {
        Append-ConsoleLine '[launcher] Engine\Engine.log does not exist yet (run Engine or Check Shaders first).'
    }
})

$ui['BtnOpenCaptures'].Add_Click({
    $capturesDir = Join-Path $RepoRoot 'captures'
    if (-not (Test-Path $capturesDir)) {
        New-Item -ItemType Directory -Force -Path $capturesDir | Out-Null
    }
    Start-Process -FilePath 'explorer.exe' -ArgumentList "`"$capturesDir`""
})

$ui['BtnOpenRenderDoc'].Add_Click({
    if (Test-Path $RenderDocExe) {
        Start-Process -FilePath $RenderDocExe
    }
})

$ui['BtnOpenVS'].Add_Click({
    $slnPath = Join-Path $RepoRoot 'Engine.sln'
    if (Test-Path $slnPath) {
        Start-Process -FilePath $slnPath
    }
})

# Clean shutdown: save state and stop any running process
$window.Add_Closing({
    Save-LauncherState
    if ($script:Runner.IsRunning) {
        $script:Runner.KillTree()
    }
    $script:PollTimer.Stop()
})

# Safety net: catch any unexpected UI-thread exceptions instead of closing the window silently
[System.Windows.Threading.Dispatcher]::CurrentDispatcher.add_UnhandledException({
    param($sender, $eventArgs)
    $msg = $eventArgs.Exception.Message
    try {
        Append-ConsoleLine "[launcher] Unhandled UI error: $msg"
        Set-StatusIndicator -State 'Error' -Text 'Launcher error (see log)'
    } catch { }
    [System.Windows.MessageBox]::Show("Launcher encountered an unexpected error:`r`n`r`n$msg", 'Graphics-Engine Launcher Error', 'OK', 'Error') | Out-Null
    $eventArgs.Handled = $true
})

# Initialize UI state
Populate-Scenes
Load-LauncherState
Populate-Presets
Update-BinaryStatus
Update-DependentControls
Update-CommandPreview

if ($ValidateOnly) {
    $buildPreview = Format-CommandString -Prefix '.\scripts\build.cmd' -Tokens (Get-BuildArgTokens)
    $launchPreview = Format-CommandString -Prefix '.\scripts\run.cmd' -Tokens (Get-RunArgTokens)
    Write-Output "Launcher validation succeeded."
    Write-Output "Bound controls: $($ui.Count)"
    Write-Output "Scenes discovered: $($ui['CmbScene'].Items.Count)"
    Write-Output "Presets loaded: $($ui['CmbPreset'].Items.Count)"
    Write-Output "Build preview: $buildPreview"
    Write-Output "Launch preview: $launchPreview"
    $window.Close()
    exit 0
}

[void]$window.ShowDialog()
