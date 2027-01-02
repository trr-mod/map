# Builds the mod into dist\, laid out like the game's folder: dist\1\mods\map.dll for Tomb Raider I, dist\2 for II, dist\3 for
# III. It is the same file: it asks which game it is in. The first time it downloads the compiler (tools\get-toolchain.ps1),
# unless the loader's repository, tr-mod-loader, is beside this one and has it.
#   .\build.ps1          build
#   .\build.ps1 -Test    build, then run the tests. Some need the game (its folder is only read: they work on copies in
#                        build\run-...), one also the built loader; what is missing is skipped, and said.
param(
    [switch]$Test,
    [string]$Game = "${env:ProgramFiles(x86)}\Steam\steamapps\common\Tomb Raider I-III Remastered",
    [string]$Loader = "$PSScriptRoot\..\tr-mod-loader\dist"
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$bin = & "$PSScriptRoot\tools\get-toolchain.ps1"
$env:PATH = "$bin;$env:PATH"
'dist\1\mods', 'dist\2\mods', 'dist\3\mods', 'build\tests', 'build\obj\src', 'build\obj\tests' | ForEach-Object { New-Item -ItemType Directory -Force $_ | Out-Null }
# The texts first: a wrong one is found before anything is built.
& "$PSScriptRoot\tools\check-lang.ps1" lang (Get-ChildItem src\* -Include *.cpp, *.h, *.rc)
if ($LASTEXITCODE) { exit 1 }
& "$PSScriptRoot\tools\version.ps1" | Out-Null   # (it stops if the version is not the same everywhere)
$goal = if ($Test) { 'tests' } else { 'all' }
& mingw32-make --no-print-directory -O "-j$env:NUMBER_OF_PROCESSORS" $goal
if ($LASTEXITCODE) { Write-Host 'BUILD FAILED' -ForegroundColor Red; exit 1 }
foreach ($n in 2, 3) { Copy-Item dist\1\mods\map.dll dist\$n\mods\map.dll }
Write-Host 'built: map.dll in dist\1\mods, dist\2\mods, dist\3\mods'
if (-not $Test) { exit 0 }

# Each test is a program with a folder of its own, all at the same time. Every run gets a new build\run-... (nothing is
# deleted here; build\ can be thrown away at any time).
$scratch = "$PSScriptRoot\build\run-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
New-Item -ItemType Directory $scratch | Out-Null
function Skip($what) { Write-Host "SKIPPED: $what" -ForegroundColor Yellow }
$supported = @{ 1 = '979990F9', '5BB06D27', '409A9010'; 2 = 'C91E8FE7', '961B9E39', '81257977'; 3 = '067A1861', '76F41250', '26590BE8' }   # how the SHA-256 of each game's supported builds starts: Steam's, GOG's, the Gold Edition's
$levels = @{ 1 = @(@('LEVEL1.PHD', '1'), @('LEVEL4.PHD', '5'), @('LEVEL10B.PHD', '14')); 2 = @(@('WALL.TR2', '1'), @('MONASTRY.TR2', '12'), @('VENICE.TR2', '3'), @('OPERA.TR2', '4'), @('FLOATING.TR2', '16')); 3 = @(@('JUNGLE.TR2', '1'), @('ROOFS.TR2', '9'), @('QUADCHAS.TR2', '3'), @('RAPIDS.TR2', '7')) }
$runs = @()
foreach ($n in 1, 2, 3) {
    # (with a loader installed the game's own file is tombN_orig.dll)
    $dll = @("$Game\$n\tomb${n}_orig.dll", "$Game\$n\tomb$n.dll") | Where-Object { Test-Path $_ } |
        Where-Object { $sum = (Get-FileHash $_ -Algorithm SHA256).Hash; $supported[$n] | Where-Object { $sum.StartsWith($_) } } | Select-Object -First 1
    if ($dll) { Copy-Item $dll "$scratch\original$n.dll" }
    # The test runs from a folder like the game's: it looks for the levels' names in TEXT, one folder up.
    New-Item -ItemType Directory "$scratch\game$n\mods" | Out-Null
    Copy-Item build\tests\map_test.exe "$scratch\game$n\mods"
    $exe = "$scratch\game$n\mods\map_test.exe"
    $runs += , @("map-$n", $exe, @("$n"))
    $runs += , @("saves-$n", $exe, @("$n", 'saves'))
    if (Test-Path "$Game\$n\TEXT") {
        Copy-Item "$Game\$n\TEXT" "$scratch\game$n\TEXT" -Recurse
        $runs += , @("texts-$n", $exe, @("$n", 'texts', "..\game$n\TEXT"))
    } else { Skip "the levels' names (no $Game\$n\TEXT)" }
    # The mod in real levels: the pictures it draws are in build\run-...\map-<level>.
    foreach ($level in $levels[$n]) {
        $file = "$Game\$n\DATA\$($level[0])"
        if (-not (Test-Path $file)) { Skip "the map in $($level[0]) (no $file)"; continue }
        Copy-Item $file $scratch
        $runs += , @("map-$n-$(($level[0] -split '\.')[0])", $exe, @("$n", "..\$($level[0])", $level[1]))
    }
    # All its levels, read by the mod and by the game's own functions.
    $files = Get-ChildItem "$Game\$n\DATA\*", "$Game\$n\DATA\LA\*" -Include *.PHD, *.TR2 -ErrorAction Ignore | Where-Object Name -NotMatch '^(CUT|TITLE)' | ForEach-Object { "`"$_`"" }
    if ($dll -and $files) { $runs += , @("floors-$n", $exe, (@("$n", 'floors', "..\original$n.dll") + $files)) }
    else { Skip "the levels beside the game's own code, Tomb Raider $n (it needs a supported tomb$n.dll and DATA in $Game\$n)" }
    if ($dll -and (Test-Path "$Loader\$n\trml.dll")) {
        $runs += , @("loaded-$n", "$PSScriptRoot\build\tests\loaded_test.exe", @("$n", "`"$((Resolve-Path $Loader).Path)`"", "`"$PSScriptRoot\dist\$n\mods\map.dll`"", "..\original$n.dll"))
    } else { Skip "the mod in the loader, Tomb Raider $n (it needs a supported tomb$n.dll in $Game\$n and a built loader in $Loader)" }
}

$running = foreach ($r in $runs) {
    $dir = "$scratch\$($r[0])"
    New-Item -ItemType Directory $dir | Out-Null
    $a = @{ FilePath = $r[1]; WorkingDirectory = $dir; PassThru = $true
            RedirectStandardOutput = "$dir\out.txt"; RedirectStandardError = "$dir\err.txt"; WindowStyle = 'Hidden' }
    if ($r[2].Count) { $a.ArgumentList = $r[2] }
    $p = Start-Process @a
    $null = $p.Handle   # (else the exit code is lost)
    @{ Name = $r[0]; Process = $p; Dir = $dir }
}
$bad = 0
foreach ($t in $running) {
    if (-not $t.Process.WaitForExit(60000)) { $t.Process.Kill(); $t.Process.WaitForExit(); $code = 'no end after 60 s' }
    else { $code = $t.Process.ExitCode }
    if ($code -eq 0) { Write-Host "ok      $($t.Name): $(Get-Content "$($t.Dir)\out.txt" -Tail 1)" -ForegroundColor Green }
    else {
        ++$bad
        Write-Host "FAILED  $($t.Name) ($code)" -ForegroundColor Red
        Get-Content "$($t.Dir)\out.txt", "$($t.Dir)\err.txt"
    }
}
if ($bad) { exit 1 }
