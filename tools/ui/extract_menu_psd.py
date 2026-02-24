"""Export the modern menu artwork from the supplied layered mockup.
Usage: python tools/ui/extract_menu_psd.py path/to/openNFS_menu.psd
Requires: pip install 'psd-tools[composite]'
Existing hand-extracted pillButton.png and logo.png are retained.
"""
import argparse
from pathlib import Path
from psd_tools import PSDImage

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('psd', type=Path)
args = parser.parse_args()
psd = PSDImage.open(args.psd)
layers = list(psd.descendants())
output = Path(__file__).resolve().parents[2] / 'resources/ui/menu/images/modern'
output.mkdir(parents=True, exist_ok=True)
exports = {'NFS3_Oakville_Sign': 'road.png', 'Menu Stripe': 'divider.png',
           'Right Shape copy': 'goldArc.png', 'Left Shape ': 'leftPanel.png',
           'Race Button': 'raceButton.png'}
for name, filename in exports.items():
    matches = [layer for layer in layers if layer.name == name]
    if len(matches) != 1:
        raise ValueError(f'Expected exactly one layer named {name!r}')
    layer = matches[0]
    # Preserve artwork and effects; labels remain live text in OpenNFS.
    image = layer.composite(force=True, layer_filter=lambda item: item.kind != 'type')
    image.save(output / filename)
    print(f'{name}: {image.size} -> {filename}')
