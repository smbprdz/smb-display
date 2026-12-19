[CmdletBinding()]
param([string]$Executable=(Join-Path $PSScriptRoot '..\build\Release\SMBDisplay.exe'))
$ErrorActionPreference='Stop'
$exe=(Resolve-Path -LiteralPath $Executable).Path
if(Get-Process -Name SMBDisplay -ErrorAction SilentlyContinue) {throw 'Feche o SMB Display antes da medição.'}
$p=Start-Process -PassThru -WindowStyle Hidden -FilePath $exe -ArgumentList '--medir'
if ($p.WaitForExit(2000)) {throw "Início recusado. Código $($p.ExitCode)."}
$p.Refresh()
$a=$p.TotalProcessorTime
$watch=[Diagnostics.Stopwatch]::StartNew()
$samples=foreach($i in 1..30) {
    if ($p.WaitForExit(1000)) {throw "Ensaio interrompido. Código $($p.ExitCode)."}
    $p.Refresh()
    [pscustomobject]@{ Resident=$p.WorkingSet64;Private=$p.PrivateMemorySize64;Handles=$p.HandleCount }
}
$elapsed=$watch.Elapsed.TotalSeconds
$cpu=($p.TotalProcessorTime-$a).TotalSeconds
if(!$p.WaitForExit(9000)) {throw 'O encerramento normal excedeu o limite esperado.'}
if($p.ExitCode -ne 0) {throw "Ensaio inválido. Código $($p.ExitCode)."}
$ram=$samples | Measure-Object Resident -Average -Maximum -Minimum
$bytes=$samples | Measure-Object Private -Average -Maximum
$handles=$samples | Measure-Object Handles -Maximum -Minimum
[pscustomobject]@{
    mode='suspended-tray-no-hook';sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    samples=$samples.Count;seconds=[math]::Round($elapsed,3)
    processCpuSeconds=$cpu;logicalProcessors=[Environment]::ProcessorCount
    percentSingleCore=[math]::Round(100*$cpu/$elapsed,5)
    percentMachine=[math]::Round(100*$cpu/$elapsed/[Environment]::ProcessorCount,5)
    workingSetMeanMiB=[math]::Round($ram.Average/1MB,3);workingSetMaxMiB=[math]::Round($ram.Maximum/1MB,3)
    privateBytesMeanMiB=[math]::Round($bytes.Average/1MB,3);privateBytesMaxMiB=[math]::Round($bytes.Maximum/1MB,3)
    handlesMin=$handles.Minimum;handlesMax=$handles.Maximum;exitCode=$p.ExitCode
} | ConvertTo-Json
