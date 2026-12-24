[CmdletBinding()]
param(
    [ValidateSet('Release','Debug')][string]$Configuration='Release',
    [ValidateSet('All','App','Tests','Geometry')][string]$Target='All',
    [switch]$Rebuild
)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$out=Join-Path $repo "build\$Configuration"
if ($Target -eq 'Geometry') { $out=Join-Path $out 'math' }
New-Item -ItemType Directory -Force -Path $out | Out-Null
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64' -or !(Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) {throw 'Instale a carga de trabalho C++ x64 do Visual Studio com Windows SDK.'}
    $dev=Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    $lines=& $env:ComSpec /d /s /c ('""'+$dev+'" >nul && set"')
    if ($LASTEXITCODE) {throw 'Falha ao preparar MSVC x64.'}
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') {
            [Environment]::SetEnvironmentVariable($Matches[1],$Matches[2],'Process')
        }
    }
}
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {throw 'Ambiente de compilação precisa ser x64.'}
$common=@('/nologo','/std:c++20','/EHsc','/utf-8','/permissive-','/Zc:__cplusplus','/Zc:preprocessor',
    '/W4','/WX','/external:anglebrackets','/external:W0','/DUNICODE','/D_UNICODE','/DNOMINMAX',
    '/DWIN32_LEAN_AND_MEAN','/D_WIN32_WINNT=0x0A00','/guard:cf',"/I$repo\src")
if ($Target -eq 'Geometry') { $common+='/DSMB_GEOMETRY_ONLY' }
if ($Configuration -eq 'Release') {$common+=@('/MT','/O2','/DNDEBUG','/Gy','/Gw')}
else {$common+=@('/MTd','/Od','/Zi','/RTC1')}
function Invoke-CompileNative([string[]]$Units) {
    $sources=@()
    foreach ($u in $Units) {
        $name=Split-Path $u -Leaf
        $source=Get-Item -LiteralPath "$repo\$u.cpp"
        $obj=Get-Item -LiteralPath "$out\$name.obj" -ErrorAction SilentlyContinue
        if ($Rebuild -or !$obj -or $source.LastWriteTimeUtc -gt $obj.LastWriteTimeUtc -or $stamp -gt $obj.LastWriteTimeUtc) {
            $sources+=$source.FullName
        }
    }
    if ($sources) {
        & cl.exe @common /MP4 /FS /c @sources
        if ($LASTEXITCODE) {throw 'Falha no compilador C++.'}
    }
}
function Invoke-LinkNative([string]$Name, [string[]]$Units, [string]$System, [string[]]$Extra=@()) {
    $objects=@($Units | ForEach-Object {(Split-Path $_ -Leaf)+'.obj'})
    $flags=@('/nologo',"/out:$Name.exe","/subsystem:$System",'/machine:x64','/dynamicbase','/nxcompat','/guard:cf','/highentropyva','/incremental:no','/opt:ref','/opt:icf')
    if ($Configuration -eq 'Debug') {$flags+='/debug'}
    & link.exe @flags @objects @Extra user32.lib gdi32.lib gdiplus.lib shcore.lib shell32.lib ole32.lib comctl32.lib advapi32.lib dwmapi.lib msimg32.lib windowsapp.lib comdlg32.lib wtsapi32.lib uuid.lib
    if ($LASTEXITCODE) {throw "Falha ao vincular $Name."}
}
Push-Location -LiteralPath $out
try {
    $headers=@(Get-ChildItem -Path "$repo\src\*.hpp","$repo\tests\*.hpp") + @(Get-Item -LiteralPath $PSCommandPath)
    $stamp=($headers | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1).LastWriteTimeUtc
    $core=@('src\geometry','src\zones')
    $tests=@('tests\geometry_tests','tests\zones_tests')
    if ($Target -ne 'Geometry') {
        $core+=@('src\displays','src\config','src\profiles','src\startup','src\safety','src\input','src\editor','src\ui','src\desk_edit','src\desk_store','src\recognition','src\photo','src\zone_editor','src\zone_paint','src\zone_window','src\snap')
        $tests+=@('tests\config_tests','tests\profile_tests','tests\safety_tests','tests\editor_tests','tests\studio_tests','tests\snap_tests','tests\desk_tests')
    }
    $app=@('src\main','src\app')
    $units=$core
    if ($Target -in 'All','Tests','Geometry') {$units+=$tests}
    if ($Target -in 'All','App') {$units+=$app}
    Invoke-CompileNative -Units $units
    if ($Target -in 'All','Tests','Geometry') {
        Invoke-LinkNative -Name 'DisplayTests' -Units ($core+$tests) -System 'console'
        & .\DisplayTests.exe
        if ($LASTEXITCODE) {throw 'Falha nos testes de produto.'}
    }
    if ($Target -in 'All','App') {
        & "$PSScriptRoot\icon.ps1" -Destination "$out\SMBDisplay.ico"
        & "$PSScriptRoot\icon.ps1" -Destination "$out\Active.ico" -State Active
        & "$PSScriptRoot\icon.ps1" -Destination "$out\Paused.ico" -State Paused
        & rc.exe /nologo "/I$repo\res" /foapp.res "$repo\res\app.rc"
        if ($LASTEXITCODE) {throw 'Falha nos recursos Win32.'}
        Invoke-LinkNative -Name 'SMBDisplay' -Units ($core+$app) -System 'windows' -Extra @('app.res','/manifest:no')
        Write-Output "$out\SMBDisplay.exe"
    }
} finally { Pop-Location }
