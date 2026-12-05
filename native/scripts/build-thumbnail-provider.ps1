param([ValidateSet('Build','Test')][string]$Action='Build',[switch]$Offline)
$ErrorActionPreference='Stop'
$nativeRoot=Split-Path $PSScriptRoot -Parent
$legacyRoot=Join-Path $nativeRoot '../legacy'
$stagedRoot=Join-Path $nativeRoot 'build/thumbnail-provider/source'
$crateRoot=Join-Path $stagedRoot 'thumbnail-provider'
# Reuse the exact original COM implementation, lockfile and application icon.
# Only stage build inputs under native; never write legacy's source/target tree.
$inputs=@{
 'src-tauri/thumbnail-provider/Cargo.toml'='thumbnail-provider/Cargo.toml'
 'src-tauri/thumbnail-provider/Cargo.lock'='thumbnail-provider/Cargo.lock'
 'src-tauri/thumbnail-provider/src/lib.rs'='thumbnail-provider/src/lib.rs'
 'src-tauri/icons/128x128.png'='icons/128x128.png'
}
function File-Hash([string]$path){$stream=[IO.File]::OpenRead($path);$hash=[Security.Cryptography.SHA256]::Create();try{return [BitConverter]::ToString($hash.ComputeHash($stream))}finally{$hash.Dispose();$stream.Dispose()}}
foreach($entry in $inputs.GetEnumerator()){
 $from=Join-Path $legacyRoot $entry.Key;$to=Join-Path $stagedRoot $entry.Value
 New-Item -ItemType Directory -Path (Split-Path $to -Parent) -Force | Out-Null
 if(!(Test-Path -LiteralPath $to) -or (File-Hash $from) -ne (File-Hash $to)){Copy-Item -LiteralPath $from -Destination $to -Force}
}
$env:CARGO_TARGET_DIR=Join-Path $nativeRoot 'build/thumbnail-provider/target'
$temporaryRoot=Join-Path $nativeRoot 'build/thumbnail-provider/temp'
New-Item -ItemType Directory -Path $temporaryRoot -Force | Out-Null
$env:TEMP=$temporaryRoot;$env:TMP=$temporaryRoot
$env:RUSTFLAGS='-C target-feature=+crt-static'
$arguments=@('--config',(Join-Path $legacyRoot '.cargo/config.toml'))
if($Action -eq 'Test'){$arguments+='test'}else{$arguments+='build'}
$arguments+=@('--manifest-path',(Join-Path $crateRoot 'Cargo.toml'),'--release','--locked','--lib')
if($Offline){$arguments+='--offline'}
& cargo @arguments
if($LASTEXITCODE -ne 0){exit $LASTEXITCODE}
if($Action -eq 'Build'){
 $release=Join-Path $nativeRoot 'build/Release';New-Item -ItemType Directory -Path $release -Force | Out-Null
 Copy-Item -LiteralPath (Join-Path $env:CARGO_TARGET_DIR 'release/moonsprite_thumbnail.dll') -Destination (Join-Path $release 'moonsprite_thumbnail.dll') -Force
 Copy-Item -LiteralPath (Join-Path $legacyRoot 'src-tauri/resources/moonsprite-file.ico') -Destination (Join-Path $release 'moonsprite-file.ico') -Force
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'thumbnail-provider-registration.ps1') -Destination (Join-Path $release 'thumbnail-provider-registration.ps1') -Force
 Copy-Item -LiteralPath (Join-Path $legacyRoot 'src-tauri/icons/icon.ico') -Destination (Join-Path $release 'moonsprite-app.ico') -Force
 foreach($name in @('windows-registration.ps1','file-association-registration.ps1')){Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination (Join-Path $release $name) -Force}
}
exit 0
