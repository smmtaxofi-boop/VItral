param([string]$CertificateThumbprint,[uri]$TimestampUrl,[switch]$Portable)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
if(!$Portable){
if(!$CertificateThumbprint -or !$TimestampUrl -or $TimestampUrl.Scheme -notin 'https','http'){
    throw 'Falta certificado de firma de codigo o servidor de sellado de tiempo. Indica -CertificateThumbprint y -TimestampUrl.'
}
$cert=Get-ChildItem Cert:\CurrentUser\My,Cert:\LocalMachine\My -CodeSigningCert |
    Where-Object { $_.Thumbprint -eq $CertificateThumbprint -and $_.HasPrivateKey -and $_.Verify() } |
    Select-Object -First 1
if(!$cert){throw 'No se encontro un certificado de firma valido con clave privada.'}
$tool=Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin\*\x64\signtool.exe' |
    Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
if(!$tool){throw 'Falta SignTool del SDK de Windows.'}
$storeArgs=@()
if($cert.PSParentPath -like '*LocalMachine*'){$storeArgs=@('/sm')}
}
function Sign-VitralFile([string]$Path){
    & $tool.FullName sign @storeArgs /sha1 $cert.Thumbprint /fd SHA256 /tr $TimestampUrl.AbsoluteUri /td SHA256 /d Vitral $Path
    if($LASTEXITCODE){throw "Fallo la firma de $Path"}
    & $tool.FullName verify /pa /all /tw $Path
    $signature=Get-AuthenticodeSignature -LiteralPath $Path
    if($LASTEXITCODE -or $signature.Status -ne 'Valid' -or !$signature.TimeStamperCertificate -or $signature.SignerCertificate.Thumbprint -ne $cert.Thumbprint){
        throw "Firma o sello de tiempo no valido en $Path"
    }
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$compiler="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$release='build\release\Release'
$work=New-Item -ItemType Directory -Path "build\setup-$([guid]::NewGuid())"
$payload=New-Item -ItemType Directory -Path "$work\app"
New-Item -ItemType Directory -Path dist -Force | Out-Null
Copy-Item "$release\Compositor.exe" "$payload\Vitral.exe"
Copy-Item "$release\*.dll" $payload
foreach($folder in 'generic','imageformats','models','networkinformation','platforms','shaders','styles','tls'){
    Copy-Item "$release\$folder" $payload -Recurse
}
Copy-Item dependencies\imaging\notices "$payload\licenses" -Recurse
Copy-Item dependencies\packaging\notices\Qt "$payload\licenses\Qt" -Recurse
Copy-Item LICENSE,assets\fonts\Inter-LICENSE.txt,src\imaging\third_party\stb-LICENSE.txt "$payload\licenses"
foreach($lib in 'imath','openexr','jpeg_turbo','deflate'){
    $name=if($lib -eq 'deflate'){'COPYING'}else{'LICENSE.md'}
    Copy-Item "build\release\_deps\$lib-src\$name" "$payload\licenses\$lib.txt"
}
Copy-Item build\release\_deps\jpeg_turbo-src\README.ijg "$payload\licenses"
$files=Get-ChildItem $payload -File -Recurse | ForEach-Object { $_.FullName.Substring($payload.FullName.Length+1) }
[IO.File]::WriteAllLines("$work\files.txt",[string[]]$files)
$options='/nologo','/codepage:65001','/target:winexe','/platform:x64','/win32icon:assets\vitral.ico','/r:System.IO.Compression.dll','/r:System.IO.Compression.FileSystem.dll'
if(!$Portable){
    & $compiler @options /define:REMOVE "/resource:$work\files.txt,files" "/out:$payload\Desinstalar.exe" scripts\VitralSetup.cs
    if($LASTEXITCODE){throw 'Error al crear el desinstalador'}
    $files+='Desinstalar.exe'
}
$lock=Get-Content dependencies\imaging\lock.json -Raw | ConvertFrom-Json
foreach($dll in Get-ChildItem $payload -Filter *.dll -File -Recurse){
    $status=(Get-AuthenticodeSignature $dll.FullName).Status
    if($status -eq 'Valid'){continue}
    $expected=$lock.binaries | Where-Object { [IO.Path]::GetFileName($_.path) -eq $dll.Name }
    if($status -ne 'NotSigned' -or $dll.Name -notin 'heif.dll','libde265.dll' -or (Get-FileHash $dll.FullName).Hash -ne $expected.sha256){
        throw "Dependencia sin verificar: $dll"
    }
    if(!$Portable){Sign-VitralFile $dll.FullName}
}
if(!$Portable){
Sign-VitralFile "$payload\Vitral.exe"
Sign-VitralFile "$payload\Desinstalar.exe"
}
[IO.Compression.ZipFile]::CreateFromDirectory($payload.FullName,"$work\app.zip",[IO.Compression.CompressionLevel]::Fastest,$false)
if($Portable){
    [IO.Compression.ZipFile]::ExtractToDirectory("$work\app.zip","$work\test")
    $artifact="$work\app.zip"
    $destination='portable\Vitral-Windows-x64.zip'
}else{
& $compiler @options "/resource:$work\app.zip,payload" "/out:$work\Vitral-Setup.exe" scripts\VitralSetup.cs
if($LASTEXITCODE){throw 'Error al crear el instalador'}
Sign-VitralFile "$work\Vitral-Setup.exe"
Write-Output 'Instalador generado. Verificando extraccion e inicio...'
$test=Start-Process "$work\Vitral-Setup.exe" -ArgumentList "--extract ""$work\test""" -PassThru -Wait -WindowStyle Hidden
if($test.ExitCode){throw 'Error de extraccion'}
    $artifact="$work\Vitral-Setup.exe"
    $destination='dist\Vitral-Setup.exe'
}
foreach($file in $files){
    if((Get-FileHash "$payload\$file").Hash -ne (Get-FileHash "$work\test\$file").Hash){throw "Error: $file"}
}
$check=Start-Process "$work\test\Vitral.exe" -WorkingDirectory "$work\test" -ArgumentList '--update-health-check' -PassThru -Wait -WindowStyle Hidden
if($check.ExitCode){throw "Error al iniciar Vitral: $($check.ExitCode)"}
Write-Output "Verificados $($files.Count) archivos en $work\test"
New-Item -ItemType Directory -Path (Split-Path $destination) -Force | Out-Null
Copy-Item $artifact $destination
Get-FileHash $destination
