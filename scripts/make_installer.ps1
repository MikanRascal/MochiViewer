param(
    [Parameter(Mandatory = $true)]
    [string]$StageDir,
    [Parameter(Mandatory = $true)]
    [string]$OutFile,
    [Parameter(Mandatory = $true)]
    [string]$FileVersion,
    [Parameter(Mandatory = $true)]
    [string]$DisplayVersion,
    [string]$AppName = "Mochi"
)

$ErrorActionPreference = "Stop"

function Find-MakeNsis {
    $cmd = Get-Command "makensis.exe" -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($p in @(
        (Join-Path $env:LOCALAPPDATA "Programs\NSIS\makensis.exe"),
        "C:\Program Files (x86)\NSIS\makensis.exe",
        "C:\Program Files\NSIS\makensis.exe"
    )) {
        if (Test-Path $p) { return $p }
    }
    throw "makensis.exe not found. Install NSIS 3 (e.g. 'choco install nsis' or 'winget install NSIS.NSIS')."
}

$stage = (Resolve-Path $StageDir).Path
$viewerExe = Join-Path $stage "MochiViewer.exe"
if (-not (Test-Path $viewerExe)) {
    throw "make_installer.ps1: $stage does not contain MochiViewer.exe"
}

$makensis = Find-MakeNsis
$repoRoot = Split-Path -Parent $PSScriptRoot
$assets = Join-Path $repoRoot "indra\newview\installers\windows"
$nsi = Join-Path $assets "slipstream_installer.nsi"
if (-not (Test-Path $nsi)) {
    throw "make_installer.ps1: missing NSIS script at $nsi"
}

$outFull = [System.IO.Path]::GetFullPath($OutFile)
$outDir = Split-Path -Parent $outFull
if ($outDir -and -not (Test-Path $outDir)) {
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
}

$listsDir = Join-Path ([System.IO.Path]::GetTempPath()) ("mochi-nsis-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force -Path $listsDir | Out-Null

try {
    $installLines = New-Object System.Collections.Generic.List[string]
    $uninstallLines = New-Object System.Collections.Generic.List[string]

    $entries = Get-ChildItem -LiteralPath $stage -Force | Sort-Object Name
    foreach ($entry in $entries) {
        if ($entry.Name -eq "installers" -or $entry.Name -like "*.iss") {
            continue
        }
        if ($entry.PSIsContainer) {
            $installLines.Add(('File /r "{0}"' -f $entry.FullName))
            $uninstallLines.Add(('D {0}' -f $entry.Name))
        } else {
            $installLines.Add(('File "{0}"' -f $entry.FullName))
            $uninstallLines.Add(('F {0}' -f $entry.Name))
        }
    }

    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText((Join-Path $listsDir "install_list.nsh"), ($installLines -join "`r`n") + "`r`n", $utf8NoBom)
    [System.IO.File]::WriteAllText((Join-Path $listsDir "uninstall_list.txt"), ($uninstallLines -join "`r`n") + "`r`n", $utf8NoBom)

    Write-Host "[installer] Building $outFull with $makensis..."
    & $makensis `
        "/V2" `
        "/INPUTCHARSET" "UTF8" `
        "/DVERSION=$FileVersion" `
        "/DDISPLAY_VERSION=$DisplayVersion" `
        "/DSRCDIR=$stage" `
        "/DOUTFILE=$outFull" `
        "/DASSETS=$assets" `
        "/DLISTS=$listsDir" `
        "/DAPP_NAME=$AppName" `
        $nsi
    if ($LASTEXITCODE -ne 0) {
        throw "makensis failed with exit code $LASTEXITCODE"
    }
    if (-not (Test-Path $outFull)) {
        throw "makensis exited 0 but did not create $outFull"
    }
    $sizeMb = [Math]::Round((Get-Item $outFull).Length / 1MB, 1)
    Write-Host "[installer] Created $outFull ($sizeMb MB)"
} finally {
    if (Test-Path $listsDir) {
        Remove-Item -Recurse -Force $listsDir
    }
}
