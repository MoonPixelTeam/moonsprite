# Shared exact-value ownership/rollback originally used by thumbnail registration.
# Callers own their explicit registry value tables and resource/identity paths.
function Invoke-NativeWindowsRegistration {
 [CmdletBinding(SupportsShouldProcess=$true)]
 param([ValidateSet('Plan','Register','Unregister')][string]$Action,[object[]]$Rows,[string]$IdentityPath,[string[]]$RequiredFiles,[string]$StatePath,[string]$TestRoot,[string]$Label)
 $ErrorActionPreference='Stop'
 $root='Software\Classes'
 if($TestRoot){if($TestRoot -notmatch '^Software\\MoonSprite[.]Native[.](Thumbnail|FileAssociation)[.]Tests\\[0-9a-fA-F-]{36}$'){throw 'Invalid isolated native registration root'};$root=$TestRoot;if(!$StatePath){throw 'Isolated registration requires StatePath'}}
 $StatePath=[IO.Path]::GetFullPath($StatePath)
if($Action -eq 'Plan'){$rows | Select-Object @{n='Root';e={$root}},Key,Name,Value,Kind,Remove;return}
if(!$PSCmdlet.ShouldProcess("HKCU:\$root", "$Action $Label; journal $StatePath")){return}
$base=[Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::CurrentUser,[Microsoft.Win32.RegistryView]::Registry64)
function Read-Record($row){
 $key=$base.OpenSubKey("$root\$($row.Key)")
 try{if(!$key){return [pscustomobject]@{KeyExists=$false;Exists=$false;Kind='String';Value=$null}}
 $exists=$key.GetValueNames() -contains $row.Name
 if($exists){return [pscustomobject]@{KeyExists=$true;Exists=$true;Kind=$key.GetValueKind($row.Name).ToString();Value=$key.GetValue($row.Name,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)}}
 return [pscustomobject]@{KeyExists=$true;Exists=$false;Kind='String';Value=$null}
 }finally{if($key){$key.Dispose()}}
}
function Set-Record($row,$value){
 $key=$base.OpenSubKey("$root\$($row.Key)",$true)
 try{if(!$value.Exists){if($key){$key.DeleteValue($row.Name,$false)};return}
 if(!$key){$key=$base.CreateSubKey("$root\$($row.Key)")}
 $data=$value.Value
 switch($value.Kind){'Binary'{$data=[byte[]]$data};'MultiString'{$data=[string[]]$data};'DWord'{$data=[int]$data};'QWord'{$data=[long]$data};default{$data=[string]$data}}
 $kind=[Microsoft.Win32.RegistryValueKind]([Enum]::Parse([Microsoft.Win32.RegistryValueKind],$value.Kind))
 $key.SetValue($row.Name,$data,$kind)
 }finally{if($key){$key.Dispose()}}
}
function Matches-Desired($row,$value){if($row.Remove){return !$value.Exists};if(!$value.Exists -or $value.Kind -ne $row.Kind){return $false};return $value.Value -ceq $row.Value}
function Same-Snapshot($a,$b){
 if($a.Exists -ne $b.Exists){return $false};if(!$a.Exists){return $true};if($a.Kind -ne $b.Kind){return $false}
 return (ConvertTo-Json -InputObject $a.Value -Compress) -ceq (ConvertTo-Json -InputObject $b.Value -Compress)
}
function Validate-Journal($journal){
 if($journal.Version -ne 1 -or $journal.Root -ne $root -or $journal.Records.Count -ne $rows.Count){throw 'Thumbnail journal schema/root differs'}
 $names=@{};foreach($row in $rows){$names[$row.Key+'|'+$row.Name]=$true}
 foreach($record in $journal.Records){$name=$record.Desired.Key+'|'+$record.Desired.Name;if(!$names.ContainsKey($name)){throw 'Thumbnail journal contains an unowned value'};$names.Remove($name)}
 if($names.Count){throw 'Thumbnail journal contains duplicate/missing records'}
 $allowed=@{};foreach($row in $rows){$path=$row.Key;while($path){$allowed[$path]=$true;$i=$path.LastIndexOf('\');if($i -lt 0){break};$path=$path.Substring(0,$i)}}
 foreach($path in $journal.CreatedKeys){if(!$allowed.ContainsKey([string]$path)){throw 'Thumbnail journal contains an unowned registry key'}}
}
function Restore-Journal($journal){
 Validate-Journal $journal
 foreach($record in @($journal.Records)[($journal.Records.Count-1)..0]){
  $current=Read-Record $record.Desired
  # A later change by another program remains untouched, including a new overlay.
  if(!(Same-Snapshot $current $record.Original) -and (Matches-Desired $record.Desired $current)){Set-Record $record.Desired $record.Original}
 }
 # Only keys created here and now completely empty can be removed; never recurse.
 $created=@{};foreach($path in $journal.CreatedKeys){$created[$path]=$true}
 foreach($path in @($created.Keys | Sort-Object Length -Descending)){
  $key=$base.OpenSubKey("$root\$path");$empty=$false
  if($key){try{$empty=$key.ValueCount -eq 0 -and $key.SubKeyCount -eq 0}finally{$key.Dispose()}}
  if($empty){$base.DeleteSubKey("$root\$path",$false)}
 }
}
function Notify-Shell(){
 if($TestRoot){return}
 if(-not ('MoonSpriteNative.ShellNotify' -as [type])){Add-Type -Namespace MoonSpriteNative -Name ShellNotify -MemberDefinition '[System.Runtime.InteropServices.DllImport("shell32.dll")] public static extern void SHChangeNotify(uint eventId, uint flags, System.IntPtr item1, System.IntPtr item2);'}
 [MoonSpriteNative.ShellNotify]::SHChangeNotify(0x08000000,0,[IntPtr]::Zero,[IntPtr]::Zero)
}
try{
 if($Action -eq 'Unregister'){
  if(!(Test-Path -LiteralPath $StatePath)){throw 'No native ownership journal; existing registrations were preserved'}
  $journal=[IO.File]::ReadAllText($StatePath) | ConvertFrom-Json
  Restore-Journal $journal
  Move-Item -LiteralPath $StatePath -Destination ($StatePath+'.restored-'+[guid]::NewGuid().ToString()+'.json')
  Notify-Shell;Write-Output 'Native Windows registration restored; later external values preserved.';return
 }
 foreach($file in $RequiredFiles){if(!(Test-Path -LiteralPath $file -PathType Leaf)){throw ('Missing native registration resource: '+$file)}}
 $journal=$null
 if(Test-Path -LiteralPath $StatePath){
  $journal=[IO.File]::ReadAllText($StatePath) | ConvertFrom-Json;Validate-Journal $journal
  foreach($record in $journal.Records){if(!(Matches-Desired $record.Desired (Read-Record $record.Desired))){throw 'Registration changed outside native ownership; unregister/review before replacing it'}}
  if($journal.DllPath -ne $IdentityPath){throw 'Unregister the prior native location before registering a different executable/provider'}
 }else{
  $records=@(foreach($row in $rows){[pscustomobject]@{Desired=$row;Original=(Read-Record $row)}})
  $created=@{};foreach($row in $rows){$path=$row.Key;while($path){$key=$base.OpenSubKey("$root\$path");if($key){$key.Dispose()}else{$created[$path]=$true};$i=$path.LastIndexOf('\');if($i -lt 0){break};$path=$path.Substring(0,$i)}}
  $journal=[pscustomobject]@{Version=1;Root=$root;DllPath=$IdentityPath;Records=$records;CreatedKeys=@($created.Keys)}
  $directory=Split-Path $StatePath -Parent;New-Item -ItemType Directory -Path $directory -Force | Out-Null
  # CreateNew preserves an existing recovery journal from another process.
  $stream=[IO.File]::Open($StatePath,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
  try{$bytes=[Text.Encoding]::UTF8.GetBytes(($journal | ConvertTo-Json -Depth 12));$stream.Write($bytes,0,$bytes.Length);$stream.Flush($true)}finally{$stream.Dispose()}
 }
 try{foreach($record in $journal.Records){$row=$record.Desired;Set-Record $row ([pscustomobject]@{Exists=(!$row.Remove);Kind=$row.Kind;Value=$row.Value})}}
 catch{Restore-Journal $journal;throw}
 Notify-Shell;Write-Output "Native Windows registration complete: $IdentityPath"
}finally{$base.Dispose()}

}
