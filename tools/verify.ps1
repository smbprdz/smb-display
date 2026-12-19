# Exercise only passive GUI-subsystem commands, never an interactive instance.
[CmdletBinding()]
param(
    [string]$Executable=(Join-Path $PSScriptRoot '..\build\Release\SMBDisplay.exe'),
    [string]$Calibration
)
$ErrorActionPreference='Stop'
if(Get-Process -Name SMBDisplay -ErrorAction SilentlyContinue) {throw 'Feche a instância aberta antes da verificação de atalhos.'}
$binary=Get-Item -LiteralPath $Executable
$version=(Get-Content -LiteralPath (Join-Path $PSScriptRoot '..\VERSION') -Raw).Trim()
if($binary.VersionInfo.ProductVersion -ne $version -or $binary.VersionInfo.CompanyName -ne 'SIMBAproduz'){throw 'Recursos de versão divergentes.'}
$pe=[IO.BinaryReader]::new([IO.File]::OpenRead($binary.FullName))
try {
    $pe.BaseStream.Position=0x3c
    $pe.BaseStream.Position=$pe.ReadInt32()
    if($pe.ReadUInt32() -ne 0x4550 -or $pe.ReadUInt16() -ne 0x8664){throw 'Executável inválido ou de outra arquitetura.'}
} finally { $pe.Dispose() }
$dir=Join-Path $PSScriptRoot ('..\build\verify-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $dir | Out-Null
$dir=(Resolve-Path -LiteralPath $dir).Path
$exe=Join-Path $dir 'SMBDisplay.exe'
$profileFile=Join-Path $dir 'SMBDisplay.json'
Copy-Item -LiteralPath $binary.FullName -Destination $exe
function Invoke-PassiveProof([string]$Case,[string]$Mode,[int]$Code,[string]$Expected) {
    if($Mode -notin @('--diagnostico','--verificar','--verificar-zonas')) {throw 'Apenas comandos sem hook.'}
    $out=Join-Path $dir "$Case.txt"
    $p=Start-Process -FilePath $exe -ArgumentList $Mode -WindowStyle Hidden -RedirectStandardOutput $out -PassThru
    if(!$p.WaitForExit(12000)){throw "Tempo excedido no ensaio $Case."}
    $p.Refresh()
    $text=Get-Content -LiteralPath $out -Raw -Encoding UTF8
    if($p.ExitCode -ne $Code -or $text -notmatch $Expected){throw "Resposta inesperada em $Case, código $($p.ExitCode)."}
    Write-Output "[ok] $Case"
}
Invoke-PassiveProof 'emergency-registered-disarmed-released' '--verificar' 0 'PASS'
Invoke-PassiveProof 'missing' '--diagnostico' 0 'Configuração ausente'
Invoke-PassiveProof 'zones-need-calibration' '--verificar-zonas' 2 'Calibração não disponível'
if(Test-Path -LiteralPath $profileFile){throw 'Diagnóstico criou dados.'}
[IO.File]::WriteAllText($profileFile,'{"schema":')
$before=(Get-FileHash -LiteralPath $profileFile).Hash
Invoke-PassiveProof 'invalid' '--diagnostico' 2 'Configuração inválida'
if((Get-FileHash -LiteralPath $profileFile).Hash -ne $before){throw 'Diagnóstico alterou dados.'}
if($Calibration) {
    Copy-Item -LiteralPath $Calibration -Destination "$profileFile.bak"
    Invoke-PassiveProof 'recovery' '--diagnostico' 2 'Configuração recuperada'
    $cfg=Get-Content -LiteralPath $Calibration -Raw -Encoding utf8 | ConvertFrom-Json
    $cfg.displays.signature='0000000000000000'
    [IO.File]::WriteAllText($profileFile,($cfg|ConvertTo-Json -Compress -Depth 10))
    Invoke-PassiveProof 'different-topology' '--diagnostico' 2 'outra topologia'
    [IO.File]::WriteAllBytes($profileFile,[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Calibration).Path))
    Invoke-PassiveProof 'calibrated' '--diagnostico' 0 'Configuração válida'
    Invoke-PassiveProof 'calibrated-emergency-proof' '--verificar' 0 'PASS'
    Invoke-PassiveProof 'zones-checked' '--verificar-zonas' 0 'PASS'
    if(Get-ChildItem -LiteralPath $dir -File -Filter 'SMBDisplay.zonas.*.json') {throw 'A inspeção de zonas não deve gravar dados.'}
    $sig=(Get-Content -LiteralPath $profileFile -Raw -Encoding utf8 | ConvertFrom-Json).displays.signature
    if($sig -cnotmatch '^[a-f0-9]{16}$') {throw 'Assinatura inválida.'}
    $zoneFile=Join-Path $dir "SMBDisplay.zonas.$sig.json"
    [IO.File]::WriteAllText($zoneFile,'{"schema":-1}')
    Invoke-PassiveProof 'zones-invalid' '--verificar-zonas' 2 'REVISAR'
    Remove-Item -LiteralPath $zoneFile
    if((Get-FileHash -LiteralPath $profileFile).Hash -ne (Get-FileHash -LiteralPath $Calibration).Hash) {
        throw 'O ensaio alterou os dados de entrada.'
    }
    Remove-Item -LiteralPath "$profileFile.bak"
}
Remove-Item -LiteralPath $profileFile
Write-Output "PASS x64 $version | $dir"
