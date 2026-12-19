param([Parameter(Mandatory)][string]$Destino)
$ErrorActionPreference='Stop'
$dir=(New-Item -ItemType Directory -Path $Destino).FullName
$source=(New-Item -ItemType Directory -Path "$dir\Codigo").FullName
Set-Location (Split-Path $PSScriptRoot -Parent)
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::ExtractToDirectory("$PWD\portable\Vitral-Windows-x64.zip","$dir\App")
$files=git -c core.quotepath=false ls-files --cached --others --exclude-standard
if($LASTEXITCODE){throw 'Error leyendo el proyecto'}
foreach($file in $files){
    if($file -match '^(portable|dist|build)/' -or !(Test-Path -LiteralPath $file -PathType Leaf)){continue}
    $to=Join-Path $source $file
    [IO.Directory]::CreateDirectory((Split-Path $to)) | Out-Null
    Copy-Item -LiteralPath $file -Destination $to
}
Copy-Item scripts\Abrir-Vitral.bat,scripts\LEEME-Vitral.md $dir
$nodePath=(Get-Command node.exe).Source
@{mcpServers=@{vitral=@{command=$nodePath;args=@("$source\mcp\vitral.mjs")}}} | ConvertTo-Json -Depth 5 | Set-Content "$dir\mcp.json" -Encoding utf8
[IO.Compression.ZipFile]::CreateFromDirectory($dir,"$dir.zip",[IO.Compression.CompressionLevel]::Fastest,$true)
Get-Item "$dir.zip"
