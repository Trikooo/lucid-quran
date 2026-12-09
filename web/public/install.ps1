# Lucid Quran — Windows 1-line PowerShell installer
# Usage: irm https://raw.githubusercontent.com/Trikooo/lucid-quran/master/install.ps1 | iex

$ErrorActionPreference = 'Stop'

$ZipUrl = 'https://github.com/Trikooo/lucid-quran/releases/latest/download/LucidQuran-windows-x64.zip'
$InstallDir = Join-Path $env:LOCALAPPDATA 'LucidQuran'
$TempDir = Join-Path ([System.IO.Path]::GetTempPath()) ("lucid-quran-install-" + [System.Guid]::NewGuid().ToString('N').Substring(0, 8))
$ZipPath = Join-Path $TempDir 'LucidQuran-windows-x64.zip'
$ExtractDir = Join-Path $TempDir 'extracted'

try {
    New-Item -ItemType Directory -Path $TempDir -Force | Out-Null
    Write-Host 'Downloading Lucid Quran for Windows...' -ForegroundColor Cyan
    Invoke-WebRequest -Uri $ZipUrl -OutFile $ZipPath -UseBasicParsing

    Write-Host 'Extracting files...' -ForegroundColor Cyan
    Expand-Archive -LiteralPath $ZipPath -DestinationPath $ExtractDir -Force

    $PayloadDir = $ExtractDir
    $NestedDir = Join-Path $ExtractDir 'LucidQuran'
    if (Test-Path (Join-Path $NestedDir 'LucidQuran.exe')) {
        $PayloadDir = $NestedDir
    }
    if (-not (Test-Path (Join-Path $PayloadDir 'LucidQuran.exe'))) {
        throw 'Downloaded archive did not contain LucidQuran.exe.'
    }

    # Stop any running instance cleanly before replacing files
    Get-Process -Name 'LucidQuran' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 300

    Write-Host "Installing to $InstallDir..." -ForegroundColor Cyan
    New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
    Copy-Item -Path (Join-Path $PayloadDir '*') -Destination $InstallDir -Recurse -Force

    $ExePath = Join-Path $InstallDir 'LucidQuran.exe'

    # Create Start Menu shortcut
    $StartMenuDir = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'
    if (Test-Path $StartMenuDir) {
        $ShortcutPath = Join-Path $StartMenuDir 'Lucid Quran.lnk'
        $WshShell = New-Object -ComObject WScript.Shell
        $Shortcut = $WshShell.CreateShortcut($ShortcutPath)
        $Shortcut.TargetPath = $ExePath
        $Shortcut.WorkingDirectory = $InstallDir
        $Shortcut.Description = 'Lucid Quran — Fullscreen Madinah mushaf reader'
        $Shortcut.Save()
    }

    Write-Host "`nLucid Quran installed to $InstallDir" -ForegroundColor Green
    Write-Host 'Opening Lucid Quran...' -ForegroundColor Cyan
    Start-Process -FilePath $ExePath
} finally {
    if (Test-Path $TempDir) {
        Remove-Item -LiteralPath $TempDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}
