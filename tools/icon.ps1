# Build the application icon from the two-monitor symbol. Windows only.
param([Parameter(Mandatory)][string]$Destination,[ValidateSet('App','Active','Paused')][string]$State='App')
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$images=@()
foreach($n in @(16,20,24,32,40,48,64,128,256)){
    $bitmap=[Drawing.Bitmap]::new($n,$n)
    $g=[Drawing.Graphics]::FromImage($bitmap)
    $g.SmoothingMode=[Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.ScaleTransform(($n/64.0),($n/64.0))
    $color=switch($State) {
        'Active' { [Drawing.Color]::FromArgb(17,136,94) }
        'Paused' { [Drawing.Color]::FromArgb(95,101,122) }
        default { [Drawing.Color]::FromArgb(184,47,117) }
    }
    $brush=[Drawing.SolidBrush]::new($color)
    $pen=[Drawing.Pen]::new([Drawing.Color]::White,3.4)
    $white=[Drawing.Brushes]::White
    $g.FillRectangle($brush,13,1,38,62)
    $g.FillRectangle($brush,1,13,62,38)
    foreach($x in @(1,39)){foreach($y in @(1,39)){$g.FillEllipse($brush,$x,$y,24,24)}}
    $g.DrawRectangle($pen,10,13,44,29)
    $g.FillRectangle($brush,20,28,34,23)
    $g.FillRectangle($white,25,32,25,17)
    $g.DrawLine($pen,21,53,54,53)
    if($State -eq 'Paused'){
        $g.FillRectangle($brush,20,27,37,30)
        $g.FillRectangle($white,26,32,8,21);$g.FillRectangle($white,41,32,8,21)
    }
    $stream=[IO.MemoryStream]::new()
    $bitmap.Save($stream,[Drawing.Imaging.ImageFormat]::Png)
    $images+=@([pscustomobject]@{Width=$n;Data=$stream.ToArray()})
    $pen.Dispose();$brush.Dispose();$g.Dispose();$bitmap.Dispose();$stream.Dispose()
}
$writer=[IO.BinaryWriter]::new([IO.File]::Create($Destination))
try{
    $writer.Write([uint16]0);$writer.Write([uint16]1);$writer.Write([uint16]$images.Count)
    $pos=6+16*$images.Count
    foreach($item in $images){
        $w=[byte]($item.Width%256)
        $writer.Write($w);$writer.Write($w);$writer.Write([uint16]0)
        $writer.Write([uint16]1);$writer.Write([uint16]32)
        $writer.Write([uint32]$item.Data.Length);$writer.Write([uint32]$pos)
        $pos+=$item.Data.Length
    }
    foreach($item in $images){$writer.Write([byte[]]$item.Data)}
}finally{$writer.Dispose()}
