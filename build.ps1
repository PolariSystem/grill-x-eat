param(
    [string]$Zig = "$PSScriptRoot/.tools/ziglang/zig.exe",
    [string]$Python = "python",
    [switch]$Test
)
$ErrorActionPreference = "Stop"
Push-Location $PSScriptRoot
$oldPaths = $env:PYTHONPATH, $env:ZIG_LOCAL_CACHE_DIR, $env:ZIG_GLOBAL_CACHE_DIR
function Invoke-BuildTool {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed ($LASTEXITCODE)" }
}
try {
    $env:PYTHONPATH = "$PSScriptRoot/.tools;$env:PYTHONPATH"
    $env:ZIG_LOCAL_CACHE_DIR = "$PSScriptRoot/out/cache"
    $env:ZIG_GLOBAL_CACHE_DIR = "$PSScriptRoot/out/global"
    $package = "out/grill-x-eat"
    $plugins = "$package/romfs/nativeNX/plugins"
    New-Item -ItemType Directory -Path $plugins, dist -Force | Out-Null
    $options = @('cc','-target','arm-freestanding-eabihf','-mcpu=cortex_a15','-marm','-fPIC','-nostdlib')
    Invoke-BuildTool $Zig ($options + @('-c','src/start.S','-o','out/start.o'))
    Invoke-BuildTool $Zig ($options + @('-std=c11','-O2','-mfloat-abi=hard','-mfpu=vfpv3-d16',
        '-ffreestanding','-fno-builtin','-fno-vectorize','-fno-slp-vectorize','-fno-stack-protector',
        '-fvisibility=hidden','-fno-unwind-tables','-fno-asynchronous-unwind-tables','-Wall','-Wextra',
        '-Werror','-c','src/plugin.c','-o','out/plugin.o'))
    Invoke-BuildTool $Zig @('cc','-target','arm-linux-musleabihf','-mcpu=cortex_a15','-nostdlib','-shared',
        '-Wl,-T,build/nro.ld','-Wl,--hash-style=sysv','-Wl,-z,max-page-size=0x1000',
        '-Wl,-soname,grill_x_eat.nro','out/start.o','out/plugin.o','-o','out/grill_x_eat.elf')
    Invoke-BuildTool $Python @('build/elf2nro.py','out/grill_x_eat.elf',"$plugins/grill_x_eat.nro")
    Copy-Item -LiteralPath manifest.json, LICENSE -Destination $package -Force
    if ($Test) { Invoke-BuildTool $Python @('tests/test_nro.py') }
    $version = (Get-Content -Raw manifest.json | ConvertFrom-Json).version
    Invoke-BuildTool $Python @('build/package.py', $package, "dist/grill-x-eat-$version.zip")
} finally {
    $env:PYTHONPATH, $env:ZIG_LOCAL_CACHE_DIR, $env:ZIG_GLOBAL_CACHE_DIR = $oldPaths
    Pop-Location
}
