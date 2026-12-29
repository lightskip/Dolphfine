"""Checks the web page. Open it on the Cardputer first (Setup > Web page), then:
python web_test.py 192.168.1.120 1234        (address and code from the screen)
Works in its own folder "zz web test" on the SD card and deletes it again."""
import sys, time, os, json, socket, urllib.request as u, urllib.error
from urllib.parse import quote
IP, CODE = sys.argv[1], sys.argv[2]

def call(method, path, data=None, code=CODE):
    r = u.Request('http://' + IP + path, data=data, method=method, headers={'X-Code': code} if code else {})
    try:
        with u.urlopen(r, timeout=30) as a: return a.status, a.read()
    except urllib.error.HTTPError as e: return e.code, e.read()
    except Exception as e: return type(e).__name__, b''
def check(name, ok, extra=''): print('PASS' if ok else 'FAIL', name, extra, flush=True)
def items(folder): return json.loads(call('GET', f'/list?dir={quote(folder)}&now={int(time.time())}')[1])
def names(folder): return [i['n'] for i in items(folder)]
def put(path, data): return call('PUT', '/file?path=' + quote(path), data)[0]
def get(path): return call('GET', '/file?path=' + quote(path))[1]
def do(what, path, to=''): return call('POST', f'/do?what={what}&path={quote(path)}&to={quote(to)}')[0]

check('page opens', call('GET', '/', code=None)[0] == 200)
check('no code refused', call('GET', '/list?dir=/', code=None)[0] == 403)
check('wrong code refused', call('GET', '/list?dir=/', code='0000' if CODE != '0000' else '1111')[0] == 403)
before = names('/'); T = '/zz web test'
if T[1:] in before: sys.exit('"zz web test" is already on the card, look at it and delete it first')
check('new folder', do('folder', T) == 200)
data = os.urandom(1_500_000); f = T + '/a b & c.dat'; t = time.time()
check('upload 1.5 MB', put(f, data) == 200, '%.0f KB/s' % (1500 / (time.time() - t))); t = time.time()
check('download is identical', get(f) == data, '%.0f KB/s' % (1500 / (time.time() - t)))
check('rename', do('rename', f, T + '/x.dat') == 200); f = T + '/x.dat'
check('rename onto taken name refused', do('rename', f, '/Dolphfine') == 409)
check('path tricks refused', [call('GET', '/file?path=' + quote(p))[0] for p in ('/../x', '//x', 'x', '/a\\b')] == [404] * 4)
check('Dolphfine folder protected', [do('delete', p) for p in ('/', '/Dolphfine', '/dolphfine/SAVES')] == [400] * 3)
new = os.urandom(90_000); check('replace a file', put(f, new) == 200 and get(f) == new)
text = 'Grüße\r\n'.encode(); g = T + '/Grüße.txt'
check('small text with umlauts', put(g, text) == 200 and get(g) == text and 'Grüße.txt' in names(T))
check('empty file', put(g, b'') == 200 and get(g) == b'')
check('files get the right year', all(1980 + (i.get('d', 0) >> 9) == time.localtime().tm_year for i in items(T)), items(T))
check('delete a file', do('delete', g) == 200)
s = socket.create_connection((IP, 80))
s.send(f'PUT /file?path={quote(f)} HTTP/1.1\r\nHost: x\r\nX-Code: {CODE}\r\nContent-Length: 900000\r\n\r\n'.encode() + os.urandom(50_000))
time.sleep(.5); s.close(); time.sleep(1)
check('broken upload keeps the old file', get(f) == new)
check('no leftovers', names(T) == ['x.dat'], names(T))
check('clean up', do('delete', T) == 200 and names('/') == before)
