# Trusted developer-only Windows build and full parity tests.
# Requires locally installed CMake, MSVC, OpenSSL Crypto, SQLite3, libcurl, zlib and Python.
[CmdletBinding()]
param(
    [string]$BuildDir = "build",
    [ValidateSet("Debug","Release","RelWithDebInfo","MinSizeRel")]
    [string]$Config = "Debug",
    [string]$OpenSSLRoot,
    [string]$SQLiteRoot,
    [string]$CurlRoot,
    [string]$ZlibRoot,
    [string]$Godot,
    [string]$ToolchainFile,
    [string]$TempRoot,
    [string]$Python = "python"
)
$ErrorActionPreference = "Stop"
$Repo = Split-Path -Parent $PSScriptRoot
function Assert-Exit([string]$Step) {
    if ($LASTEXITCODE -ne 0) { throw "$Step failed (exit code $LASTEXITCODE)" }
}
Push-Location $Repo
try {
    $Configure = @("-S", ".", "-B", $BuildDir)
    if ($OpenSSLRoot) { $Configure += "-DOPENSSL_ROOT_DIR=$OpenSSLRoot" }
    if ($SQLiteRoot) { $Configure += "-DSQLite3_ROOT=$SQLiteRoot" }
    if ($CurlRoot) { $Configure += "-DCURL_ROOT=$CurlRoot" }
    if ($ZlibRoot) { $Configure += "-DZLIB_ROOT=$ZlibRoot" }
    if ($ToolchainFile) { $Configure += "-DCMAKE_TOOLCHAIN_FILE=$ToolchainFile" }
    & cmake @Configure
    Assert-Exit "CMake configure"
    & cmake --build $BuildDir --config $Config
    Assert-Exit "CMake build"
    & ctest --test-dir $BuildDir -C $Config --output-on-failure
    Assert-Exit "CTest"
    $Check = @("-m", "tools.native_check", "--build-dir", $BuildDir, "--config", $Config)
    if ($Godot) { $Check += @("--godot", $Godot) }
    if ($TempRoot) { $Check += @("--temp-root", $TempRoot) }
    & $Python @Check
    Assert-Exit "Native/Python parity and Windows vault test"
} finally {
    Pop-Location
}
