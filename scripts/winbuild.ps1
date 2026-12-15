param(
    [string]$Target = "slipstream-bin",
    [string]$Channel = "Mochi",
    [int]$BuildId = 0,
    [int]$Jobs = 0,
    [switch]$ConfigureOnly,
    [switch]$Reconfigure,
    [switch]$Package,
    [switch]$NoPackage,
    [switch]$Installer
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repoRoot "build-windows-native"

function Find-VisualStudio {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $found = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($found -and (Test-Path $found)) {
            return $found.Trim()
        }
    }
    throw "Visual Studio with C++ x64 build tools not found."
}

function Import-VcVars64([string]$vsPath) {
    $vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
    if (-not (Test-Path $vcvars)) {
        throw "vcvars64.bat not found at $vcvars"
    }
    $lines = cmd.exe /d /c "`"$vcvars`" >nul && set"
    if ($LASTEXITCODE -ne 0) {
        throw "vcvars64.bat failed with exit code $LASTEXITCODE"
    }
    foreach ($line in $lines) {
        $idx = $line.IndexOf('=')
        if ($idx -gt 0) {
            $k = $line.Substring(0, $idx)
            $v = $line.Substring($idx + 1)
            [Environment]::SetEnvironmentVariable($k, $v, "Process")
        }
    }
}

function Find-VulkanSdk {
    if ($env:VULKAN_SDK -and (Test-Path (Join-Path $env:VULKAN_SDK "Lib\vulkan-1.lib"))) {
        return $env:VULKAN_SDK
    }
    $roots = Get-ChildItem "C:\VulkanSDK" -Directory -ErrorAction SilentlyContinue |
             Sort-Object Name -Descending
    foreach ($r in $roots) {
        if (Test-Path (Join-Path $r.FullName "Lib\vulkan-1.lib")) {
            return $r.FullName
        }
    }
    throw "Vulkan SDK not found (expected VULKAN_SDK or C:\VulkanSDK\*\Lib\vulkan-1.lib)."
}

function Ensure-Venv([string]$root) {
    $venvDir = Join-Path $root ".venv"
    $venvPy = Join-Path $venvDir "Scripts\python.exe"
    if (-not (Test-Path $venvPy)) {
        Write-Host "[winbuild] Creating .venv..."
        & python -m venv $venvDir
        if ($LASTEXITCODE -ne 0) { throw "Failed to create Python venv." }
    }
    & $venvPy -c "import llsd" 2>$null
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[winbuild] Installing scripts/requirements.txt into .venv..."
        & $venvPy -m pip install --quiet -r (Join-Path $root "scripts\requirements.txt")
        if ($LASTEXITCODE -ne 0) { throw "Failed to install Python requirements." }
    }
    return $venvPy
}

Push-Location $repoRoot
try {
    $vsPath = Find-VisualStudio
    Write-Host "[winbuild] Visual Studio: $vsPath"
    Import-VcVars64 $vsPath

    $extraPaths = @()
    $llvmBin = Join-Path $vsPath "VC\Tools\Llvm\x64\bin"
    if (Test-Path (Join-Path $llvmBin "clang-cl.exe")) {
        $extraPaths += $llvmBin
    } elseif (Test-Path "C:\Program Files\LLVM\bin\clang-cl.exe") {
        $extraPaths += "C:\Program Files\LLVM\bin"
    }
    $ninjaBin = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
    if (Test-Path (Join-Path $ninjaBin "ninja.exe")) {
        $extraPaths += $ninjaBin
    }

    $vkSdk = Find-VulkanSdk
    Write-Host "[winbuild] Vulkan SDK: $vkSdk"
    $vkBin = Join-Path $vkSdk "Bin"
    $vkLib = Join-Path $vkSdk "Lib\vulkan-1.lib"
    $extraPaths += $vkBin

    $venvPy = Ensure-Venv $repoRoot
    $venvBin = Split-Path -Parent $venvPy
    $extraPaths += $venvBin

    $cargoBin = if ($env:CARGO_HOME) { Join-Path $env:CARGO_HOME "bin" } else { Join-Path $env:USERPROFILE ".cargo\bin" }
    if (Test-Path (Join-Path $cargoBin "cargo.exe")) {
        $extraPaths += $cargoBin
    }

    $env:PATH = (($extraPaths -join ";") + ";" + $env:PATH)
    $env:PYTHON = $venvPy
    $env:PYTHONUTF8 = "1"

    foreach ($tool in @("cmake", "ninja", "clang-cl", "lld-link", "llvm-lib", "glslc", "glslangValidator", "cargo")) {
        if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
            throw "Required tool '$tool' not found on PATH."
        }
    }

    $buildNinja = Join-Path $buildDir "build.ninja"
    $versionStale = $false
    $srcVerFile = Join-Path $repoRoot "indra\newview\VIEWER_VERSION.txt"
    $genVerFile = Join-Path $buildDir "newview\viewer_version.txt"
    if ((Test-Path $srcVerFile) -and (Test-Path $genVerFile)) {
        $wantVer = (Get-Content $srcVerFile -Raw).Trim()
        $haveVer = (Get-Content $genVerFile -Raw).Trim()
        if ($haveVer -notlike "$wantVer.*") {
            Write-Host "[winbuild] Version changed ($haveVer -> $wantVer.$BuildId); reconfiguring..."
            $versionStale = $true
        }
    }
    if ($Reconfigure -or $versionStale -or -not (Test-Path $buildNinja)) {
        Write-Host "[winbuild] Configuring preset windows-native..."
        $cmakeArgs = @(
            "-S", "indra",
            "--preset", "windows-native",
            "-DVulkan_LIBRARY=$vkLib",
            "-DPython3_EXECUTABLE=$venvPy",
            "-DVIEWER_CHANNEL=$Channel",
            "-DVIEWER_BUILD_ID=$BuildId"
        )
        if ($env:SL_3P_CACHE) {
            $cmakeArgs += "-DSL_3P_CACHE=$env:SL_3P_CACHE"
        }
        if ($env:UPDATE_PUBKEY_HEX) {
            $cmakeArgs += "-DUPDATE_PUBKEY_HEX=$env:UPDATE_PUBKEY_HEX"
        }
        & cmake @cmakeArgs
        if ($LASTEXITCODE -ne 0) {
            throw "CMake configure failed with exit code $LASTEXITCODE"
        }
    }

    if ($ConfigureOnly) {
        Write-Host "[winbuild] Configure complete."
        return
    }

    $ninjaArgs = @("-C", $buildDir)
    if ($Jobs -gt 0) {
        $ninjaArgs += "-j$Jobs"
    }
    if ($Target -and $Target -ne "all") {
        $ninjaArgs += $Target
    }

    Write-Host "[winbuild] Building ($Target)..."
    & ninja @ninjaArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Ninja build failed with exit code $LASTEXITCODE"
    }

    $doPackage = $Installer -or $Package -or (-not $NoPackage)
    if ($doPackage) {
        $stageDir = Join-Path $buildDir "package\Mochi_win64"
        if (Test-Path $stageDir) {
            Remove-Item -Recurse -Force $stageDir
        }
        New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
        Write-Host "[winbuild] Staging package to $stageDir..."
        $newviewBuild = Join-Path $buildDir "newview"
        $newviewSrc = Join-Path $repoRoot "indra\newview"
        Push-Location $newviewBuild
        try {
            & $venvPy (Join-Path $newviewSrc "viewer_manifest.py") `
                "--actions=copy package" `
                "--arch=x86_64" `
                "--platform=windows" `
                "--artwork=$newviewSrc" `
                "--openal=ON" `
                "--tracy=OFF" `
                "--build=$newviewBuild" `
                "--buildtype=Release" `
                "--channel=$Channel" `
                "--configuration=." `
                "--dest=$stageDir" `
                "--grid=agni" `
                "--source=$newviewSrc" `
                "--versionfile=$(Join-Path $newviewBuild 'viewer_version.txt')"
            if ($LASTEXITCODE -ne 0) {
                throw "viewer_manifest.py failed with exit code $LASTEXITCODE"
            }
        } finally {
            Pop-Location
        }
        Write-Host "[winbuild] Staged viewer: $(Join-Path $stageDir 'MochiViewer.exe')"

        if ($Installer) {
            $baseVer = (Get-Content (Join-Path $newviewSrc "VIEWER_VERSION.txt") -Raw).Trim()
            $fileVer = "$baseVer.$BuildId"
            $instOut = Join-Path $buildDir "package\Mochi_${baseVer}_win64_Setup.exe"
            & (Join-Path $PSScriptRoot "make_installer.ps1") `
                -StageDir $stageDir `
                -OutFile $instOut `
                -FileVersion $fileVer `
                -DisplayVersion $baseVer `
                -AppName "Mochi"
            if ($LASTEXITCODE -ne 0) {
                throw "make_installer.ps1 failed with exit code $LASTEXITCODE"
            }
        }
    }
} finally {
    Pop-Location
}
