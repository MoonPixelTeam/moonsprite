"""Build the user-requested Moonpx extension using the existing .msext ZIP format."""
from pathlib import Path
import argparse
import json
import zipfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--output', type=Path, default=root / 'build' / 'moonpx-community.msext')
args = parser.parse_args()
source = root / 'assets' / 'extensions' / 'moonpx-community'
manifest = json.loads((source / 'manifest.json').read_text(encoding='utf-8'))
assert manifest['id'] == 'community.moonpx.daily'
args.output.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(args.output, 'w', zipfile.ZIP_DEFLATED) as archive:
    for name in ('manifest.json', 'runtime.html', 'window.html', 'account.html'):
        archive.write(source / name, name)
print(args.output)
