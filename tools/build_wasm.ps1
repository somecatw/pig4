param(
    [string]$Emsdk = $env:EMSDK,
    [string]$QtWasm = $env:QT_WASM_PATH,
    [string]$QtHost = $env:QT_HOST_PATH,
    [int]$Jobs = 8,
    [switch]$Package
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (!$Emsdk) { $Emsdk = "$root/build/wasm-env/toolchain" }
if (!$QtWasm) { $QtWasm = "$root/build/wasm-env/qt" }
if (!$QtHost) { $QtHost = "E:/qtlib/6.8.3/msvc2022_64" }

$toolchain = (Resolve-Path "$QtWasm/lib/cmake/Qt6/qt.toolchain.cmake").Path
$hostPath = (Resolve-Path $QtHost).Path
$sdk = (Resolve-Path $Emsdk).Path
$out = "$root/build/wasm"
$previous = @{}
foreach ($name in 'PATH','EMSDK','EM_CONFIG','EMSDK_PYTHON','EMSDK_NODE') {
    $previous[$name] = [Environment]::GetEnvironmentVariable($name)
}
try {
    $env:EMSDK = $sdk
    $env:EM_CONFIG = (Resolve-Path "$sdk/.emscripten").Path
    $env:PATH = "$sdk/upstream/emscripten;$env:PATH"
    if (!$env:EMSDK_PYTHON) { $env:EMSDK_PYTHON = (Get-Command python).Source }
    if (!$env:EMSDK_NODE) { $env:EMSDK_NODE = (Get-Command node).Source }
    $options = @()
    $ninja = Join-Path $hostPath "../../Tools/Ninja/ninja.exe"
    if (Test-Path $ninja) {
        $options += "-DCMAKE_MAKE_PROGRAM=$((Resolve-Path $ninja).Path)"
    }
    cmake -S $root -B $out -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$toolchain" `
        "-DQT_HOST_PATH=$hostPath" "-DCMAKE_BUILD_TYPE=Release" @options
    if ($LASTEXITCODE) { throw "WebAssembly configuration failed" }
    cmake --build $out --parallel $Jobs
    if ($LASTEXITCODE) { throw "WebAssembly build failed" }
    if ($Package) {
        & $env:EMSDK_PYTHON "$PSScriptRoot/package_wasm.py" $out
        if ($LASTEXITCODE) { throw "WebAssembly packaging failed" }
    }
} finally {
    foreach ($name in $previous.Keys) {
        [Environment]::SetEnvironmentVariable($name, $previous[$name])
    }
}
