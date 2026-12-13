param(
    [ValidateSet('Configure','Build','Test')][string]$Action = 'Build',
    [int]$Jobs = 3,
    [string[]]$Targets = @()
)
$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot -Parent
$toolsRoot = $env:DENGUE_TOOLCHAIN_ROOT
if (!$toolsRoot) { $toolsRoot = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'ChatGPT/plugin fl studio/work' }
$env:DENGUE_TOOLCHAIN_ROOT = $toolsRoot
$compilers = Join-Path $toolsRoot 'toolchain/llvm-mingw-20261020-ucrt-x86_64/bin'
$cmake = Join-Path $toolsRoot 'toolchain/python/cmake/data/bin/cmake.exe'
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
$vsenv = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/2017/BuildTools/VC/Auxiliary/Build/vcvars64.bat'
if (!(Test-Path -LiteralPath $vsenv)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $vsdir = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $vsenv = Join-Path $vsdir 'VC/Auxiliary/Build/vcvars64.bat'
}
foreach ($line in (& cmd.exe /d /c ('"' + $vsenv + '" >nul && set'))) {
    if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($matches[1],$matches[2],'Process') }
}
$env:CC = Join-Path $compilers 'clang-cl.exe'
$env:CXX = $env:CC
$env:CL = '/clang:--target=x86_64-pc-windows-msvc'
$env:Path = "$compilers;$(Join-Path $toolsRoot 'toolchain/python/ninja/data/bin');$env:Path"
$build = Join-Path $project 'build'
switch ($Action) {
    'Configure' {
        & $cmake -S $project -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded "-DCMAKE_LINKER=$compilers/lld-link.exe" "-DFETCHCONTENT_SOURCE_DIR_JUCE=$toolsRoot/deps/JUCE" "-DPython3_EXECUTABLE=$((Get-Command python -CommandType Application | Select-Object -First 1).Source)"
    }
    'Build' {
        $argsBuild = @('--build', $build, '--parallel', $Jobs)
        if ($Targets.Count) { $argsBuild += '--target'; $argsBuild += $Targets }
        & $cmake @argsBuild
    }
    'Test' { & $ctest --test-dir $build --output-on-failure }
}
exit $LASTEXITCODE
