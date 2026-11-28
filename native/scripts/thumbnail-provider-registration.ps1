[CmdletBinding(SupportsShouldProcess=$true)]
param([ValidateSet('Plan','Register','Unregister')][string]$Action='Plan',[string]$DllPath,[string]$StatePath,[string]$TestRoot)
$ErrorActionPreference='Stop'
# Exact table from legacy windows/thumbnail-provider.nsh; add reversible native
# value ownership without deleting shared registry subtrees or legacy settings.
$clsid='{1A7C2847-2CD7-4D31-98F0-4D844840E2B7}'
$handler='{E357FCCD-A995-4576-B01F-234630154E96}'
if(!$DllPath){$DllPath=Join-Path $PSScriptRoot 'moonsprite_thumbnail.dll';if(!(Test-Path -LiteralPath $DllPath)){$DllPath=Join-Path $PSScriptRoot '../build/Release/moonsprite_thumbnail.dll'}}
$DllPath=[IO.Path]::GetFullPath($DllPath)
$iconPath=Join-Path (Split-Path $DllPath -Parent) 'moonsprite-file.ico'
if(!$StatePath){$StatePath=Join-Path $env:LOCALAPPDATA 'MoonSprite/Native/shell-thumbnail-registration.json'}
$StatePath=[IO.Path]::GetFullPath($StatePath)
$rows=[Collections.Generic.List[object]]::new()
function Add-Row([string]$key,[string]$name,$value,[string]$kind='String',[bool]$remove=$false){$rows.Add([pscustomobject]@{Key=$key;Name=$name;Value=$value;Kind=$kind;Remove=$remove})}
Add-Row "CLSID\$clsid" '' 'MoonSprite Thumbnail Provider'
Add-Row "CLSID\$clsid\InprocServer32" '' $DllPath
Add-Row "CLSID\$clsid\InprocServer32" 'ThreadingModel' 'Apartment'
foreach($key in @('.moonsprite','MoonSprite.Project','MoonSprite Project','SystemFileAssociations\.moonsprite')){
 Add-Row $key 'PerceivedType' 'Image'
 Add-Row $key 'TypeOverlay' $null 'String' $true
 Add-Row "$key\DefaultIcon" '' "$iconPath,0"
 Add-Row "$key\ShellEx\$handler" '' $clsid
}
foreach($key in @('.moonsprite','SystemFileAssociations\.moonsprite')){Add-Row $key 'Content Type' 'image/x-moonsprite'}
Add-Row 'SystemFileAssociations\.moonsprite' 'ImageOptionFlags' 1 'DWord'
. (Join-Path $PSScriptRoot 'windows-registration.ps1')
Invoke-NativeWindowsRegistration -Action $Action -Rows $rows.ToArray() -IdentityPath $DllPath -RequiredFiles @($DllPath,$iconPath) -StatePath $StatePath -TestRoot $TestRoot -Label 'MoonSprite thumbnail provider'
