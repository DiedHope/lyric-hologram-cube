"""Prepares an update for all cubes.

Run it after copying a new firmware file to docs/firmware. It reads the version from config.h and the board
from boards.h, then writes docs/firmware/version.json and docs/manifest.json. Upload both together with the
firmware file. Every cube then offers the new version within a day.
"""
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SKETCH = ROOT / 'firmware' / 'LyricHologramCube'
FOLDER = ROOT / 'docs' / 'firmware'
FILE = 'lyric-cube.bin'

version = re.search(r'FIRMWARE_VERSION "(\d+\.\d+\.\d+)"', (SKETCH / 'config.h').read_text(encoding='utf-8'))[1]
board = re.search(r'#define BOARD_ID\s+"([^"]+)"', (SKETCH / 'boards.h').read_text(encoding='utf-8'))[1]
data = (FOLDER / FILE).read_bytes()

if (SKETCH / 'secrets.h').exists():
    raise SystemExit('Stop: remove secrets.h and build again. The firmware file may contain your login data.')
if data[:1] != b'\xe9' or version.encode() not in data or board.encode() not in data:
    raise SystemExit(f'Stop: {FILE} is not the firmware {version} for {board}. Build it again and copy it here.')

listing = FOLDER / 'version.json'
old = json.loads(listing.read_text(encoding='utf-8')) if listing.exists() else {}
boards = old.get('boards', {}) if old.get('version') == version else {}
boards[board] = {'file': FILE, 'size': len(data), 'md5': hashlib.md5(data).hexdigest()}
listing.write_text(json.dumps({'version': version, 'boards': boards}, indent=2) + '\n', encoding='utf-8')

manifest = ROOT / 'docs' / 'manifest.json'
page = json.loads(manifest.read_text(encoding='utf-8'))
page['version'] = version
manifest.write_text(json.dumps(page, indent=2) + '\n', encoding='utf-8')
print(f'Ready: version {version} for {board}, {len(data)} bytes')
