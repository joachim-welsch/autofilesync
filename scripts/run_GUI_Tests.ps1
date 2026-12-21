<#
.SYNOPSIS
    Baut und startet die GUI-Tests unter Windows - Gegenstueck zu run_GUI_Tests.sh.
.DESCRIPTION
    Uebersetzt die Quellen aus GuiTests.vcxproj direkt mit cl.exe, statt msbuild
    auf das Projekt loszulassen: dessen Google Test kommt aus einem NuGet-Paket,
    das erst von Visual Studio wiederhergestellt werden muss. Die Dateiliste
    stammt trotzdem aus dem Projekt, damit es nur eine Quelle dafuer gibt.
.PARAMETER Tests
    Gruppen oder einzelne Tests. Ein Name ohne Punkt waehlt die Gruppe dieses
    Namens und jeden Test dieses Namens in allen Gruppen; Gruppe.Test und Muster
    mit * gehen unveraendert an --gtest_filter. Deaktivierte Gruppen laufen nur
    mit ihrem vollen Namen (DISABLED_SlowGuiTest).
.EXAMPLE
    .\run_GUI_Tests.ps1
.EXAMPLE
    .\run_GUI_Tests.ps1 UsbPhoneSyncTest GuiTest.AenderungWirdSofortGespeichert -NoBuild
.EXAMPLE
    .\run_GUI_Tests.ps1 -Filter *Papierkorb* -NoBuild
.EXAMPLE
    .\run_GUI_Tests.ps1 -List -NoBuild
#>
[CmdletBinding(PositionalBinding = $false)]
param(
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Tests = @(),
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [string]$Filter = '',
    [switch]$List,
    [switch]$NoBuild,
    [switch]$Rebuild,
    [string]$WxDir = 'C:\Entwicklung\extlib\wxWidgets-3.3.1',
    [string]$GTestDir = 'C:\Entwicklung\extlib\vcpkg\packages\gtest_x64-windows',
    [string]$VcpkgDir = 'C:\Entwicklung\extlib\vcpkg\installed\x64-windows',
    [string]$BoostDir = 'C:\Entwicklung\extlib\boost\boost_1_90_0'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$guiDir = Join-Path $root 'AFS_Desktop\test\GUI-Tests'
$buildDir = Join-Path $guiDir "build\windows\$Configuration"
$exe = Join-Path $buildDir 'GuiTests.exe'

$debug = $Configuration -eq 'Debug'
if ($debug) {
    $wxSuffix = 'ud'; $wxSetupDir = 'mswud'
    $gtestLibDir = Join-Path $GTestDir 'debug\lib'
    $vcpkgLibDir = Join-Path $VcpkgDir 'debug\lib'
    $vcpkgBinDir = Join-Path $VcpkgDir 'debug\bin'
    $gtestBinDir = Join-Path $GTestDir 'debug\bin'
} else {
    $wxSuffix = 'u'; $wxSetupDir = 'mswu'
    $gtestLibDir = Join-Path $GTestDir 'lib'
    $vcpkgLibDir = Join-Path $VcpkgDir 'lib'
    $vcpkgBinDir = Join-Path $VcpkgDir 'bin'
    $gtestBinDir = Join-Path $GTestDir 'bin'
}
$wxLibDir = Join-Path $WxDir 'lib\vc_x64_lib'
# llama-cpp/ggml sind hier nicht in den gemergten vcpkg-Installed-Baum
# uebernommen (nur die Produktiv-vcxproj findet sie ueber die globale
# vcpkg-Integration), deshalb direkt aus dem Package-Ordner verlinken.
$vcpkgRoot = Split-Path (Split-Path $VcpkgDir -Parent) -Parent
$llamaPkgDir = Join-Path $vcpkgRoot 'packages\llama-cpp_x64-windows'
$ggmlPkgDir = Join-Path $vcpkgRoot 'packages\ggml_x64-windows'
$curlPkgDir = Join-Path $vcpkgRoot 'packages\curl_x64-windows'

function Find-VcVars {
    $candidates = @()
    foreach ($base in @("${env:ProgramFiles}\Microsoft Visual Studio", "${env:ProgramFiles(x86)}\Microsoft Visual Studio")) {
        if (Test-Path $base) {
            $candidates += Get-ChildItem $base -Recurse -Filter 'vcvars64.bat' -ErrorAction SilentlyContinue |
                Select-Object -ExpandProperty FullName
        }
    }
    if ($candidates.Count -eq 0) { throw "vcvars64.bat nicht gefunden - Visual Studio mit C++-Werkzeugen noetig." }
    return $candidates[0]
}

function Invoke-InVcEnv([string]$command) {
    $vcvars = Find-VcVars
    # Die Umgebung von vcvars64 gilt nur innerhalb dieser cmd-Sitzung, deshalb
    # laeuft der Befehl gleich mit dahinter statt in einem eigenen Aufruf. Die
    # Meldungen von vcvars gehen ins Leere: es warnt in manchen Installationen
    # ueber ein fehlendes vswhere.exe, arbeitet aber trotzdem korrekt.
    & cmd /c "`"$vcvars`" >nul 2>nul & $command"
    if ($LASTEXITCODE -ne 0) { throw "Fehlgeschlagen (Exit $LASTEXITCODE): $command" }
}

# Die Anwendung sucht die Kataloge unter locale\ neben der Programmdatei, wie
# build.cmd sie fuer autofilesync.exe ablegt. msgfmt liegt im vcpkg-Baum unter
# tools\gettext, nicht auf dem PATH.
function Compile-MessageCatalogues {
    $vcpkgTools = Join-Path $VcpkgDir 'tools\gettext\bin\msgfmt.exe'
    $msgfmt = if (Test-Path $vcpkgTools) { $vcpkgTools } else { (Get-Command msgfmt -ErrorAction SilentlyContinue).Source }
    if (-not $msgfmt) {
        Write-Warning 'msgfmt nicht gefunden - die Testfenster zeigen Message-IDs statt Texten.'
        return
    }
    foreach ($po in Get-ChildItem (Join-Path $root 'po\*.po')) {
        $moDir = Join-Path $buildDir "locale\$($po.BaseName)\LC_MESSAGES"
        New-Item -ItemType Directory -Force $moDir | Out-Null
        & $msgfmt -o (Join-Path $moDir 'autofilesync.mo') $po.FullName
        if ($LASTEXITCODE -ne 0) { throw "msgfmt fehlgeschlagen fuer $($po.Name)" }
    }
}

# Die Anwendung sucht die Hilfebuecher unter help\ neben der Programmdatei, wie
# build.cmd sie fuer autofilesync.exe ablegt; packHelp.ps1 packt zuvor jedes
# Buch aus seinen Seiten.
function Copy-HelpBooks {
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\packHelp.ps1')
    if ($LASTEXITCODE -ne 0) { throw 'packHelp.ps1 fehlgeschlagen' }
    $helpDir = Join-Path $buildDir 'help'
    New-Item -ItemType Directory -Force $helpDir | Out-Null
    Copy-Item -Path (Join-Path $root 'AFS_Desktop\help\*') -Destination $helpDir -Recurse -Force
}

function Get-TestPattern([string]$name) {
    if ($name.Contains('.')) { return $name }
    return "$name.*:*.$name"
}

function Get-TestFilter {
    $patterns = @($Tests | Where-Object { $_ } | ForEach-Object { Get-TestPattern $_ })
    if ($Filter) { $patterns += $Filter }
    return $patterns -join ':'
}

function Get-ProjectSources {
    $projectFile = Join-Path $guiDir 'GuiTests.vcxproj'
    $xml = [xml](Get-Content $projectFile)
    $sources = @()
    foreach ($item in $xml.Project.ItemGroup.ClCompile) {
        if ($item.Include) { $sources += $item.Include }
    }
    if ($sources.Count -eq 0) { throw "Keine Quellen in $projectFile gefunden." }
    return $sources
}

$stamps = @{}
function Get-Stamp([string]$path) {
    if (-not $stamps.ContainsKey($path)) {
        # Ein verschwundener Header zaehlt als geaendert, damit die Quelle neu uebersetzt wird.
        $stamps[$path] = if ([IO.File]::Exists($path)) { [IO.File]::GetLastWriteTimeUtc($path) } else { [datetime]::MaxValue }
    }
    return $stamps[$path]
}

# Die Header werden ueber alle Quellen gut hundertfach geprueft; der Cache wird
# deshalb direkt gelesen, ein Funktionsaufruf je Header kostet Sekunden.
function Test-Outdated([string]$target, [string[]]$inputs) {
    if (-not [IO.File]::Exists($target)) { return $true }
    $built = [IO.File]::GetLastWriteTimeUtc($target)
    foreach ($i in $inputs) {
        $stamp = $stamps[$i]
        if ($null -eq $stamp) { $stamp = Get-Stamp $i }
        if ($stamp -gt $built) { return $true }
    }
    return $false
}

# Antwortdateien werden nur bei geaendertem Inhalt geschrieben: ihr Zeitstempel
# steht so fuer die Optionen, mit denen Objekte und Programm gebaut wurden.
function Set-ContentIfChanged([string]$path, [string[]]$lines) {
    $text = ($lines -join "`r`n") + "`r`n"
    if ((Test-Path $path) -and [IO.File]::ReadAllText($path) -eq $text) { return }
    [IO.File]::WriteAllText($path, $text, [Text.Encoding]::ASCII)
}

function Test-ModuleInterface([string]$source) { return $source.EndsWith('.cppm') }

# Schnittstelle und Implementierung eines Moduls heissen gleich (Hex.cppm, Hex.cpp);
# ohne eigenen Namen ueberschriebe das eine Objekt das andere.
function Get-ObjectPath([string]$source) {
    $name = if (Test-ModuleInterface $source) { [IO.Path]::GetFileName($source) } else { [IO.Path]::GetFileNameWithoutExtension($source) }
    return Join-Path $buildDir ($name + '.obj')
}

# cl /sourceDependencies legt je Quelle <Name>.cpp.json mit allen Headern und den
# .ifc-Dateien der importierten Module ab, die sie beim letzten Uebersetzen las.
function Test-ObjectOutdated([string]$source, [string]$flagsFile, [string]$depDir) {
    $deps = Join-Path $depDir ([IO.Path]::GetFileName($source) + '.json')
    if (-not (Test-Path $deps)) { return $true }
    $data = (Get-Content $deps -Raw | ConvertFrom-Json).Data
    $inputs = @($data.Includes) + @($data.ImportedModules | ForEach-Object { $_.BMI })
    $fullSource = [IO.Path]::GetFullPath((Join-Path $guiDir $source))
    return Test-Outdated (Get-ObjectPath $source) (@($flagsFile, $fullSource) + @($inputs | Where-Object { $_ }))
}

# Liest Modulname und Importe einer Schnittstelle; ein Partitionsimport (import :teil)
# gehoert zum Primaermodul der Schnittstelle.
function Get-ModuleInfo([string]$source) {
    $text = [IO.File]::ReadAllText((Join-Path $guiDir $source))
    $name = [regex]::Match($text, '(?m)^\s*export\s+module\s+([\w.:]+)\s*;').Groups[1].Value
    $primary = ($name -split ':')[0]
    $imports = foreach ($m in [regex]::Matches($text, '(?m)^\s*(?:export\s+)?import\s+([\w.:]+)\s*;')) {
        $i = $m.Groups[1].Value
        if ($i.StartsWith(':')) { $primary + $i } else { $i }
    }
    return [pscustomobject]@{ Name = $name; Imports = @($imports) }
}

# Jede Schnittstelle kommt nach den Schnittstellen, die sie importiert; die
# Reihenfolge im Projekt spielt dann keine Rolle.
function Sort-ModuleInterfaces([string[]]$interfaces) {
    $byName = @{}; $infos = @{}
    foreach ($s in $interfaces) { $infos[$s] = Get-ModuleInfo $s; $byName[$infos[$s].Name] = $s }
    $state = @{}; $sorted = [Collections.Generic.List[string]]::new()
    function Visit([string]$s) {
        if ($state[$s] -eq 'done') { return }
        if ($state[$s] -eq 'busy') { throw "Zyklischer Modulimport bei $s" }
        $state[$s] = 'busy'
        foreach ($i in $infos[$s].Imports) { if ($byName.ContainsKey($i)) { Visit $byName[$i] } }
        $state[$s] = 'done'
        $sorted.Add($s)
    }
    foreach ($s in $interfaces) { Visit $s }
    return $sorted.ToArray()
}

# Die Importeure brauchen die .ifc der Schnittstelle, bevor cl /MP sie parallel
# uebersetzt; deshalb laufen die Schnittstellen vorab einzeln nach ihren Importen sortiert.
function Build-ModuleInterfaces([string[]]$interfaces, [string[]]$clArgs, [string]$flagsFile, [string]$depDir) {
    foreach ($s in (Sort-ModuleInterfaces $interfaces)) {
        if (-not (Test-ObjectOutdated $s $flagsFile $depDir)) { continue }
        $obj = Get-ObjectPath $s
        Remove-Item -LiteralPath $obj -ErrorAction SilentlyContinue
        $rsp = Join-Path $buildDir 'cl_interface.rsp'
        Set-Content -Path $rsp -Value ($clArgs + '/interface', '/TP', "/Fo`"$obj`"", "`"$s`"") -Encoding ascii
        Write-Host "Uebersetze Modulschnittstelle $s..."
        Push-Location $guiDir
        try { Invoke-InVcEnv "cl @`"$rsp`"" } finally { Pop-Location }
    }
}

function Get-ResourceInputs {
    $desktop = Join-Path $root 'AFS_Desktop'
    $files = @(Join-Path $desktop 'autofilesync.rc'), (Join-Path $desktop 'include\Version.h')
    $files += Get-ChildItem (Join-Path $desktop 'bitmaps'), (Join-Path $desktop 'icons') -File |
        Select-Object -ExpandProperty FullName
    return $files
}

if (-not $NoBuild) {
    # Die Release-Bibliotheken von wxWidgets sind in manchen Baeumen als x86
    # abgelegt; ohne diese Pruefung endet das in ueber tausend offenen Symbolen.
    $wxCheck = Join-Path $wxLibDir "wxbase33$wxSuffix.lib"
    if (-not (Test-Path $wxCheck)) { throw "wxWidgets-Bibliothek fehlt: $wxCheck" }
    if (-not (Test-Path $gtestLibDir)) { throw "Google Test fehlt: $gtestLibDir" }

    New-Item -ItemType Directory -Force $buildDir | Out-Null
    # TRANSLATION_WITH_GETTEXT wie in GuiTests.vcxproj: ohne libintl zeigen die getesteten
    # Fenster die Message-IDs statt der Texte, die der Benutzer sieht.
    $defines = '_GUITEST', 'wxUSE_HELP', '_WXWIDGETS', 'WIN32', 'X64', '_CONSOLE',
               '_CRT_SECURE_NO_DEPRECATE=1', '_CRT_NON_CONFORMING_SWPRINTFS=1',
               '_SCL_SECURE_NO_WARNINGS=1', '__WXMSW__', '_UNICODE', 'UNICODE', 'NOMINMAX', 'NOPCH',
               'TRANSLATION_WITH_GETTEXT'
    if ($debug) { $defines += '_DEBUG' } else { $defines += 'NDEBUG' }
    $includes = $guiDir, (Join-Path $root 'AFS_Desktop\include'), (Join-Path $root 'AFS_Core\include'),
                (Join-Path $root 'Utilities\include'),
                (Join-Path $GTestDir 'include'), (Join-Path $VcpkgDir 'include'), $BoostDir,
                (Join-Path $wxLibDir $wxSetupDir), (Join-Path $WxDir 'include'),
                (Join-Path $llamaPkgDir 'include'), (Join-Path $ggmlPkgDir 'include'),
                (Join-Path $curlPkgDir 'include'),
                (Join-Path $root 'third-party'), (Join-Path $root 'AFS_Core\test\Integrationstests')

    # /utf-8 wie in den vcxproj-Dateien: die Quellen sind UTF-8 ohne BOM, sonst
    # liest cl sie in der ANSI-Codepage und Umlaute in L"..."-Literalen werden
    # zu Buchstabensalat in der Oberflaeche.
    # /FC: __FILE__ wird zum vollen Pfad. WebDavTestServer.cpp findet darueber die
    # Testserver-Skripte; der relative Pfad aus dem Projekt gaelte zur Laufzeit nur
    # im Verzeichnis der GUI-Tests.
    # /std:c++latest wie LanguageStandard stdcpplatest in GuiTests.vcxproj (C++23).
    $clArgs = @('/nologo', '/c', '/EHsc', '/std:c++latest', '/MP', '/utf-8', '/FC')
    if ($debug) { $clArgs += '/MDd', '/Zi' } else { $clArgs += '/MD', '/O2' }
    foreach ($d in $defines) { $clArgs += "/D$d" }
    # UsbPhone liest die Knopftexte der App aus deren Quellen; Schraegstriche,
    # weil der Pfad in einem C++-Stringliteral landet.
    $androidRes = (Join-Path $root 'AFS_Android\app\src\main\res') -replace '\\', '/'
    $clArgs += "`"/DAFS_ANDROID_RES_DIR=\`"$androidRes\`"`""
    foreach ($i in $includes) { $clArgs += "/I`"$i`"" }
    # Doppelter Abschluss-Backslash: einfach wuerde in der Antwortdatei das
    # schliessende Anfuehrungszeichen entwerten, cl sieht dann eine Datei statt
    # eines Verzeichnisses und lehnt mehrere Quellen ab (D8036).
    $depDir = Join-Path $buildDir 'deps'
    if ($Rebuild) { Remove-Item -LiteralPath $depDir, (Join-Path $buildDir 'autofilesync.res') -Recurse -Force -ErrorAction SilentlyContinue }
    $clArgs += "/Fd`"$buildDir\vc.pdb`"", "/sourceDependencies `"$depDir\\`"",
               "/ifcOutput `"$buildDir\\`"", "/ifcSearchDir `"$buildDir`""
    $flagsFile = Join-Path $buildDir 'cl.flags'
    Set-ContentIfChanged $flagsFile $clArgs
    $sources = Get-ProjectSources
    New-Item -ItemType Directory -Force $depDir | Out-Null
    Build-ModuleInterfaces @($sources | Where-Object { Test-ModuleInterface $_ }) $clArgs $flagsFile $depDir
    $outdated = @($sources | Where-Object { -not (Test-ModuleInterface $_) -and (Test-ObjectOutdated $_ $flagsFile $depDir) })

    if ($outdated.Count -gt 0) {
        # Ein Objekt, dessen Uebersetzung scheitert, darf nicht als aktuell durchgehen.
        foreach ($s in $outdated) { Remove-Item -LiteralPath (Get-ObjectPath $s) -ErrorAction SilentlyContinue }
        # Antwortdateien: die Kommandozeile aus ~70 Quellen und ebenso vielen
        # Objekten sprengt das Laengenlimit von cmd.
        $clRsp = Join-Path $buildDir 'cl.rsp'
        Set-Content -Path $clRsp -Value ($clArgs + "/Fo`"$buildDir\\`"" + ($outdated | ForEach-Object { "`"$_`"" })) -Encoding ascii
        Write-Host "Uebersetze $($outdated.Count) von $($sources.Count) Quellen der GUI-Tests ($Configuration)..."
        Push-Location $guiDir
        try { Invoke-InVcEnv "cl @`"$clRsp`"" } finally { Pop-Location }
    }
    # wxBITMAP() und wxICON() lesen unter Windows aus dem Ressourcenabschnitt; ohne
    # ihn meldet wxWidgets bei jedem Toolbar-Aufbau Assertions und das Fenster hat
    # kein Symbol. Die Pfade in der .rc sind relativ zu AFS_Desktop.
    $res = Join-Path $buildDir 'autofilesync.res'
    if (Test-Outdated $res (Get-ResourceInputs)) {
        Push-Location (Join-Path $root 'AFS_Desktop')
        try { Invoke-InVcEnv "rc /nologo /fo `"$res`" autofilesync.rc" } finally { Pop-Location }
    }

    $wxLibs = "wxmsw33${wxSuffix}_html.lib", "wxmsw33${wxSuffix}_core.lib", "wxmsw33${wxSuffix}_adv.lib",
              "wxbase33${wxSuffix}.lib", "wxtiff$(if ($debug) {'d'}).lib", "wxjpeg$(if ($debug) {'d'}).lib",
              "wxpng$(if ($debug) {'d'}).lib", "wxzlib$(if ($debug) {'d'}).lib",
              "wxregexu$(if ($debug) {'d'}).lib", "wxexpat$(if ($debug) {'d'}).lib"
    $llamaLibDir = Join-Path $llamaPkgDir "$(if ($debug) {'debug\'})lib"
    $ggmlLibDir = Join-Path $ggmlPkgDir "$(if ($debug) {'debug\'})lib"
    $curlLibDir = Join-Path $curlPkgDir "$(if ($debug) {'debug\'})lib"
    $linkArgs = @("/OUT:`"$exe`"", '/SUBSYSTEM:CONSOLE', '/DEBUG',
                  "/LIBPATH:`"$gtestLibDir`"", "/LIBPATH:`"$vcpkgLibDir`"", "/LIBPATH:`"$wxLibDir`"",
                  "/LIBPATH:`"$llamaLibDir`"", "/LIBPATH:`"$ggmlLibDir`"", "/LIBPATH:`"$curlLibDir`"")
    # Nur die Objekte der Projektquellen: im Verzeichnis liegen noch die Objekte
    # inzwischen entfernter Quellen, deren Verweise niemand mehr aufloest.
    $objects = @($sources | ForEach-Object { Get-ObjectPath $_ })
    foreach ($o in $objects) { $linkArgs += "`"$o`"" }
    $linkArgs += "`"$res`""
    $linkArgs += 'gtest.lib', 'libssh2.lib', 'libssl.lib', 'libcrypto.lib', 'ws2_32.lib', 'iphlpapi.lib', 'crypt32.lib', 'intl.lib'
    $linkArgs += 'llama.lib', 'ggml.lib', 'ggml-cpu.lib', 'ggml-base.lib'
    $linkArgs += "libcurl$(if ($debug) {'-d'}).lib"
    $linkArgs += $wxLibs
    $linkArgs += 'kernel32.lib', 'user32.lib', 'gdi32.lib', 'comdlg32.lib', 'winspool.lib', 'winmm.lib',
                 'shell32.lib', 'shlwapi.lib', 'comctl32.lib', 'ole32.lib', 'oleaut32.lib', 'uuid.lib',
                 'rpcrt4.lib', 'advapi32.lib', 'version.lib', 'wsock32.lib', 'wininet.lib'
    $linkRsp = Join-Path $buildDir 'link.rsp'
    Set-ContentIfChanged $linkRsp $linkArgs
    if (Test-Outdated $exe ($objects + $res + $linkRsp)) {
        Write-Host "Linke $exe..."
        Invoke-InVcEnv "link /nologo @`"$linkRsp`""
    } else { Write-Host "GUI-Tests sind aktuell, kein Bau noetig." }
    Compile-MessageCatalogues
    Copy-HelpBooks
}

if (-not (Test-Path $exe)) { throw "Testprogramm nicht gefunden: $exe" }

# libssh2, OpenSSL, llama, ggml und curl kommen als DLL aus dem vcpkg-Baum.
$llamaBinDir = Join-Path $llamaPkgDir "$(if ($debug) {'debug\'})bin"
$ggmlBinDir = Join-Path $ggmlPkgDir "$(if ($debug) {'debug\'})bin"
$curlBinDir = Join-Path $curlPkgDir "$(if ($debug) {'debug\'})bin"
$env:PATH = "$vcpkgBinDir;$gtestBinDir;$llamaBinDir;$ggmlBinDir;$curlBinDir;$env:PATH"
$testArgs = @()
$testFilter = Get-TestFilter
if ($testFilter) { $testArgs += "--gtest_filter=$testFilter" }
# Wer eine deaktivierte Gruppe ausdruecklich nennt, will sie laufen sehen.
if ($Tests -match 'DISABLED_') { $testArgs += '--gtest_also_run_disabled_tests' }
if ($List) { $testArgs += '--gtest_list_tests' } else {
    Write-Host ''
    Write-Host 'GUI-Tests laufen auf dem aktiven Desktop - bitte Maus und Tastatur nicht benutzen.' -ForegroundColor Yellow
}
& $exe @testArgs
exit $LASTEXITCODE
