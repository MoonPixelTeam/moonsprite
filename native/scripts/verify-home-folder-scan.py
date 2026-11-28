"""Compare actual legacy Rust scanner with native folder scanner; owned files only."""
from pathlib import Path
import argparse, json, os, subprocess, time

repo = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument('--native', required=True)
args = parser.parse_args()
base = repo / 'native/build/test-tmp' / ('folder-scan-owned-' + str(time.time_ns()))
base.mkdir(parents=True)
(base / 'test-owned.marker').write_text('Created only for folder scan comparison', encoding='utf-8')
folder = base / '作品 folder'
folder.mkdir()
source = (repo / 'legacy/src-tauri/src/platform_gallery.rs').read_text(encoding='utf-8')
def section(first, last):
    return source[source.index(first):source.index(last, source.index(first))]
rust = 'use std::{fs,path::Path};\n'
rust += 'struct GalleryProject {file_path:String,file_name:String,modified_at:u64}\n'
rust += section('const HOME_FOLDER_FILE_EXTENSIONS:', '\n\n') + '\n'
rust += section('fn path_has_extension(', '#[tauri::command]\npub(crate) fn list_gallery_projects')
rust += r'''fn main(){let path=std::env::args().nth(1).unwrap();match list_projects_in_directory(Path::new(&path),HOME_FOLDER_FILE_EXTENSIONS,true,"文件夹"){Ok(rows)=>for row in rows{println!("{}\t{}\t{}",row.file_name,row.modified_at,row.file_path)},Err(error)=>{eprintln!("{}",error);std::process::exit(2)}}}
'''
oracle = base / 'legacy-folder-oracle.rs'
oracle.write_text(rust, encoding='utf-8')
exe = base / 'legacy-folder-oracle.exe'
subprocess.run(['rustc', str(oracle), '-o', str(exe)], check=True)
formats = ['moonsprite','ase','aseprite','psd','png','jpg','jpeg','webp','bmp','gif']
names = []
for i, extension in enumerate(formats):
    names += [f'item-{i}.{extension}', f'UPPER-{i}.{extension.upper()}']
names += ['中.png', '𠀀.png', 'é.png', 'a.png', 'Z.png']
for name in names:
    file = folder / name
    file.write_bytes(b'owned opaque payload; directory scans must not decode')
    os.utime(file, ns=(1700000000000000000,1700000000000000000))
for name in ['ignored.svg','ignored.ico','ignored.lua','old.moonsprite.bak','.png','no-extension']:
    (folder / name).write_bytes(b'ignored')
(folder / 'nested.png').mkdir()
(folder / 'nested.png/child.png').write_bytes(b'not recursive')
# Distinct timestamp ranks before the full equal-time Unicode/name comparison.
newest = folder / 'newest.gif'
newest.write_bytes(b'newest')
os.utime(newest, ns=(1700000001000000000,1700000001000000000))
def run(command):
    return subprocess.run(command, capture_output=True)
legacy = run([str(exe),str(folder)])
native = run([str(Path(args.native).resolve()),'--list',str(folder)])
assert legacy.returncode == native.returncode == 0, (legacy.stderr,native.stderr)
legacyRows=legacy.stdout.decode('utf-8').splitlines()
nativeRows=native.stdout.decode('utf-8').splitlines()
assert legacyRows == nativeRows, 'Actual legacy/native folder listing mismatch'
assert len(nativeRows) == len(names)+1
assert nativeRows[0].startswith('newest.gif\t')
errors=[]
for path in [base/'missing',folder/'a.png']:
    old=run([str(exe),str(path)])
    new=run([str(Path(args.native).resolve()),'--list',str(path)])
    assert old.returncode != 0 and new.returncode != 0, 'Invalid directory accepted'
    errors.append({'path':str(path),'legacyExit':old.returncode,'nativeExit':new.returncode})
report={'rows':len(names)+1,'formats':formats,'identicalRowsAndOrder':True,'errorCases':errors,'userDirectoriesAccessed':False,'desktopLaunched':False,'fixtureRoot':str(base)}
(base/'result.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps(report,ensure_ascii=True))
