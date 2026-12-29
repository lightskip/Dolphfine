"""Check the Cardputer list and look for new apps."""
import argparse
import datetime
import fnmatch
import http.client
import json
import os
import re
import struct
import urllib.error
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from html.parser import HTMLParser
from pathlib import Path

LIST = Path(__file__).resolve().parents[1] / "list.txt"
API = "https://api.github.com"
REPO = r"[A-Za-z0-9-]+/[A-Za-z0-9_.-]+"
FILE = r"[A-Za-z0-9_.+-]+"
NAME = r"[A-Za-z0-9 .+-]{1,15}"
TEXT = r"[A-Za-z0-9 .+,?!'_-]{1,32}"
LIMIT = 0x800000
ROOM = LIMIT - 0x1A0000


class Broken(Exception):
    pass


def get(url, start=None, end=None):
    headers = {"User-Agent": "Dolphfine-list"}
    if url.startswith(API + "/") and os.getenv("GITHUB_TOKEN"):
        headers["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    if start is not None:
        headers["Range"] = f"bytes={start}-{end}"
    request = urllib.request.Request(url, headers=headers)
    if 'Authorization' in headers:
        request.remove_header('Authorization')
        request.add_unredirected_header('Authorization', headers['Authorization'])
    try:
        return urllib.request.urlopen(request, timeout=15)
    except urllib.error.HTTPError as error:
        if error.code == 404:
            raise Broken("not found") from error
        raise


def api(path):
    with get(API + path) as response:
        return json.load(response)


class Assets(HTMLParser):
    def __init__(self, prefix):
        super().__init__()
        self.prefix = prefix
        self.names = []

    def handle_starttag(self, tag, attrs):
        href = dict(attrs).get("href", "")
        if tag == "a" and href.startswith(self.prefix):
            name = urllib.parse.unquote(href[len(self.prefix):])
            if re.fullmatch(FILE, name):
                self.names.append(name)


def release(repo):
    base = f"https://github.com/{repo}/releases/"
    try:
        with get(base + "latest") as response:
            url = response.url
    except Broken:
        releases = api(f"/repos/{repo}/releases?per_page=1")
        if not releases:
            raise Broken("no release")
        return releases[0]["tag_name"], [a["name"] for a in releases[0]["assets"]]
    if "/releases/tag/" not in url:
        raise ValueError("unexpected release page")
    tag = urllib.parse.unquote(url.split("/releases/tag/")[1])
    if not re.fullmatch(FILE, tag):
        raise ValueError("unexpected tag")
    current = urllib.parse.urlsplit(url).path.split("/releases/tag/")[0].lstrip("/")
    if not re.fullmatch(REPO, current):
        raise ValueError("unexpected repo")
    assets = Assets(f"/{current}/releases/download/{tag}/")
    with get(base + "expanded_assets/" + tag) as response:
        assets.feed(response.read().decode())
    if not assets.names:
        raise ValueError("empty asset page")
    return tag, assets.names


def score(name):
    name = name.lower()
    if not name.endswith(".bin"):
        return -1
    good = "cardputer adv full merged burner".split()
    bad = "bootloader partition littlefs spiffs ota zero stick core tab5 debug".split()
    return max(0, 1 + 3 * sum(x in name for x in good) - 4 * sum(x in name for x in bad))


class Image:
    def __init__(self, url):
        self.url = url
        self.size = None
        self.cache = {}
        self.read(0, 4096)

    def read(self, start, count):
        if self.size is not None:
            count = min(count, max(0, self.size - start))
        if not count:
            return b""
        for offset, block in self.cache.items():
            if offset <= start and start + count <= offset + len(block):
                return block[start-offset:start-offset+count]
        with get(self.url, start, start + count - 1) as response:
            if response.status == 206:
                match = re.fullmatch(r"bytes (\d+)-(\d+)/(\d+)", response.headers["Content-Range"])
                first, last, size = map(int, match.groups())
                if first != start or last != min(size, start + count) - 1:
                    raise ValueError("wrong range")
                data = response.read(last - first + 1)
            else:
                size = int(response.headers["Content-Length"])
                count = min(count, max(0, size - start))
                if start:
                    response.read(start)
                data = response.read(count)
            if len(data) != min(count, size - start) or self.size not in (None, size):
                raise ValueError("short or changed file")
            self.size = size
            self.cache[start] = data
            return data


def length(image, offset):
    header = image.read(offset, 24)
    if len(header) != 24 or header[0] != 0xe9 or not 1 <= header[1] <= 16:
        return 0
    if header[12:14] != b"\x09\x00":
        return 0
    pos = offset + 24
    for _ in range(header[1]):
        segment = image.read(pos, 8)
        if len(segment) != 8:
            return 0
        size = int.from_bytes(segment[4:], "little")
        if size > LIMIT:
            return 0
        pos += 8 + size
    return ((pos - offset + 16) & ~15) + (32 if header[23] else 0)


def plan(image):
    table = []
    if image.size > 0x9000:
        for entry in struct.iter_unpack("<HBBII16sI", image.read(0x8000, 95 * 32)):
            if entry[0] != 0x50aa:
                break
            table.append(entry)
    apps = [t for t in table if t[1] == 0]
    for entry in sorted(apps, key=lambda t: t[2] == 0x20):
        offset = entry[3]
        size = length(image, offset)
        if size:
            break
    else:
        offset = 0
        size = length(image, 0)
        table = []
    if not size:
        raise Broken("wrong chip or invalid image")
    if offset + size > image.size:
        raise Broken("incomplete image")
    room = ROOM - ((size + 65535) & ~65535)
    if room < 0:
        raise Broken("app too big")
    areas = []
    for _, kind, sub, start, size, label, _ in table:
        if kind != 1 or sub in (0, 1, 3) or (sub == 2 and label.split(b"\0")[0] == b"nvs"):
            continue
        packed = max(0, min(size, image.size - start))
        areas.append(((size + 4095) & ~4095, start, packed))
    extra = sum(a[0] for a in areas) - room
    if extra > 0:
        biggest, start, packed = max(areas, key=lambda a: a[0])
        if biggest - extra < 65536:
            raise Broken("data too big")
        if packed > biggest - extra:
            for pos in range(0, packed, 65536):
                if image.read(start + pos, min(65536, packed - pos)).strip(b"\xff"):
                    raise Broken("packed data too big")


def check(row):
    name, repo, pattern, text = row
    try:
        tag, names = release(repo)
        if not re.fullmatch(FILE, tag):
            raise ValueError("unsafe tag")
        if pattern.startswith("https://"):
            url = pattern.replace("{v}", tag.removeprefix("v"))
        else:
            if pattern:
                file = next((f for f in names if fnmatch.fnmatchcase(f.lower(), pattern.lower())), "")
            else:
                file = max(names, key=score, default="")
                if score(file) < 0:
                    file = ""
            if not file:
                raise Broken("no matching file")
            if not re.fullmatch(FILE, file):
                raise ValueError("unsafe file name")
            url = f"https://github.com/{repo}/releases/download/{tag}/{file}"
        image = Image(url)
        plan(image)
        if not pattern:
            if b"tca8418" not in image.read(0, image.size).lower():
                raise Broken("no ADV keys")
            pattern = re.sub(r"\d+(?:\.\d+)+", "*", file)
            if sum(fnmatch.fnmatchcase(f.lower(), pattern.lower()) for f in names) != 1:
                raise Broken("unclear file pattern")
        return True, pattern
    except Broken as error:
        return False, str(error)
    except (OSError, http.client.HTTPException, ValueError, KeyError, TypeError, AttributeError) as error:
        return None, str(error)


def search(query):
    data = api("/search/repositories?" + urllib.parse.urlencode({"q": query, "per_page": 100}))
    if data["incomplete_results"]:
        raise ValueError("incomplete search")
    return data["items"]


def stars(repos):
    counts = {}
    batch = []
    for repo in sorted(repos):
        term = "repo:" + repo
        if len(batch) == 20:
            counts.update(read_stars(batch))
            batch = []
        batch.append(term)
    if batch:
        counts.update(read_stars(batch))
    for repo in sorted(repos - counts.keys()):          # renamed: remember the old and the new name
        item = api("/repos/" + repo)
        counts[repo] = counts[item["full_name"].lower()] = item["stargazers_count"]
    return counts


def read_stars(batch):
    return {r["full_name"].lower(): r["stargazers_count"] for r in search(" ".join(batch))}


def clean(value, limit):
    value = re.sub(r"[^A-Za-z0-9 .+-]", " ", value or "")
    value = " ".join(value.split())
    if len(value) > limit and " " in value[:limit + 1]:
        value = value[:limit + 1].rsplit(" ", 1)[0]
    return value[:limit].strip(" .")


def finds(skip, names, counts):
    date = datetime.date.today()
    cutoff = date.replace(year=date.year - 1, day=min(date.day, 28) if date.month == 2 else date.day)
    results = search(f"topic:cardputer-adv stars:>=40 pushed:>={cutoff} archived:false fork:false")
    for item in sorted(results, key=lambda r: (-r["stargazers_count"], r["full_name"].lower())):
        repo = item["full_name"]
        if (not re.fullmatch(REPO, repo) or repo.lower() in skip or item["fork"]
                or item["archived"] or item["stargazers_count"] < 40 or item["pushed_at"][:10] < str(cutoff)):
            continue
        name = clean(re.sub(r"[-_]|cardputer|m5stack|firmware", " ", repo.split("/")[1], flags=re.I), 15)
        name = " ".join(w[:1].upper() + w[1:] for w in name.split())
        about = clean(item["description"], 32) or "Run on your Cardputer"
        if not name or name.lower() in names or re.search(r"\bAI\b", name + " " + about, re.I):
            continue
        names.add(name.lower())
        counts[repo.lower()] = item["stargazers_count"]
        yield name, repo, "", about


def update(raw):
    lines = raw.decode("ascii").splitlines()
    if lines[0] != "# Dolphfine list 1":
        raise ValueError("wrong list header")
    comments, rows, off, skip, names = [], [], set(), set(), set()
    for line in lines:
        if line.startswith("#") and not line.startswith("# off: "):
            comments.append(line)
            if line.startswith("# never: "):
                skip.add(line[9:].lower())
            continue
        row = tuple(line.removeprefix("# off: ").split(" | "))
        name, repo, pattern, text = row
        if (not re.fullmatch(NAME, name) or name.lower() in names or not re.fullmatch(REPO, repo)
                or not re.fullmatch(TEXT, text) or not re.fullmatch(r"[A-Za-z0-9_.*+-]+|https://[A-Za-z0-9_./{}+-]+", pattern)):
            raise ValueError("bad entry: " + name)
        names.add(name.lower())
        if line.startswith("# off: "):
            off.add(name)
        rows.append(row)
    repos = {r[1].lower() for r in rows}
    lost = trouble = added = 0
    with ThreadPoolExecutor(8) as pool:
        for row, (ok, reason) in zip(rows, pool.map(check, rows)):
            name = row[0]
            if ok:
                off.discard(name)
            elif ok is None:
                trouble += 1
                print(name, "kept:", reason)
            else:
                if name not in off:
                    lost += 1
                off.add(name)
                print(name, "off:", reason)
        if lost * 4 > len(rows):
            raise SystemExit("Too many apps would go off. List kept.")
        try:
            counts = stars(repos)
            if len(rows) < 60:
                candidates = list(finds(skip | repos | counts.keys(), names, counts))
                for row, (ok, pattern) in zip(candidates, pool.map(check, candidates)):
                    if ok:
                        rows.append((row[0], row[1], pattern, row[3]))
                        repos.add(row[1].lower())
                        added += 1
                        print("Added", row[0])
                        if added == 3 or len(rows) == 60:
                            break
            order = {repo: i for i, repo in enumerate(dict.fromkeys(r[1].lower() for r in rows))}
            rows.sort(key=lambda r: (-counts[r[1].lower()], order[r[1].lower()]))
        except (Broken, OSError, http.client.HTTPException, ValueError, KeyError, TypeError) as error:
            print("Search unavailable:", error)
    for row in rows:
        comments.append(("# off: " if row[0] in off else "") + " | ".join(row))
    try:                                                    # Dolphfine sees here that there is a new Dolphfine
        tag = release("lightskip/Dolphfine")[0].removeprefix("v")
        if re.fullmatch(r"\d+(\.\d+)+", tag):
            comments = [c for c in comments if not c.startswith("# newest: ")]
            comments.insert(1, "# newest: " + tag)
    except (Broken, OSError, http.client.HTTPException, ValueError, KeyError, TypeError) as error:
        print("Newest version unknown:", error)
    result = ("\n".join(comments) + "\n").encode("ascii")
    if len(result) >= 12000 or len(rows) > 60:
        raise ValueError("list too big")
    print(f"{len(rows)-len(off)} active, {len(off)} off, {added} new, {trouble} unchecked")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    old = LIST.read_bytes()
    new = update(old)
    if new == old:
        print("No changes")
    elif args.check:
        print("Changes found")
    else:
        LIST.write_bytes(new)
        print("Updated list.txt")
