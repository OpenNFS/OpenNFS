"""Validate both menu themes and responsive geometry without OpenGL/game assets.
Run: python test/ui/check_layouts.py
"""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MENU = ROOT / 'resources/ui/menu'
resources = json.loads((MENU / 'resources.json').read_text())['resources']
resource_names = {r['name'] for r in resources}
assert len(resource_names) == len(resources), 'Duplicate resource names'
resource_names.add('none')  # Built-in texture-free control resource.
fonts = {f['name'] for f in json.loads((ROOT / 'resources/ui/fonts/fonts.json').read_text())['fonts']}
state_sources = '\n'.join(p.read_text() for p in (ROOT / 'src/GameState').glob('*State.cpp'))
resolutions = [(1024, 768), (1280, 720), (1920, 1080), (2560, 1080), (3440, 1440)]
count = 0
for path in (MENU / 'layout').rglob('*.json'):
    document = json.loads(path.read_text())
    if 'extends' not in document:
        continue
    theme = json.loads((path.parent / document['extends']).read_text())
    merged = {entry['id']: entry.copy() for entry in theme['elements']}
    for entry in document['elements']:
        merged[entry['id']] = merged.get(entry['id'], {}) | entry
    ids, orders = set(), set()
    for raw in merged.values():
        element = theme['styles'].get(raw.get('style'), {}) | raw
        if 'style' in raw:
            assert raw['style'] in theme['styles'], (path, raw['style'])
        id = element.get('id')
        assert id and id not in ids, (path, 'missing or duplicate id', id)
        ids.add(id)
        for key in ['resource', 'hoverResource', 'entryResource']:
            if key in element:
                assert element[key] in resource_names, (path, id, key)
        if 'font' in element:
            assert element['font'] in fonts, (path, id, 'font')
        if 'onClick' in element:
            assert '"' + element['onClick'] + '"' in state_sources, (path, id, 'callback')
        if element['type'] in ('button', 'dropdown'):
            order = element['tabOrder']
            assert order >= 0 and order not in orders, (path, id, 'tabOrder')
            orders.add(order)
        for screen_w, screen_h in resolutions:
            canvas = theme['canvas']
            w, h = canvas['width'], canvas['height']
            if canvas.get('mode') == 'expand':
                scale = min(screen_w / canvas['minWidth'], screen_h / h)
                w, h = screen_w / scale, screen_h / scale
            anchor = element.get('anchor', {})
            x = element['position']['x'] + anchor.get('x', 0) * w
            y = element['position']['y'] + anchor.get('y', 0) * h
            width = w - x - element['right'] if 'right' in element else element.get('width', 0)
            height = h - y - element['top'] if 'top' in element else element.get('height', 0)
            assert 0 <= x <= w and 0 <= y <= h, (path, id, screen_w, 'position')
            assert 0 <= width <= w - x + .001, (path, id, screen_w, 'width')
            assert 0 <= height <= h - y + .001, (path, id, screen_w, 'height')
            if id == 'showroomViewport':
                assert width >= 390 and height >= 250, (path, 'showroom too small')
    count += 1
for game in json.loads((MENU / 'tracks.json').read_text()).values():
    for track in game.values():
        assert track['preview'] in resource_names
assert count == 14
print(f'Validated {count} menu screens at {len(resolutions)} aspect/resolution combinations')
