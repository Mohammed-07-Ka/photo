param([switch]$Remove)
$ErrorActionPreference='Stop'
$base='HKCU:\Software\LocalPhotos\Capabilities'
$prog='HKCU:\Software\Classes\LocalPhotos.Image'
$app='HKCU:\Software\Classes\Applications\LocalPhotos.exe'
$apps='HKCU:\Software\RegisteredApplications'
$exts='jpg jpeg jfif jpe png bmp dib rle ico wdp jxr hdp tif tiff gif webp tga qoi svg heic heif avif 3fr ari arw bay cap cr2 cr3 crw dcs dcr drf eip erf fff iiq k25 kdc mef mos mrw nef nrw orf ori pef ptx pxn raf raw rw2 rwl sr2 srf srw x3f dng'.Split(' ')
if($Remove) {
    Remove-ItemProperty -LiteralPath $apps -Name LocalPhotos -ErrorAction SilentlyContinue
    foreach($ext in $exts){
        Remove-ItemProperty -LiteralPath "HKCU:\Software\Classes\.$ext\OpenWithProgids" -Name LocalPhotos.Image -ErrorAction SilentlyContinue
    }
    foreach($key in $base,$prog,$app) {
        if(Test-Path -LiteralPath $key){Remove-Item -LiteralPath $key -Recurse}
    }
    return
}
$exe=Join-Path $PSScriptRoot 'LocalPhotos.exe'
if($exe -notmatch '^[A-Za-z]:\\' -or !(Test-Path -LiteralPath $exe -PathType Leaf)){throw 'Run from the local release folder.'}
$icon='"'+$exe+'",0'
$cmd='"'+$exe+'" "%1"'
New-Item "$prog\shell\open\command" -Force | Out-Null
New-Item "$prog\DefaultIcon" -Force | Out-Null
Set-Item -LiteralPath $prog -Value 'Local Photos image'
Set-ItemProperty -LiteralPath $prog -Name FriendlyTypeName -Value 'Local Photos image'
New-ItemProperty -LiteralPath $prog -Name ImageOptionFlags -PropertyType DWord -Value 1 -Force | Out-Null
Set-Item -LiteralPath "$prog\DefaultIcon" -Value $icon
Set-Item -LiteralPath "$prog\shell\open\command" -Value $cmd
New-Item "$app\shell\open\command" -Force | Out-Null
New-Item "$app\DefaultIcon" -Force | Out-Null
New-Item "$app\SupportedTypes" -Force | Out-Null
Set-ItemProperty -LiteralPath $app -Name FriendlyAppName -Value 'Local Photos'
Set-Item -LiteralPath "$app\DefaultIcon" -Value $icon
Set-Item -LiteralPath "$app\shell\open\command" -Value $cmd
New-Item "$base\FileAssociations" -Force | Out-Null
New-Item "$base\MimeAssociations" -Force | Out-Null
Set-ItemProperty $base ApplicationName 'Local Photos'
Set-ItemProperty $base ApplicationDescription 'Offline image viewer'
Set-ItemProperty $base ApplicationIcon $icon
foreach($mime in 'image/bmp','image/gif','image/jpeg','image/pjpeg','image/png','image/tiff','image/webp','image/x-icon','image/svg+xml','image/heic','image/heif','image/avif','image/vnd.ms-photo'){
    New-ItemProperty -LiteralPath "$base\MimeAssociations" -Name $mime -Value 'LocalPhotos.Image' -PropertyType String -Force | Out-Null
}
foreach($ext in $exts){
    Set-ItemProperty "$base\FileAssociations" ".$ext" 'LocalPhotos.Image'
    Set-ItemProperty "$app\SupportedTypes" ".$ext" ''
    $ow=[Microsoft.Win32.Registry]::CurrentUser.CreateSubKey("Software\Classes\.$ext\OpenWithProgids")
    $ow.SetValue('LocalPhotos.Image',[byte[]]@(),[Microsoft.Win32.RegistryValueKind]::None)
    $ow.Close()
}
if(!(Test-Path $apps)){New-Item $apps | Out-Null}
Set-ItemProperty $apps LocalPhotos 'Software\LocalPhotos\Capabilities'
Write-Output 'Registered all 58 image formats with icon. Choose Local Photos in Settings > Apps > Default apps.'
