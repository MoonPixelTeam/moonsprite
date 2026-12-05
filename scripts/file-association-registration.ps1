[CmdletBinding(SupportsShouldProcess=$true)]
param([ValidateSet('Plan','Register','Unregister')][string]$Action='Plan',[string]$ExecutablePath,[string]$StatePath,[string]$TestRoot)
$ErrorActionPreference='Stop'
# Retained formats/names/Editor role: actual legacy tauri.conf.json.
# Native ProgIDs coexist with legacy installation; default changes are journaled.
if(!$ExecutablePath){$ExecutablePath=Join-Path $PSScriptRoot 'moonsprite-native.exe';if(!(Test-Path -LiteralPath $ExecutablePath)){$ExecutablePath=Join-Path $PSScriptRoot '../build/Release/moonsprite-native.exe'}}
$ExecutablePath=[IO.Path]::GetFullPath($ExecutablePath)
$directory=Split-Path $ExecutablePath -Parent
$projectIcon=Join-Path $directory 'moonsprite-file.ico'
$appIcon=Join-Path $directory 'moonsprite-app.ico'
if(!$StatePath){$StatePath=Join-Path $env:LOCALAPPDATA 'MoonSprite/Native/file-association-registration.json'}
$rows=[Collections.Generic.List[object]]::new()
function Add-Row([string]$key,[string]$name,[string]$value){$rows.Add([pscustomobject]@{Key=$key;Name=$name;Value=$value;Kind='String';Remove=$false})}
# No cmd.exe/batch interpretation. Literal Unicode/space/&/% file names remain
# one argument; native_document_launch handles startup and existing-instance IPC.
$command='"'+$ExecutablePath+'" "%1"'
$formats=@(
 [pscustomobject]@{Extension='.moonsprite';ProgId='MoonSprite.Native.Project';Description='MoonSprite pixel art project';Mime='image/x-moonsprite';Icon=$projectIcon},
 [pscustomobject]@{Extension='.msext';ProgId='MoonSprite.Native.Extension';Description='MoonSprite extension package';Mime='application/x-msext';Icon=$appIcon}
)
foreach($format in $formats){
 Add-Row $format.Extension '' $format.ProgId
 Add-Row $format.Extension 'Content Type' $format.Mime
 Add-Row ($format.Extension+'\OpenWithProgids') $format.ProgId ''
 Add-Row $format.ProgId '' $format.Description
 Add-Row ($format.ProgId+'\DefaultIcon') '' ('"'+$format.Icon+'",0')
 Add-Row ($format.ProgId+'\shell') '' 'open'
 Add-Row ($format.ProgId+'\shell\open\command') '' $command
}
$application='Applications\'+[IO.Path]::GetFileName($ExecutablePath)
Add-Row $application 'FriendlyAppName' 'MoonSprite'
Add-Row ($application+'\DefaultIcon') '' ('"'+$appIcon+'",0')
Add-Row ($application+'\shell\open\command') '' $command
foreach($format in $formats){Add-Row ($application+'\SupportedTypes') $format.Extension ''}
. (Join-Path $PSScriptRoot 'windows-registration.ps1')
Invoke-NativeWindowsRegistration -Action $Action -Rows $rows.ToArray() -IdentityPath $ExecutablePath -RequiredFiles @($ExecutablePath,$projectIcon,$appIcon) -StatePath $StatePath -TestRoot $TestRoot -Label 'MoonSprite native project/extension file association'
