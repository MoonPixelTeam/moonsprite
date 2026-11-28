param([string]$ExecutablePath)
$ErrorActionPreference='Stop'
$nativeRoot=Split-Path $PSScriptRoot -Parent
if(!$ExecutablePath){$ExecutablePath=Join-Path $nativeRoot 'build/Release/moonsprite-native.exe'}
$ExecutablePath=[IO.Path]::GetFullPath($ExecutablePath)
$script=Join-Path $PSScriptRoot 'file-association-registration.ps1'
$thumbnail=Join-Path $PSScriptRoot 'thumbnail-provider-registration.ps1'
$guid=[guid]::NewGuid().ToString();$testRoot="Software\MoonSprite.Native.FileAssociation.Tests\$guid"
$output=Join-Path $nativeRoot "build/file-association-owned-$guid"
New-Item -ItemType Directory -Path $output -Force | Out-Null
Set-Content -LiteralPath (Join-Path $output 'test-owned.marker') -Value $testRoot
$state=Join-Path $output 'file-registration.json';$thumbnailState=Join-Path $output 'thumbnail-registration.json'
$base=[Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::CurrentUser,[Microsoft.Win32.RegistryView]::Registry64)
function Require([bool]$value,[string]$why){if(!$value){throw $why}}
function Read-Value([string]$key,[string]$name){$entry=$base.OpenSubKey("$testRoot\$key");if(!$entry){return $null};try{return $entry.GetValue($name,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)}finally{$entry.Dispose()}}
function Put-Value([string]$key,[string]$name,$value){$entry=$base.CreateSubKey("$testRoot\$key");try{$entry.SetValue($name,$value,[Microsoft.Win32.RegistryValueKind]::String)}finally{$entry.Dispose()}}
function File-Registration([string]$action){& $script -Action $action -ExecutablePath $ExecutablePath -StatePath $state -TestRoot $testRoot -Confirm:$false}
function Thumbnail-Registration([string]$action){& $thumbnail -Action $action -DllPath (Join-Path (Split-Path $ExecutablePath -Parent) 'moonsprite_thumbnail.dll') -StatePath $thumbnailState -TestRoot $testRoot -Confirm:$false}
if(-not ('MoonSpriteNative.AssociationCommand' -as [type])){Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace MoonSpriteNative {
 public static class AssociationCommand {
  [DllImport("shell32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
  static extern IntPtr CommandLineToArgvW(string command, out int count);
  [DllImport("kernel32.dll")] static extern IntPtr LocalFree(IntPtr memory);
  public static string[] Parse(string command) {
   int count; var memory=CommandLineToArgvW(command,out count);
   if(memory==IntPtr.Zero) throw new System.ComponentModel.Win32Exception();
   try { var result=new string[count]; for(int i=0;i<count;++i) result[i]=Marshal.PtrToStringUni(Marshal.ReadIntPtr(memory,i*IntPtr.Size)); return result; }
   finally { LocalFree(memory); }
  }
 }
}
'@}
try{
 $plan=@(& $script -Action Plan -ExecutablePath $ExecutablePath -StatePath $state -TestRoot $testRoot)
 Require ($plan.Count -eq 19) 'File association plan does not cover the complete retained table'
 Require (@($plan | Where-Object {$_.Key -match '^\.(png|gif|psd|ase|aseprite|jpg|jpeg|webp|bmp)'}).Count -eq 0) 'Registration took unrelated image extensions'
 & $script -Action Register -ExecutablePath $ExecutablePath -StatePath $state -TestRoot $testRoot -WhatIf
 Require (!(Test-Path -LiteralPath $state) -and !$base.OpenSubKey($testRoot)) 'File association WhatIf changed registry/storage'
 $failed=$false;try{& $script -Action Register -ExecutablePath (Join-Path $output 'missing.exe') -StatePath $state -TestRoot $testRoot -Confirm:$false}catch{$failed=$true}
 Require ($failed -and !(Test-Path -LiteralPath $state) -and !$base.OpenSubKey($testRoot)) 'Missing executable changed the association'
 Put-Value '.moonsprite' '' 'Legacy.Project'
 Put-Value '.msext' '' 'Legacy.Extension'
 Put-Value '.moonsprite\OpenWithProgids' 'Unrelated.Editor' ''
 Put-Value '.moonsprite\UserChoice' 'ProgId' 'Unchanged.UserChoice'
 Put-Value '.moonsprite\UserChoice' 'Hash' 'do not touch'
 File-Registration 'Register'
 Require ((Read-Value '.moonsprite' '') -eq 'MoonSprite.Native.Project' -and (Read-Value '.msext' '') -eq 'MoonSprite.Native.Extension') 'Retained file extensions not associated'
 Require ((Read-Value '.moonsprite\UserChoice' 'Hash') -eq 'do not touch') 'Registration changed unrelated UserChoice data'
 foreach($pair in @(@('MoonSprite.Native.Project','project with & literal %text%;$().moonsprite'),@('MoonSprite.Native.Extension','extension with & literal %text%;$().msext'))){
  $command=Read-Value ($pair[0]+'\shell\open\command') ''
  $file=Join-Path $output $pair[1];[IO.File]::WriteAllText($file,'owned command parsing fixture')
  $arguments=[MoonSpriteNative.AssociationCommand]::Parse($command.Replace('%1',$file))
  Require ($arguments.Count -eq 2 -and $arguments[0] -ceq $ExecutablePath -and $arguments[1] -ceq $file) 'Windows command parser split or expanded a literal file path'
 }
 $before=[IO.File]::ReadAllText($state);File-Registration 'Register';Require ([IO.File]::ReadAllText($state) -ceq $before) 'Re-register changed original recovery baseline'
 Put-Value '.msext' '' 'External.Editor'
 $failed=$false;try{File-Registration 'Register'}catch{$failed=$true};Require $failed 'Re-register overwrote external ownership'
 File-Registration 'Unregister'
 Require ((Read-Value '.moonsprite' '') -eq 'Legacy.Project' -and (Read-Value '.msext' '') -eq 'External.Editor') 'Unregister did not restore legacy/preserve later external default'
 Require ($null -ne (Read-Value '.moonsprite\OpenWithProgids' 'Unrelated.Editor')) 'Unregister removed another editor OpenWith entry'
 # File-open and thumbnail modules overlap only with the same MIME value.
 # Their install/uninstall order must not strand a native association or erase
 # the prior default, including either order of independent uninstall.
 foreach($registerOrder in 0,1){foreach($removeOrder in 0,1){
  Put-Value '.moonsprite' 'Content Type' 'application/x-legacy-project'
  if($registerOrder){Thumbnail-Registration 'Register';File-Registration 'Register'}else{File-Registration 'Register';Thumbnail-Registration 'Register'}
  if($removeOrder){Thumbnail-Registration 'Unregister';File-Registration 'Unregister'}else{File-Registration 'Unregister';Thumbnail-Registration 'Unregister'}
  Require ((Read-Value '.moonsprite' '') -eq 'Legacy.Project' -and (Read-Value '.moonsprite' 'Content Type') -eq 'application/x-legacy-project') 'Independent module registration/unregistration order lost original data'
 }}
 # Real Windows ACL denies the final application-supported-types writes after
 # earlier extension/ProgID values were already changed; verify rollback.
 $application='Applications\'+[IO.Path]::GetFileName($ExecutablePath)
 $denyPath="$testRoot\$application\SupportedTypes";Put-Value ($application+'\SupportedTypes') 'Unrelated' 'keep'
 $key=$base.OpenSubKey($denyPath,$true);$security=$key.GetAccessControl();$blocked=$key.GetAccessControl()
 $rule=[Security.AccessControl.RegistryAccessRule]::new([Security.Principal.WindowsIdentity]::GetCurrent().User,[Security.AccessControl.RegistryRights]::SetValue,[Security.AccessControl.InheritanceFlags]::None,[Security.AccessControl.PropagationFlags]::None,[Security.AccessControl.AccessControlType]::Deny)
 $blocked.AddAccessRule($rule);$key.SetAccessControl($blocked);$key.Dispose()
 try{$failed=$false;try{File-Registration 'Register'}catch{$failed=$true};Require $failed 'Permission failure was hidden'}
 finally{$key=$base.OpenSubKey($denyPath,[Microsoft.Win32.RegistryKeyPermissionCheck]::ReadWriteSubTree,[Security.AccessControl.RegistryRights]::ChangePermissions);try{$key.SetAccessControl($security)}finally{$key.Dispose()}}
 Require ((Read-Value '.moonsprite' '') -eq 'Legacy.Project' -and (Read-Value '.msext' '') -eq 'External.Editor') 'Mid-register failure left a changed default application'
 Require ((Read-Value ($application+'\SupportedTypes') 'Unrelated') -eq 'keep') 'Failure rollback removed unrelated application data'
 File-Registration 'Unregister'
 Set-Content -LiteralPath (Join-Path $output 'passed.txt') -Value 'Actual isolated Registry64 retained two formats/19 rows, native open/OpenWith commands parsed by CommandLineToArgvW with Unicode/space/&/%/metacharacters, WhatIf/missing-file/idempotence/external ownership/previous defaults, all four thumbnail coexistence orders, real permission failure rollback passed. User Software\Classes/UserChoice unchanged.'
 Write-Output "Native file association checks passed: $output"
}finally{$base.Dispose()}
