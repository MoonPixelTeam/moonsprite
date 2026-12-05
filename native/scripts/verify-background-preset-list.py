"""Compare background preset listing against unchanged legacy Rust helpers; owned data only."""
from pathlib import Path
import argparse, json, re, subprocess, time
repo=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser();parser.add_argument('--native',required=True);args=parser.parse_args()
base=repo/'native/build/test-tmp'/('background-list-owned-'+str(time.time_ns()));base.mkdir(parents=True)
folder=base/'预设';folder.mkdir()
source=(repo/'legacy/src-tauri/src/platform_background_presets.rs').read_text(encoding='utf-8')
def function(name):
    start=source.index('fn '+name+'(');begin=source.index('{',start);depth=1;end=begin+1
    while depth:
        depth += (source[end]=='{')-(source[end]=='}');end+=1
    return source[start:end]
names=re.findall(r'"([^"]+\.png)"',source[source.index('const BUILTIN_PRESETS:'):source.index('#[derive')])
rust='use std::{fs,path::Path};\n'
rust+='const PRESET_EXTENSIONS:&[&str]=&["png","jpg","jpeg","webp","bmp","gif"];\n'
rust+='const BUILTIN_PRESETS:&[(&str,&[u8])]=&['+','.join('("'+n+'",b"")' for n in names)+'];\n'
rust+='struct StoredBackgroundPreset{id:String,name:String,file_path:String,built_in:bool}\nstruct BackgroundPresetListing{directory_path:String,presets:Vec<StoredBackgroundPreset>}\n'
for name in ['is_preset_file','readable_name','stored_background_preset','built_in_order']:
    rust+=function(name)+'\n'
rust+=function('list_background_presets').replace('let directory = preset_dir()?;','let directory = std::path::PathBuf::from(std::env::args().nth(1).unwrap());')+'\n'
rust+='fn main(){match list_background_presets(){Ok(list)=>for row in list.presets{println!("{}\\t{}\\t{}",row.id,row.name,row.built_in)},Err(e)=>{eprintln!("{}",e);std::process::exit(2)}}}\n'
# Python source must pass actual Rust escapes, not double-escaped output.
rust=rust.replace('\\t','\t')
path=base/'oracle.rs';path.write_text(rust,encoding='utf-8');exe=base/'oracle.exe'
subprocess.run(['rustc',str(path),'-o',str(exe)],check=True,capture_output=True)
fixtures=[f'item-{i}.{ext}' for i,ext in enumerate( ['png','jpg','jpeg','webp','bmp','gif','PNG','JPG','JPEG','WEBP','BMP','GIF'])]
fixtures+=['ΟΣ1.png','οσ2.png','ος3.png','İ1.png','i2.png','i̇3.png','  a__b--c.png','中.png','𠀀.png','GRID-2.PNG']
for name in fixtures:(folder/name).write_bytes(b'listing must not decode')
for name in ['ignored.svg','ignored.ico','no-extension']:(folder/name).write_bytes(b'ignored')
(folder/'nested.png').mkdir()
with (folder/'oversize.png').open('wb') as f:f.truncate(32*1024*1024+1)
native=subprocess.run([str(Path(args.native).resolve()),'--list',str(folder)],capture_output=True)
legacy=subprocess.run([str(exe),str(folder)],capture_output=True)
assert native.returncode==legacy.returncode==0,(native.stderr,legacy.stderr)
assert native.stdout.decode('utf-8').splitlines()==legacy.stdout.decode('utf-8').splitlines(),(native.stdout.decode('utf-8'),legacy.stdout.decode('utf-8'))
assert len(native.stdout.decode('utf-8').splitlines())==len(fixtures)+5
report={'identicalRowsAndOrder':True,'rows':len(fixtures)+5,'formats':6,'unicodeContextualCase':True,'oversizeIgnored':True,'desktopLaunched':False,'fixtureRoot':str(base)}
(base/'result.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8');print(json.dumps(report))
