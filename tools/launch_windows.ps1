# Local-only player/developer launcher. No dependency downloads, workflows or uploads.
[CmdletBinding()]
param(
    [string]$Godot = "godot",
    [string]$BuildDir = "build",
    [ValidateSet("Debug","Release","RelWithDebInfo","MinSizeRel")]
    [string]$Config = "Release",
    [string]$Library = (Join-Path $env:LOCALAPPDATA "DatingSimEngine\native-library"),
    [string]$ToolchainFile,
    [string]$OpenSSLRoot,
    [string]$SQLiteRoot,
    [string]$CurlRoot,
    [string]$ZlibRoot,
    [switch]$Rebuild,
    [switch]$Validate,
    [switch]$NoLaunch
)
$ErrorActionPreference = "Stop"
$Repo = Split-Path -Parent $PSScriptRoot
function Assert-Exit([string]$Step) {
    if ($LASTEXITCODE -ne 0) { throw "$Step failed (exit code $LASTEXITCODE)." }
}
function Find-Output([string]$Name) {
    foreach ($Directory in @((Join-Path $BuildDir $Config), $BuildDir)) {
        $Candidate = Join-Path $Directory $Name
        if (Test-Path -LiteralPath $Candidate -PathType Leaf) { return (Resolve-Path -LiteralPath $Candidate).Path }
    }
    return $null
}
Push-Location $Repo
try {
    $GodotExe = $null
    if (!$NoLaunch -or $Validate) { $GodotExe = (Get-Command $Godot -CommandType Application -ErrorAction Stop).Source }
    $manager = Find-Output "dating_manager.exe"
    $decoder = Find-Output "dating_decode.exe"
    if ($Rebuild -or !$manager -or !$decoder -or $Validate) {
        if ($ToolchainFile -and !(Test-Path -LiteralPath $ToolchainFile -PathType Leaf)) { throw "Local toolchain file missing." }
        $Configure = @("-S", ".", "-B", $BuildDir, "-DCMAKE_BUILD_TYPE=$Config")
        if ($ToolchainFile) { $Configure += @("-DCMAKE_TOOLCHAIN_FILE=$ToolchainFile", "-DVCPKG_MANIFEST_MODE=OFF") }
        if ($OpenSSLRoot) { $Configure += "-DOPENSSL_ROOT_DIR=$OpenSSLRoot" }
        if ($SQLiteRoot) { $Configure += "-DSQLite3_ROOT=$SQLiteRoot" }
        if ($CurlRoot) { $Configure += "-DCURL_ROOT=$CurlRoot" }
        if ($ZlibRoot) { $Configure += "-DZLIB_ROOT=$ZlibRoot" }
        & cmake @Configure
        Assert-Exit "CMake configure (install local dependencies first)"
        if ($Validate) {
            & cmake --build $BuildDir --config $Config
            Assert-Exit "Native build"
            & python -m tools.native_check --build-dir $BuildDir --config $Config --godot $GodotExe
            Assert-Exit "Local regression"
        } else {
            & cmake --build $BuildDir --config $Config --target dating_manager dating_decode
            Assert-Exit "Native engine build"
        }
        $manager = Find-Output "dating_manager.exe"
        $decoder = Find-Output "dating_decode.exe"
    }
    if (!$manager -or !$decoder) { throw "Expected engine and decoder executables not found." }
    if ((Split-Path -Parent $manager) -ne (Split-Path -Parent $decoder)) { throw "Engine and decoder must be siblings." }
    if (!$NoLaunch) {
        & $GodotExe --path (Join-Path $Repo "presentation") -- --manager $manager --library $Library
        Assert-Exit "Godot"
    }
} finally { Pop-Location }
