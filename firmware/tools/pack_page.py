"""Packs web/index.html and ../list.txt into the firmware. Runs by itself on every build."""
import gzip, pathlib, re
try:
    Import('env'); root = pathlib.Path(env['PROJECT_DIR'])
    env.Append(CCFLAGS=['-fmacro-prefix-map=' + pathlib.Path.home().as_posix() + '=~'])   # keep your user name out of the finished file
    def fits(source, target, env):                       # behind the launcher come the saved settings: a file that is too big would overwrite them
        size = pathlib.Path(str(target[0])).stat().st_size; print('room left:', 0x18C000 - size, 'bytes')
        if size > 0x18C000 - 1024: pathlib.Path(str(target[0])).unlink(); raise SystemExit('error: the program is too big')
    env.AddPostAction('$BUILD_DIR/${PROGNAME}.bin', fits)
except NameError: root = pathlib.Path(__file__).resolve().parent.parent
art = re.search(r'DOLPHIN_BIG\[\] = \{(.*?)\};', (root / 'src/dolphin_art.h').read_text(), re.S)[1]
art = '\n'.join(re.sub(r'\\(.)', r'\1', l) for l in re.findall(r'"((?:[^"\\]|\\.)*)"', art))
html = (root / 'web/index.html').read_text(encoding='utf8').replace('{{DOLPHIN}}', art.replace('&', '&amp;').replace('<', '&lt;'))
z = gzip.compress(html.encode(), 9, mtime=0)
text = '// Made by tools/pack_page.py from web/index.html\n#pragma once\n#include <stdint.h>\nstatic const uint8_t PAGE[] = {' + ','.join(map(str, z)) + '};\n'
out = root / 'src/page_data.h'
if not out.exists() or out.read_text() != text: out.write_text(text)
print('web page:', len(z), 'bytes')

picks = [l.strip() for l in (root.parent / 'list.txt').read_text(encoding='ascii').splitlines() if l.strip() and l[0] != '#']
text = '// Made by tools/pack_page.py from list.txt: the picks for when there is no internet\n#pragma once\nstatic const char PICKS[] = R"LIST(' + '\n'.join(picks) + '\n)LIST";\n'
out = root / 'src/list_data.h'
if not out.exists() or out.read_text() != text: out.write_text(text)
print('picks:', len(picks))
