param([string]$DllPath)
$ErrorActionPreference='Stop'
$nativeRoot=Split-Path $PSScriptRoot -Parent
if(!$DllPath){$DllPath=Join-Path $nativeRoot 'build/Release/moonsprite_thumbnail.dll'}
$script=Join-Path $PSScriptRoot 'thumbnail-provider-registration.ps1'
$guid=[guid]::NewGuid().ToString()
$testRoot="Software\MoonSprite.Native.Thumbnail.Tests\$guid"
$output=Join-Path $nativeRoot "build/thumbnail-registration-owned-$guid"
New-Item -ItemType Directory -Path $output -Force | Out-Null
Set-Content -LiteralPath (Join-Path $output 'test-owned.marker') -Value $testRoot
$state=Join-Path $output 'registration.json'
$base=[Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::CurrentUser,[Microsoft.Win32.RegistryView]::Registry64)
function Require([bool]$value,[string]$why){if(!$value){throw $why}}
function Read-Value([string]$key,[string]$name){$entry=$base.OpenSubKey("$testRoot\$key");if(!$entry){return $null};try{return $entry.GetValue($name,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)}finally{$entry.Dispose()}}
function Put-Value([string]$key,[string]$name,$value,[Microsoft.Win32.RegistryValueKind]$kind=[Microsoft.Win32.RegistryValueKind]::String){$entry=$base.CreateSubKey("$testRoot\$key");try{$entry.SetValue($name,$value,$kind)}finally{$entry.Dispose()}}
try{
 & $script -Action Register -DllPath $DllPath -StatePath $state -TestRoot $testRoot -WhatIf
 Require (!(Test-Path -LiteralPath $state) -and !$base.OpenSubKey($testRoot)) 'WhatIf changed storage/registry'
 $clsid='{1A7C2847-2CD7-4D31-98F0-4D844840E2B7}'
 Put-Value "CLSID\$clsid\InprocServer32" '' 'D:\旧版 路径\moonsprite_thumbnail.dll'
 Put-Value '.moonsprite' 'TypeOverlay' ([byte[]]@(1,128,255)) ([Microsoft.Win32.RegistryValueKind]::Binary)
 Put-Value 'SystemFileAssociations\.moonsprite' 'Unrelated' 'retain me'
 $empty=$base.CreateSubKey("$testRoot\MoonSprite Project");$empty.Dispose()
 & $script -Action Register -DllPath $DllPath -StatePath $state -TestRoot $testRoot -Confirm:$false
 Require ((Read-Value "CLSID\$clsid\InprocServer32" '') -eq [IO.Path]::GetFullPath($DllPath)) 'Registration points to wrong DLL'
 Require ((Read-Value 'SystemFileAssociations\.moonsprite' 'ImageOptionFlags') -eq 1) 'Original NSIS ImageOptionFlags missing'
 Require ($null -eq (Read-Value '.moonsprite' 'TypeOverlay')) 'Original overlay removal not applied'
 $journal=Get-Content -LiteralPath $state -Raw
 & $script -Action Register -DllPath $DllPath -StatePath $state -TestRoot $testRoot -Confirm:$false
 Require ((Get-Content -LiteralPath $state -Raw) -ceq $journal) 'Repeated register replaced original recovery journal'
 Put-Value 'MoonSprite.Project' 'PerceivedType' 'external change'
 $refused=$false;try{& $script -Action Register -DllPath $DllPath -StatePath $state -TestRoot $testRoot -Confirm:$false}catch{$refused=$true}
 Require $refused 'Re-register overwrote changed external registration'
 & $script -Action Unregister -DllPath $DllPath -StatePath $state -TestRoot $testRoot -Confirm:$false
 Require ((Read-Value "CLSID\$clsid\InprocServer32" '') -eq 'D:\旧版 路径\moonsprite_thumbnail.dll') 'Unregister failed to restore previous legacy DLL'
 Require (((Read-Value '.moonsprite' 'TypeOverlay') -join ',') -eq '1,128,255') 'Binary overlay kind/bytes not restored'
 Require ((Read-Value 'SystemFileAssociations\.moonsprite' 'Unrelated') -eq 'retain me') 'Unregister removed unrelated association data'
 Require ((Read-Value 'MoonSprite.Project' 'PerceivedType') -eq 'external change') 'Unregister overwrote later external value'
 $empty=$base.OpenSubKey("$testRoot\MoonSprite Project");Require ([bool]$empty) 'Unregister deleted a preexisting empty key';$empty.Dispose()
 Require (!(Test-Path -LiteralPath $state) -and @(Get-ChildItem -LiteralPath $output -Filter '*.restored-*.json').Count -eq 1) 'Recovery journal was not retained after restore'
 # Real Windows permissions force a mid-registration failure after earlier values
 # were written. The original DLL/overlay and unrelated data must roll back.
 $denyPath="$testRoot\SystemFileAssociations\.moonsprite"
 $key=$base.OpenSubKey($denyPath,$true);$security=$key.GetAccessControl();$blocked=$key.GetAccessControl()
 $sid=[Security.Principal.WindowsIdentity]::GetCurrent().User
 $rule=[Security.AccessControl.RegistryAccessRule]::new($sid,[Security.AccessControl.RegistryRights]::SetValue,[Security.AccessControl.InheritanceFlags]::None,[Security.AccessControl.PropagationFlags]::None,[Security.AccessControl.AccessControlType]::Deny)
 $blocked.AddAccessRule($rule);$key.SetAccessControl($blocked);$key.Dispose()
 try{
  $refused=$false;try{& $script -Action Register -DllPath $DllPath -StatePath $state -TestRoot $testRoot -Confirm:$false}catch{$refused=$true}
  Require $refused 'Registry permission failure was hidden'
 }finally{
  $key=$base.OpenSubKey($denyPath,[Microsoft.Win32.RegistryKeyPermissionCheck]::ReadWriteSubTree,[Security.AccessControl.RegistryRights]::ChangePermissions)
  try{$key.SetAccessControl($security)}finally{$key.Dispose()}
 }
 Require ((Read-Value "CLSID\$clsid\InprocServer32" '') -eq 'D:\旧版 路径\moonsprite_thumbnail.dll') 'Mid-registration failure did not restore prior DLL'
 Require (((Read-Value '.moonsprite' 'TypeOverlay') -join ',') -eq '1,128,255') 'Mid-registration failure did not restore original overlay'
 Require ((Read-Value 'SystemFileAssociations\.moonsprite' 'Unrelated') -eq 'retain me') 'Failure rollback removed unrelated values'
 & $script -Action Unregister -DllPath $DllPath -StatePath $state -TestRoot $testRoot -Confirm:$false
 Set-Content -LiteralPath (Join-Path $output 'passed.txt') -Value 'Isolated Registry64 Plan/WhatIf/register/idempotence/previous legacy restoration/binary value/external ownership/preexisting empty key/journal retention and real permission failure rollback passed. Actual Software\Classes unchanged.'
 Write-Output "Thumbnail registration checks passed: $output"
}finally{$base.Dispose()}
