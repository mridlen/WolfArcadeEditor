<#
.SYNOPSIS
    WolfArcade Editor -- one-command build for Windows.

.DESCRIPTION
    Finds an MSYS2 toolchain, checks that everything needed to compile is
    present (CMake, a C++20 compiler, Qt 6), configures CMake, builds, copies
    the Qt DLLs and platform plugin beside the exe, and tells you whether it
    can find the Wolfenstein 3D data the editor draws its textures from.  If
    something is missing it says exactly what to install and how, rather than
    failing halfway through a compile with a header error.

    The build uses MinGW-w64 under MSYS2, because that is where Qt 6 is a
    single package-manager command away.  (The CMake project also builds with
    Visual Studio and the official Qt installer, configured by hand.)

    Usually started through build.bat in the top directory, which takes care
    of PowerShell's execution policy for this one run.

.PARAMETER Deps
    Only report what is needed and how to get it.  Do not build.

.PARAMETER InstallDeps
    Install the MSYS2 packages needed (MSYS2 itself must already be present;
    the script prints how to get it if not).

.PARAMETER Reconfigure
    Throw away the CMake cache and configure from scratch.

.PARAMETER Clean
    Clean before building.

.PARAMETER DebugBuild
    Debug build, into build\windows-debug.

.PARAMETER Jobs
    Parallel compile jobs.  Defaults to the smaller of the processor count
    and one job per GB of free memory: each Qt source file takes around half
    a gigabyte or more to compile, and running every core at once on a
    machine with little free memory can make the whole system unresponsive.

.PARAMETER Test
    Run the test suites after a successful build.

.PARAMETER Run
    Start the editor after a successful build.  Use -EditorArgs to pass options.

.PARAMETER EditorArgs
    Options for the editor when -Run is given, e.g.  -Run -EditorArgs 'maps.wad'

.EXAMPLE
    build.bat
    build.bat -Deps
    build.bat -InstallDeps
    build.bat -Test

.NOTES
    tools/build.sh is the Linux/macOS/FreeBSD equivalent.  Each platform builds
    into its own directory under build\, so a tree shared with a Linux machine
    through a synced folder never mixes their objects.
#>

[CmdletBinding()]
param(
    [switch]$Deps,
    [switch]$InstallDeps,
    [switch]$Reconfigure,
    [switch]$Clean,
    [switch]$DebugBuild,
    [int]$Jobs = 0,
    [switch]$Test,
    [switch]$Run,
    [string]$EditorArgs = ''
)

$ErrorActionPreference = 'Stop'

function Say  { param($m) Write-Host $m }
function Step { param($m) Write-Host ""; Write-Host "== $m" -ForegroundColor Cyan }
function Warn { param($m) Write-Host "warning: $m" -ForegroundColor Yellow }
function Die  { param($m) Write-Host "error: $m" -ForegroundColor Red; exit 1 }

# ---------------------------------------------------------------------------
# Where we are
# ---------------------------------------------------------------------------
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$TopDir    = Split-Path -Parent $ScriptDir

if (-not (Test-Path (Join-Path $TopDir 'CMakeLists.txt')) -or
    -not (Test-Path (Join-Path $TopDir 'src\ui\MainWindow.cpp'))) {
    Die "$TopDir does not look like a WolfArcade Editor checkout. Run build.bat from the top of the source tree."
}

# The exe is named in CMakeLists.txt (qt_add_executable).
$binaryName = 'wolfarcade-editor'
$bm = Select-String -Path (Join-Path $TopDir 'CMakeLists.txt') -Pattern '^\s*qt_add_executable\(([A-Za-z0-9_-]+)' | Select-Object -First 1
if ($bm) { $binaryName = $bm.Matches[0].Groups[1].Value }

# Windows path with forward slashes: C:\a\b -> C:/a/b.  MSYS2's bash and every
# native mingw tool (gcc, cmake, objdump) accept this form, and MSYS2's
# automatic path conversion leaves it alone -- so it is the one spelling that
# means the same thing on both sides of the bash.exe boundary.
function ConvertTo-FwdPath { param([string]$P) return ($P -replace '\\','/') }

# ---------------------------------------------------------------------------
# Detect the machine
# ---------------------------------------------------------------------------
Step "Detecting this machine"

$osCaption = 'Windows'
$freeMb = 0
try {
    $os = Get-CimInstance Win32_OperatingSystem
    $osCaption = $os.Caption
    $freeMb = [int]($os.FreePhysicalMemory / 1024)
} catch { }
$archRaw = $env:PROCESSOR_ARCHITECTURE
if ($env:PROCESSOR_ARCHITEW6432) { $archRaw = $env:PROCESSOR_ARCHITEW6432 }
$cpus = [int]$env:NUMBER_OF_PROCESSORS
if ($cpus -le 0) { $cpus = 2 }

# MSYS2 environment to build under, its package prefix, and its compiler.
# The editor is a desktop tool that is copied between machines, so unlike the
# game it is built without -march=native.
switch ($archRaw) {
    'AMD64' { $archDesc='64-bit x86'; $msysEnv='ucrt64';     $pkgPrefix='mingw-w64-ucrt-x86_64';   $ccPkg='gcc' }
    'ARM64' { $archDesc='64-bit ARM'; $msysEnv='clangarm64'; $pkgPrefix='mingw-w64-clang-aarch64'; $ccPkg='clang' }
    'x86'   { Die "32-bit Windows is not supported: MSYS2 no longer packages Qt 6 for it.
       Build on 64-bit Windows, or use the official Qt installer with Visual Studio." }
    default { $archDesc=$archRaw;     $msysEnv='ucrt64';     $pkgPrefix='mingw-w64-ucrt-x86_64';   $ccPkg='gcc'
              Warn "unrecognised architecture '$archRaw'; assuming 64-bit x86" }
}

Say "  system      : $osCaption"
Say "  cpu         : $archRaw ($archDesc), $cpus cores"
Say "  memory free : $(if($freeMb -gt 0){"$freeMb MB"}else{'unknown'})"
Say "  toolchain   : MSYS2 $msysEnv"

# ---------------------------------------------------------------------------
# Find MSYS2
# ---------------------------------------------------------------------------
Step "Looking for MSYS2"

$msysRoot = $null
foreach ($c in @($env:MSYS2_ROOT, 'C:\msys64', "$env:USERPROFILE\msys64", 'C:\tools\msys64')) {
    if ($c -and (Test-Path (Join-Path $c 'usr\bin\bash.exe'))) { $msysRoot = $c; break }
}
if (-not $msysRoot) {
    Say "  MSYS2 not found."
    Say ""
    Say "MSYS2 provides the compiler and Qt.  It is a single installer and the"
    Say "only thing you need to install by hand:"
    Say ""
    Say "    winget install --id MSYS2.MSYS2"
    Say ""
    Say "or download it from https://www.msys2.org/ .  Then run this again with"
    Say "-InstallDeps and it will install everything else:"
    Say ""
    Say "    build.bat -InstallDeps"
    Say ""
    Say "(Installed somewhere other than C:\msys64?  Set MSYS2_ROOT to its folder.)"
    exit 1
}
Say "  found: $msysRoot"

$bash = Join-Path $msysRoot 'usr\bin\bash.exe'

# Run a command inside the chosen MSYS2 environment.  MSYSTEM selects which
# compiler and libraries are on PATH; without it MSYS2's own /usr/bin/gcc is
# used, which targets the MSYS runtime and cannot see the mingw packages.
#
# $ErrorActionPreference is 'Stop', and under that setting *anything* a native
# program writes to stderr becomes a terminating error -- so a probe for a
# missing tool would kill the script before it printed what to install.  It is
# relaxed around every native call; only the exit code is the answer.
#
# Never put a double quote in $Command: PowerShell 5.1 strips unescaped double
# quotes from native-program arguments, silently changing the command.  Use
# single quotes, and write anything complicated to a file instead.
function Invoke-Msys {
    param([string]$Command, [switch]$Quiet)
    $env:MSYSTEM = $msysEnv.ToUpper()
    $env:CHERE_INVOKING = '1'
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        if ($Quiet) { & $bash -lc $Command 2>&1 | Out-Null }
        else        { & $bash -lc $Command 2>&1 | ForEach-Object { Write-Host $_ } }
        return $LASTEXITCODE
    } finally { $ErrorActionPreference = $prev }
}

# Run a command and return its trimmed stdout (empty on failure).
function Get-Msys {
    param([string]$Command)
    $env:MSYSTEM = $msysEnv.ToUpper()
    $env:CHERE_INVOKING = '1'
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $out = & $bash -lc ('{ ' + $Command + ' ; } 2>/dev/null') 2>$null
        if ($null -eq $out) { return '' }
        return ($out | Out-String).Trim()
    } finally { $ErrorActionPreference = $prev }
}

# True/false only.  The braces matter: in `a || b >/dev/null` the redirect
# binds to b alone.
function Test-Msys {
    param([string]$Command)
    return ((Invoke-Msys -Command ('{ ' + $Command + ' ; } >/dev/null 2>&1') -Quiet) -eq 0)
}

# ---------------------------------------------------------------------------
# Check the toolchain and Qt
# ---------------------------------------------------------------------------
Step "Checking what is installed"

$missingPkgs = New-Object System.Collections.ArrayList
$softPkgs    = New-Object System.Collections.ArrayList
function Need     { param($p) [void]$missingPkgs.Add($p) }
function NeedSoft { param($p) [void]$softPkgs.Add($p) }

# Probe sources are written to files with Set-Content rather than passed
# through printf, because of the double-quote problem described above.
$probeDir = Join-Path $env:TEMP ('waebuild-' + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $probeDir -Force | Out-Null
$probeFwd = ConvertTo-FwdPath $probeDir

# -- the toolchain.  "A g++" is not enough: MSYS2's own /usr/bin/g++ targets
# x86_64-pc-msys and cannot see the mingw Qt packages however many times
# pacman says they are installed.  -dumpmachine tells them apart (mingw for
# gcc, windows-gnu for clang).
$cxx = ''; $wrongCxx = ''
if ($ccPkg -eq 'clang') { $cands = @('clang++', 'c++') } else { $cands = @('g++', 'c++') }
foreach ($c in $cands) {
    if (Test-Msys "command -v $c") {
        $triple = Get-Msys "$c -dumpmachine"
        if ($triple -match 'mingw|windows-gnu') { $cxx = $c; break }
        if (-not $wrongCxx) { $wrongCxx = (Get-Msys "command -v $c") + " ($triple)" }
    }
}

# C++20 with the features the editor relies on (GCC 10+ / Clang 10+).
$cxxOk = $false
if ($cxx) {
    $src = "#include <concepts>`n#include <cstdio>`n#include <span>`n" +
           "template <std::integral T> T twice(T v) { return v * 2; }`n" +
           "int main() { int a[2] = {1, 2}; std::span<int> s(a); std::printf(`"%d`", twice(int(s.size()))); return 0; }"
    Set-Content -Path (Join-Path $probeDir 'probe.cpp') -Value $src -Encoding ASCII
    if (Test-Msys "$cxx -std=c++20 '$probeFwd/probe.cpp' -o '$probeFwd/probe.exe'") {
        Say "  ok   : C++20 compiler ($cxx, $(Get-Msys "$cxx -dumpmachine"))"
        $cxxOk = $true
    } else {
        Say "  MISS : C++20 compiler ($cxx is too old or incomplete)"
        Need "$pkgPrefix-$ccPkg"
    }
} elseif ($wrongCxx) {
    Say "  MISS : C++ compiler for $msysEnv"
    Say "         found $wrongCxx -- MSYS2's own compiler, which cannot see"
    Say "         the $msysEnv libraries.  $pkgPrefix-$ccPkg is the one needed."
    Need "$pkgPrefix-$ccPkg"
} else {
    Say "  MISS : C++ compiler"
    Need "$pkgPrefix-$ccPkg"
}

# cmake must be the mingw one.  MSYS2 also ships /usr/bin/cmake, which builds
# for the MSYS runtime and cannot find the mingw Qt packages.
$cmakeOk = $false
$cmakePath = Get-Msys 'command -v cmake'
if ($cmakePath -and $cmakePath -like "/$msysEnv/*") {
    Say "  ok   : cmake ($cmakePath)"
    $cmakeOk = $true
} elseif ($cmakePath) {
    Say "  MISS : cmake for $msysEnv (found $cmakePath, which is MSYS2's own)"
    Need "$pkgPrefix-cmake"
} else {
    Say "  MISS : cmake"
    Need "$pkgPrefix-cmake"
}
$ninjaOk = Test-Msys 'command -v ninja'
if ($ninjaOk) { Say "  ok   : ninja" } else { Say "  MISS : ninja"; Need "$pkgPrefix-ninja" }

# Qt: ask CMake, which is what will have to find it for real.  The probe also
# reports where Qt keeps its plugins, needed below to stage qwindows.dll.
$qtPlugins = ''
if ($cxxOk -and $cmakeOk -and $ninjaOk) {
    $qtProbe = Join-Path $probeDir 'qt'
    New-Item -ItemType Directory -Path $qtProbe -Force | Out-Null
    Set-Content -Path (Join-Path $qtProbe 'CMakeLists.txt') -Encoding ASCII -Value @'
cmake_minimum_required(VERSION 3.21)
project(qtprobe CXX)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
message(STATUS "QTPROBE version ${Qt6_VERSION}")
message(STATUS "QTPROBE plugins ${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}")
find_package(Qt6 COMPONENTS Test QUIET)
if(Qt6Test_FOUND)
    message(STATUS "QTPROBE test yes")
endif()
'@
    $rc = Invoke-Msys -Command "cmake -S '$probeFwd/qt' -B '$probeFwd/qt/b' -G Ninja > '$probeFwd/qt.log' 2>&1" -Quiet
    $qtLog = @(Get-Content (Join-Path $probeDir 'qt.log') -ErrorAction SilentlyContinue)
    if ($rc -eq 0) {
        # -match sets $Matches in the script block it runs in, so the match
        # and the read must be in the same block.
        $ver = ($qtLog | ForEach-Object { if ($_ -match '^-- QTPROBE version (.*)$') { $Matches[1] } } | Select-Object -First 1)
        $qtPlugins = ($qtLog | ForEach-Object { if ($_ -match '^-- QTPROBE plugins (.*)$') { $Matches[1] } } | Select-Object -First 1)
        Say "  ok   : Qt $ver Widgets"
        if ($qtLog | Where-Object { $_ -match '^-- QTPROBE test yes' }) {
            Say "  ok   : Qt Test (UI tests will be built)"
        } else {
            # Qt Test ships in the same MSYS2 package as Widgets, so this is rare.
            Say "  MISS : Qt Test (recommended; without it only the format tests are built)"
        }
    } else {
        Say "  MISS : Qt 6.2+ Widgets"
        $qtLog | Where-Object { $_ -match 'could not find|not found|error' } | Select-Object -First 4 |
            ForEach-Object { Say "         $_" }
        Need "$pkgPrefix-qt6-base"
    }
} else {
    # Without the tools the Qt probe would fail for that reason alone, which
    # reads as an extra problem instead of the same one.
    Say "         (Qt cannot be checked until the compiler, cmake and ninja are installed;"
    Say "          it is listed below for that reason alone)"
    Need "$pkgPrefix-qt6-base"
}
Remove-Item -Recurse -Force $probeDir -ErrorAction SilentlyContinue

function Install-Packages {
    param([string[]]$List)
    $l = ($List | Select-Object -Unique) -join ' '
    Step "Installing"
    # Refresh the databases first: on a fresh MSYS2 they are older than the
    # packages being asked for, and pacman then says it cannot find them.
    Invoke-Msys -Command 'pacman -Sy --noconfirm' | Out-Null
    $rc = Invoke-Msys -Command "pacman -S --needed --noconfirm $l"
    if ($rc -ne 0) {
        Die "pacman failed (exit $rc).
       Try it by hand in an MSYS2 shell:  pacman -Syu   then   pacman -S --needed $l"
    }
    Say ""
    Say "Installed. Run build.bat again to build."
    exit 0
}

if ($missingPkgs.Count -gt 0) {
    $all = @($missingPkgs) + @($softPkgs) | Select-Object -Unique
    Say ""
    Say "Missing packages: $($all -join ' ')"
    Say ""
    Say "Install them with:"
    Say "    build.bat -InstallDeps"
    Say "or from an MSYS2 shell:"
    Say "    pacman -S --needed $($all -join ' ')"
    Say ""
    if ($wrongCxx) {
        Say "Qt is probably installed already: it is reported missing because the"
        Say "compiler that was found cannot see it.  Installing $pkgPrefix-$ccPkg"
        Say "should fix all of it at once."
        Say ""
    }
    Say "A freshly installed MSYS2 has none of these -- that is the normal"
    Say "first-run state, not a fault.  If pacman says it cannot find a package,"
    Say "update MSYS2 first (it may ask you to close and reopen the shell):"
    Say "    pacman -Syu"
    Say ""
    if ($InstallDeps) { Install-Packages $all }
    Say "Re-run with -InstallDeps to install them, then build."
    exit 1
}

if ($Deps) {
    Say ""
    Say "All required dependencies present."
    exit 0
}
if ($InstallDeps) { Say "  nothing to install." }

# ---------------------------------------------------------------------------
# Configure
# ---------------------------------------------------------------------------
Step "Configuring"

# RelWithDebInfo (-O2 -g): a crash report then has file and line.
if ($DebugBuild) { $buildType = 'Debug';          $configName = 'debug' }
else             { $buildType = 'RelWithDebInfo'; $configName = 'release' }
$buildDir = Join-Path $TopDir "build\windows-$configName"
$cache    = Join-Path $buildDir 'CMakeCache.txt'
$topFwd   = ConvertTo-FwdPath $TopDir
$buildFwd = ConvertTo-FwdPath $buildDir

function Get-CacheValue {
    param([string]$Name)
    if (-not (Test-Path $cache)) { return '' }
    $line = Select-String -Path $cache -Pattern "^$Name`:[A-Z]*=(.*)$" | Select-Object -First 1
    if ($line) { return $line.Matches[0].Groups[1].Value }
    return ''
}

# A cache is only reusable if it was made for *this* source tree.  CMake
# records absolute paths, so a tree that was moved, or a build directory that
# arrived from another machine through a synced folder, refuses to configure
# with an error that names neither cause.
if ((Test-Path $cache) -and -not $Reconfigure) {
    $cachedHome = Get-CacheValue 'CMAKE_HOME_DIRECTORY'
    if ($cachedHome -and ($cachedHome -ine $topFwd)) {
        Say "  the CMake cache was made for $cachedHome,"
        Say "  not this tree -- it was moved or synced here.  Reconfiguring."
        $Reconfigure = $true
    }
}
if ($Reconfigure -and (Test-Path $buildDir)) {
    Say "  discarding the old CMake cache"
    Remove-Item -Force -ErrorAction SilentlyContinue $cache
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $buildDir 'CMakeFiles')
    $Clean = $false   # a fresh configure rebuilds everything anyway
}
New-Item -ItemType Directory -Path $buildDir -Force | Out-Null

if (Test-Path $cache) {
    # Never re-pass flags into an existing cache: it may have been tuned.
    Say "  using the existing cache in build\windows-$configName"
    Say "  (pass -Reconfigure to start over)"
    $cfgCmd = "cmake -S '$topFwd' -B '$buildFwd'"
} else {
    Say "  build dir   : build\windows-$configName"
    Say "  generator   : Ninja"
    Say "  build type  : $buildType"
    $cfgCmd = "cmake -S '$topFwd' -B '$buildFwd' -G Ninja -DCMAKE_BUILD_TYPE=$buildType"
}
$logFwd = "$buildFwd/configure.log"
$rc = Invoke-Msys -Command "$cfgCmd > '$logFwd' 2>&1" -Quiet
if ($rc -ne 0) {
    Get-Content (Join-Path $buildDir 'configure.log') | ForEach-Object { Write-Host $_ }
    Say ""
    Die "CMake could not configure the build -- its output is above (and in
       build\windows-$configName\configure.log).  If it names a missing
       package, run build.bat -Deps.  If it complains about the cache or the
       generator, run build.bat -Reconfigure."
}

# ---------------------------------------------------------------------------
# Build
# ---------------------------------------------------------------------------
$jobsNote = ''
if ($Jobs -le 0) {
    $Jobs = $cpus
    if ($freeMb -gt 0) {
        $byMem = [Math]::Max(1, [int][Math]::Floor($freeMb / 1024))
        if ($byMem -lt $Jobs) {
            $Jobs = $byMem
            $jobsNote = ' -- limited by free memory; close other programs or pass -Jobs to change'
        }
    }
}
Step "Building ($Jobs $(if($Jobs -eq 1){'job'}else{'jobs'})$jobsNote)"
if ($Clean) {
    Say "  cleaning"
    Invoke-Msys -Command "cmake --build '$buildFwd' --target clean" -Quiet | Out-Null
}
$rc = Invoke-Msys -Command "cmake --build '$buildFwd' --parallel $Jobs"
if ($rc -ne 0) {
    Say ""
    Die "the build failed.  The compiler output above says why.
       If it mentions a missing header, run:  build.bat -Deps
       If the compiler ran out of memory:     build.bat -Jobs 1
       If the error makes no sense, try:      build.bat -Reconfigure -Clean"
}

$binary = Join-Path $buildDir "$binaryName.exe"
if (-not (Test-Path $binary)) { Die "the build reported success but $binary is missing." }

# ---------------------------------------------------------------------------
# Runtime DLLs and the Qt platform plugin
# ---------------------------------------------------------------------------
# Windows has no rpath: a MinGW exe finds its DLLs by name, beside itself and
# then on PATH.  Outside an MSYS2 shell neither contains the mingw bin
# directory, so the exe dies on a bare "Qt6Core.dll was not found" dialog.
#
# Qt also loads a platform plugin (qwindows.dll) at startup, from a
# platforms\ folder beside the exe; without it the editor stops with "no Qt
# platform plugin could be initialized".  It is not in any import table, so
# it is copied explicitly and then walked like the exe.
#
# The DLL list is derived, not hardcoded: walk the PE import tables with
# objdump, breadth-first, and keep only names that exist in the mingw bin
# directory.  Anything else is a Windows system DLL and must not be shipped.
Step "Staging runtime DLLs"
$mingwBin = Join-Path $msysRoot "$msysEnv\bin"
$objdump  = Join-Path $mingwBin 'objdump.exe'
if (-not (Test-Path $objdump)) { $objdump = Join-Path $mingwBin 'llvm-objdump.exe' }

# Copy only when different, so a rebuild does not touch them.
function Copy-IfChanged {
    param([string]$Src, [string]$Dst)
    if (-not (Test-Path $Dst) -or
        (Get-Item $Dst).Length -ne (Get-Item $Src).Length -or
        (Get-Item $Dst).LastWriteTimeUtc -ne (Get-Item $Src).LastWriteTimeUtc) {
        Copy-Item -Path $Src -Destination $Dst -Force
    }
}

$queue = New-Object System.Collections.Queue
Get-ChildItem -Path $buildDir -Filter '*.exe' | ForEach-Object { $queue.Enqueue($_.FullName) }

# Where the MSYS2 Qt keeps its plugins: from the Qt probe above, else the
# usual MSYS2 location.
$pluginDir = ''
if ($qtPlugins) {
    # The mingw CMake reports Windows paths (C:/msys64/ucrt64/...); an
    # MSYS-style /ucrt64/... is relative to the MSYS2 root.
    $p = $qtPlugins -replace '/','\'
    if ($p.StartsWith('\')) { $p = Join-Path $msysRoot $p.TrimStart('\') }
    if (Test-Path $p) { $pluginDir = $p }
}
if (-not $pluginDir) {
    $p = Join-Path $msysRoot "$msysEnv\share\qt6\plugins"
    if (Test-Path $p) { $pluginDir = $p }
}
$qwindows = if ($pluginDir) { Join-Path $pluginDir 'platforms\qwindows.dll' } else { '' }
if ($qwindows -and (Test-Path $qwindows)) {
    $platDir = Join-Path $buildDir 'platforms'
    New-Item -ItemType Directory -Path $platDir -Force | Out-Null
    $dst = Join-Path $platDir 'qwindows.dll'
    Copy-IfChanged $qwindows $dst
    $queue.Enqueue($dst)
    Say "  platforms\qwindows.dll from $pluginDir"
} else {
    Warn "the Qt platform plugin (platforms\qwindows.dll) was not found under $msysRoot\$msysEnv.
         The editor will only start from an MSYS2 $msysEnv shell until it is
         copied into a platforms folder beside the exe."
}

if (-not (Test-Path $objdump)) {
    Warn "objdump not found in $mingwBin, so the runtime DLLs could not be worked out.
         The exe will only run from an MSYS2 $msysEnv shell until they are copied
         beside it from $mingwBin."
} else {
    $found = @{}
    while ($queue.Count -gt 0) {
        $cur = $queue.Dequeue()
        $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        $dump = & $objdump -p $cur 2>$null
        $ErrorActionPreference = $prev
        foreach ($line in $dump) {
            if ($line -match '^\s*DLL Name:\s*(\S+)') {
                $d = $Matches[1]
                $key = $d.ToLower()
                $src = Join-Path $mingwBin $d
                if (-not $found.ContainsKey($key) -and (Test-Path $src)) {
                    $found[$key] = $src
                    $queue.Enqueue($src)
                }
            }
        }
    }
    if ($found.Count -eq 0) {
        Warn "no mingw DLLs found in the exe's imports -- unusual, but if it complains
         about a missing DLL, copy it from $mingwBin."
    } else {
        $names = @()
        foreach ($src in $found.Values) {
            Copy-IfChanged $src (Join-Path $buildDir (Split-Path -Leaf $src))
            $names += (Split-Path -Leaf $src)
        }
        Say "  $($found.Count) DLLs beside the exe, from $mingwBin"
        Say ("  " + (($names | Sort-Object) -join ', '))
    }
}

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if ($Test) {
    Step "Testing"
    # Offscreen, so the UI tests never open a window on the desktop.
    $rc = Invoke-Msys -Command "cd '$buildFwd' && QT_QPA_PLATFORM=offscreen ctest --output-on-failure --timeout 120"
    if ($rc -ne 0) { Die "tests failed (output above)." }
}

# ---------------------------------------------------------------------------
# Game data
# ---------------------------------------------------------------------------
# The editor works without game data, but draws coloured squares instead of
# textures and sprites until it has a VSWAP file.  Look where the editor
# itself looks (candidateDataDirs in src/ui/Dialogs.cpp), and for a built
# WolfArcade next to this checkout for Map > Test Map.
Step "Looking for game data"
$dataDirs = @(
    (Join-Path $env:LOCALAPPDATA 'wolfarcade\wolf3d_files'),
    'C:\GOG Games\Wolfenstein 3D',
    'C:\Program Files (x86)\GOG Galaxy\Games\Wolfenstein 3D',
    'C:\Program Files (x86)\Steam\steamapps\common\Wolfenstein 3D\base'
)
$foundAny = $false
foreach ($d in $dataDirs) {
    if (-not (Test-Path $d)) { continue }
    Get-ChildItem -Path $d -Filter 'vswap.*' -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Extension -match '^\.(wl6|wl1|sod|sdm)$' } | ForEach-Object {
            Say "  found $($_.Name) in $d"
            $foundAny = $true
        }
}
if (-not $foundAny) {
    Say "  no VSWAP file found in the usual places."
    Say ""
    Say "  The editor runs without one, but shows coloured squares instead of"
    Say "  textures.  Point Edit > Settings > VSWAP file at your VSWAP.WL6 (or"
    Say "  .SOD / .WL1).  Game data is not included with the editor."
}

$game = Join-Path (Split-Path -Parent $TopDir) 'WolfArcade\build\windows-release\wolfarcade.exe'
if (Test-Path $game) {
    Say "  WolfArcade for Map > Test Map: $game"
} else {
    Say "  WolfArcade not found beside this checkout.  To use Map > Test Map,"
    Say "  build it (WolfArcade\build.bat) or set Edit > Settings > Game executable."
}

# ---------------------------------------------------------------------------
# Done
# ---------------------------------------------------------------------------
Step "Done"
Say "  built: $binary"
Say ""
Say "  The exe needs the DLLs and the platforms folder beside it, so to install"
Say "  it elsewhere copy the build\windows-$configName folder's .exe, .dll files"
Say "  and platforms folder together."
Say ""
Say "  Open a map by passing it on the command line or dropping it on the exe."
if (-not $Test) { Say "  Run the tests with:  build.bat -Test" }

if ($Run) {
    Step "Running"
    $argList = @()
    if ($EditorArgs) { $argList = $EditorArgs -split '\s+' | Where-Object { $_ -ne '' } }
    & $binary @argList
}
