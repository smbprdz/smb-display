# Package only a tested Release. The optional calibration stays in a local package.
[CmdletBinding()]
param([string]$Calibration,[string]$OutputRoot)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$version=(Get-Content -LiteralPath "$repo\VERSION" -Raw).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?$') {throw 'Versão inválida.'}
if(!$OutputRoot) {$OutputRoot=Join-Path $repo 'dist'}
$exe=Join-Path $repo 'build\Release\SMBDisplay.exe'
if(!(Test-Path -LiteralPath $exe -PathType Leaf)) {throw 'Compile e valide Release x64 primeiro.'}
$name="SMB-Display-$version-win-x64"
if($Calibration) {$name+='-local'}
$dest=Join-Path $OutputRoot $name
$archive=$dest+'.zip'
if((Test-Path -LiteralPath $dest) -or (Test-Path -LiteralPath $archive)){throw 'Destino já existe. Preserve a versão anterior e indique outro OutputRoot.'}
& "$PSScriptRoot\verify.ps1" -Executable $exe -Calibration $Calibration
New-Item -ItemType Directory -Path $dest | Out-Null
$dest=(Resolve-Path -LiteralPath $dest).Path
$files=@('SMBDisplay.exe','LEIA-ME.txt')
Copy-Item -LiteralPath $exe -Destination "$dest\SMBDisplay.exe"
Copy-Item -LiteralPath "$repo\docs\LEIA-ME.txt" -Destination "$dest\LEIA-ME.txt"
if($Calibration){
    Copy-Item -LiteralPath $Calibration -Destination "$dest\SMBDisplay.json"
    $files+='SMBDisplay.json'
}
$hashes=foreach($name in $files){
    $h=(Get-FileHash -LiteralPath "$dest\$name" -Algorithm SHA256).Hash
    "$h  $name"
}
[IO.File]::WriteAllLines("$dest\SHA256.txt",[string[]]$hashes,[Text.Encoding]::ASCII)
$files+='SHA256.txt'
$payload=$files | ForEach-Object {Join-Path $dest $_}
Compress-Archive -LiteralPath $payload -DestinationPath $archive -CompressionLevel Optimal
$zip=[IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $archive).Path)
try {
    if($zip.Entries.Count -ne $files.Count) {throw 'Quantidade de entradas inesperada.'}
    foreach($entry in $zip.Entries) {
        if($entry.FullName -cnotin $files){throw 'Entrada não permitida no pacote.'}
        $stream=$entry.Open()
        try { $hash=(Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
        finally { $stream.Dispose() }
        if ($hash -ne (Get-FileHash -LiteralPath "$dest\$($entry.Name)" -Algorithm SHA256).Hash) {
            throw 'Arquivo divergente após compactação.'
        }
    }
} finally { $zip.Dispose() }
Write-Output "Pasta verificada $dest"
Write-Output "Arquivo verificado $archive"
Get-FileHash -LiteralPath "$dest\SMBDisplay.exe",$archive -Algorithm SHA256 | Format-List
