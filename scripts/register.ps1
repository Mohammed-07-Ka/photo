param([switch]$Remove)
$ErrorActionPreference='Stop'
$base='HKCU:\Software\LocalPhotos\Capabilities'
$prog='HKCU:\Software\Classes\LocalPhotos.Image'
$apps='HKCU:\Software\RegisteredApplications'
if($Remove) {
    Remove-ItemProperty -LiteralPath $apps -Name LocalPhotos -ErrorAction SilentlyContinue
    foreach($key in $base,$prog) {
        if(Test-Path -LiteralPath $key){Remove-Item -LiteralPath $key -Recurse}
    }
    return
}
$exe=Join-Path $PSScriptRoot 'LocalPhotos.exe'
if($exe -notmatch '^[A-Za-z]:\\' -or !(Test-Path -LiteralPath $exe -PathType Leaf)){throw 'Run from the local release folder.'}
New-Item "$prog\shell\open\command" -Force | Out-Null
Set-Item -LiteralPath "$prog\shell\open\command" -Value ('"'+$exe+'" "%1"')
Set-Item -LiteralPath $prog -Value 'Local Photos image'
New-Item "$base\FileAssociations" -Force | Out-Null
Set-ItemProperty $base ApplicationName 'Local Photos'
Set-ItemProperty $base ApplicationDescription 'Offline image viewer'
foreach($ext in 'jpg jpeg jfif jpe png bmp ico wdp jxr hdp tif tiff gif webp tga qoi svg heic heif avif 3fr ari arw bay cap cr2 cr3 crw dcs dcr drf eip erf fff iiq k25 kdc mef mos mrw nef nrw orf ori pef ptx pxn raf raw rw2 rwl sr2 srf srw x3f dng'.Split(' ')){
    Set-ItemProperty "$base\FileAssociations" ".$ext" 'LocalPhotos.Image'
}
if(!(Test-Path $apps)){New-Item $apps | Out-Null}
Set-ItemProperty $apps LocalPhotos 'Software\LocalPhotos\Capabilities'
Write-Output 'Registered. Choose Local Photos in Settings > Apps > Default apps.'
