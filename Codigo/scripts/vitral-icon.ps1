param([Parameter(Mandatory)][string]$Logo)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$image=[Drawing.Image]::FromFile((Resolve-Path $Logo).Path)
$sizes=256,128,64,48,32,24,16
$offset=6+16*$sizes.Count
$writer=[IO.BinaryWriter]::new([IO.File]::Create("$PSScriptRoot\..\assets\vitral.ico"))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    foreach($size in $sizes){
        $bitmap=[Drawing.Bitmap]::new($size,$size)
        $g=[Drawing.Graphics]::FromImage($bitmap)
        $g.InterpolationMode='HighQualityBicubic'
        $ratio=$size/[Math]::Max($image.Width,$image.Height)
        $w=[int]($ratio*$image.Width)
        $h=[int]($ratio*$image.Height)
        $g.DrawImage($image,[int](($size-$w)/2),[int](($size-$h)/2),$w,$h)
        $buf=[IO.MemoryStream]::new()
        $bitmap.Save($buf,[Drawing.Imaging.ImageFormat]::Png)
        $writer.Write([uint16](($size%256)*257))
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([int]$buf.Length)
        $writer.Write([int]$offset)
        $pos=$writer.BaseStream.Position
        $writer.BaseStream.Position=$offset
        $writer.Write($buf.ToArray())
        $offset+=$buf.Length
        $writer.BaseStream.Position=$pos
        $buf.Dispose()
        $g.Dispose()
        $bitmap.Dispose()
    }
} finally { $writer.Dispose(); $image.Dispose() }
