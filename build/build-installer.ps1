# KeyFlow - one-command Windows installer build (Milestone 8).
#
# Run this ONCE on a Windows 10/11 PC (or on a GitHub Actions
# windows-latest runner - see .github/workflows/windows-build.yml).
# It does, in order:
#   1. msbuild the TSF DLL (Release, x64)
#   2. dotnet publish the WPF settings app (Release, win-x64)
#   3. iscc the Inno Setup installer -> release\KeyFlow-Setup-1.1.0.exe
#   4. verify the Setup exe exists and print its size
#
# It FAILS LOUDLY on any step: a non-zero exit code stops the script
# immediately and prints the exact failing command. It NEVER prints
# success unless the Setup exe actually exists at the end.
#
# Requirements (see build/WINDOWS_BUILD.md Step 0):
#   Visual Studio 2022 (Desktop development with C++, Windows SDK
#   10.0.19041.0), .NET 8 SDK, Inno Setup 6.
# Run from the "x64 Native Tools Command Prompt for VS 2022" if
# msbuild is not on your PATH - the script also tries vswhere.
# No network calls, no secrets, no code signing (the installer is
# unsigned - Windows SmartScreen will warn; see docs/INSTALLER.md).

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$ProjectRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Version = '1.1.0'
$ExpectedGuid = '03C06D6B-BD4E-4DE3-81FA-12EAFF0CAFDE'

function Invoke-Step {
    param([string]$Name, [string]$Command, [string[]]$Arguments)
    Write-Host "`n=== $Name ===" -ForegroundColor Cyan
    Write-Host "  $Command $($Arguments -join ' ')"
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Name FAILED: '$Command $($Arguments -join ' ')' exited with code $LASTEXITCODE. Fix the error above - do not run the installer."
    }
    Write-Host "  OK: $Name" -ForegroundColor Green
}

function Find-Tool {
    param([string]$Name, [string[]]$FallbackPaths)
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($p in $FallbackPaths) {
        if (Test-Path $p) { return $p }
    }
    throw "Required tool '$Name' was not found. Install it first (see build/WINDOWS_BUILD.md Step 0), then run this script again."
}

function Find-MsBuild {
    $cmd = Get-Command msbuild -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $found = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' 2>$null |
            Select-Object -First 1
        if ($found -and (Test-Path $found)) { return $found }
    }
    throw "msbuild was not found. Install Visual Studio 2022 (Desktop development with C++) or run this script from the 'x64 Native Tools Command Prompt for VS 2022'."
}

Write-Host "KeyFlow $Version - installer build" -ForegroundColor Cyan
Write-Host "Project root: $ProjectRoot"

# --- Step 0: verify the GUIDs (verify-only - never regenerate) ---
Write-Host "`n=== Step 0: verify GUIDs (do NOT regenerate) ===" -ForegroundColor Cyan
# NOTE (fixed 2026-12-08): the old check searched BOTH files for the
# literal GUID string and required 2 hits - but DllMain.cpp never
# contains the literal string, it uses the CLSID_KeyFlowTextService
# symbol defined in the header. So the old check failed on every run
# at Step 0, before any compiling started (that is why the GitHub
# builds died in ~25 seconds). The check below tests what is actually
# true: the literal GUID is defined in the header, and DllMain.cpp
# uses that CLSID symbol. GUIDs are still never regenerated here.
$headerHasGuid = @(Select-String -Path "$ProjectRoot\src\tsf\KeyFlowTextService.h" -Pattern $ExpectedGuid -SimpleMatch).Count -ge 1
$dllMainUsesClsid = @(Select-String -Path "$ProjectRoot\src\tsf\DllMain.cpp" -Pattern 'CLSID_KeyFlowTextService' -SimpleMatch).Count -ge 1
if (-not $headerHasGuid) {
    throw "GUID check FAILED: class GUID $ExpectedGuid was not found in KeyFlowTextService.h. Stop - do not rebuild with different GUIDs (see build/WINDOWS_BUILD.md Step 2)."
}
if (-not $dllMainUsesClsid) {
    throw "GUID check FAILED: DllMain.cpp does not use CLSID_KeyFlowTextService. Stop - do not rebuild with different GUIDs (see build/WINDOWS_BUILD.md Step 2)."
}
Write-Host "  OK: class GUID $ExpectedGuid defined in service header and used by DllMain."

$msbuild = Find-MsBuild
$dotnet = Find-Tool 'dotnet' @()
$iscc = Find-Tool 'iscc' @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe")
Write-Host "  msbuild: $msbuild"
Write-Host "  dotnet:  $dotnet"
Write-Host "  iscc:    $iscc"

# --- Step 1: TSF DLL ---
# NOTE (fixed 2026-12-10): the project file asks for Windows SDK
# 10.0.19041.0, but the GitHub windows-latest runner (VS 18) does not
# have that old SDK installed - the build failed with MSB8036 in 40s.
# So detect the newest SDK actually installed on this machine and
# pass it to msbuild, instead of hard-coding 10.0.19041.0. The code
# uses no SDK-version-specific APIs, so a newer SDK is safe.
$sdkLib = "${env:ProgramFiles(x86)}\Windows Kits\10\Lib"
$sdkVersion = $null
if (Test-Path $sdkLib) {
    $sdkVersion = @(Get-ChildItem $sdkLib -Directory | Where-Object { $_.Name -match '^10\.0\.\d+\.0$' } | Sort-Object Name -Descending | Select-Object -First 1).Name
}
if (-not $sdkVersion) { throw "Step 1 FAILED: no Windows SDK 10.0.x found under $sdkLib. Install a Windows SDK (see build/WINDOWS_BUILD.md Step 0)." }
Write-Host "  Using Windows SDK: $sdkVersion"
Invoke-Step 'Step 1: build TSF DLL (Release x64)' $msbuild @(
    "$ProjectRoot\src\tsf\KeyFlowTSF.vcxproj",
    '/p:Configuration=Release', '/p:Platform=x64', "/p:WindowsTargetPlatformVersion=$sdkVersion", '/nologo', '/verbosity:minimal'
)
$dll = "$ProjectRoot\src\tsf\x64\Release\KeyFlowTSF.dll"
if (-not (Test-Path $dll)) { throw "Step 1 FAILED: msbuild reported success but $dll does not exist." }
Write-Host "  OK: $dll ($( (Get-Item $dll).Length ) bytes)"

# --- Step 2: settings app ---
Invoke-Step 'Step 2: publish settings app' $dotnet @(
    'publish', "$ProjectRoot\src\app\KeyFlow.Settings.csproj",
    '-c', 'Release', '-r', 'win-x64', '--self-contained', 'false', '--nologo'
)
$exe = "$ProjectRoot\src\app\bin\Release\net8.0-windows\win-x64\publish\KeyFlow.Settings.exe"
if (-not (Test-Path $exe)) { throw "Step 2 FAILED: dotnet publish reported success but $exe does not exist." }
Write-Host "  OK: $exe ($( (Get-Item $exe).Length ) bytes)"

# --- Step 3: installer ---
Invoke-Step 'Step 3: build installer (Inno Setup)' $iscc @("$ProjectRoot\installer\keyflow.iss")
$setup = "$ProjectRoot\release\KeyFlow-Setup-$Version.exe"
if (-not (Test-Path $setup)) { throw "Step 3 FAILED: iscc reported success but $setup does not exist." }

# --- Step 4: verify ---
Write-Host "`n=== Step 4: verify ===" -ForegroundColor Cyan
$size = (Get-Item $setup).Length
Write-Host "  OK: $setup"
Write-Host "  Size: $size bytes ($([math]::Round($size / 1MB, 2)) MB)"
Write-Host "`nBUILD SUCCEEDED. Double-click $setup to install (see docs/INSTALLER.md)." -ForegroundColor Green
