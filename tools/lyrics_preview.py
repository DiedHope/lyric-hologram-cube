#!/usr/bin/env python3
"""
Lyric Hologram Cube: preview without hardware

1. Logs you in to Spotify once (in your browser).
2. Shows the current song and its lyrics the way the cube will.
   If LRCLIB has word timings, words get brighter as they are sung.
   If it only has line timings, the text is shown at full brightness.
   Lyrics without any timing: one note. No lyrics at all: three notes.
3. Writes secrets.h with the login data for the ESP32.

Needs Python 3.8 or newer, no extra packages.
Start:  python3 lyrics_preview.py     Stop: Ctrl+C

Spotify logins expire 6 months after you sign in.
Log in again:  python3 lyrics_preview.py --login
"""

import base64
import http.client
import json
import os
import re
import secrets
import sys
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
import webbrowser
from concurrent.futures import ThreadPoolExecutor
from datetime import date
from getpass import getpass
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

# ---------- Settings ----------
PORT = 8000
REDIRECT_URI = f"http://127.0.0.1:{PORT}/callback"
POLL_SECONDS = 4     # how often Spotify is asked
OFFSET_MS = 0        # lyrics too late: e.g. 400, too early: e.g. -400
MAX_CHARS = 12       # characters per row in the cube
MAX_ROWS = 3         # rows per page
HIDE_BACKGROUND = True  # leave out backing vocals in brackets
MS_PER_CHAR = 130    # long lines: smaller = turn the page earlier
FADE_MS = 200        # duration of the fade from grey to white
GREY = 242           # brightness before a word is sung: 236 (dark) to 250 (bright)
EXACT_WORDS = True   # False = never highlight single words
ONLY_WORD_TIMES = False  # True = without word timings show a note instead of lyrics
LOGIN_TIMEOUT = 300  # seconds to wait for the login

SCOPE = "user-read-currently-playing user-read-playback-state"  # read only, no playback control
AUTH_URL = "https://accounts.spotify.com/authorize"
TOKEN_URL = "https://accounts.spotify.com/api/token"
NOW_URL = "https://api.spotify.com/v1/me/player/currently-playing"
QUEUE_URL = "https://api.spotify.com/v1/me/player/queue"
LRCLIB_URL = "https://lrclib.net/api"
USER_AGENT = "LyricHologramCube/0.1 (personal hobby project)"
SECRETS_FILE = Path(__file__).resolve().parent / "secrets.h"


class SetupError(Exception):
    """A problem the user has to fix."""


# ---------- Network ----------
def request(url, data=None, headers=None):
    """Returns (status, parsed JSON or None, headers)."""
    body = urllib.parse.urlencode(data).encode() if data else None
    all_headers = {"User-Agent": USER_AGENT, **(headers or {})}
    req = urllib.request.Request(url, data=body, headers=all_headers)
    try:
        with urllib.request.urlopen(req, timeout=15) as res:
            status, raw, head = res.status, res.read(), res.headers
    except urllib.error.HTTPError as err:
        status, raw, head = err.code, err.read(), err.headers
    except http.client.HTTPException as err:
        raise OSError(f"Incomplete answer ({type(err).__name__})") from err
    try:
        parsed = json.loads(raw) if raw else None
    except ValueError:
        parsed = None
    return status, parsed, head


def error_text(answer):
    if not isinstance(answer, dict):
        return "no details"
    err = answer.get("error")
    if isinstance(err, dict):
        return err.get("message", "no details")
    return answer.get("error_description") or err or "no details"


# ---------- secrets.h ----------
def load_secrets():
    values = {}
    if SECRETS_FILE.exists():
        text = SECRETS_FILE.read_text(encoding="utf-8")
        values = dict(re.findall(r'^#define\s+(\w+)\s+"(.*)"\s*$', text, re.M))
    return values


def save_secrets(values):
    keys = {
        "WIFI_SSID": "YOUR_WIFI_NAME",
        "WIFI_PASSWORD": "YOUR_WIFI_PASSWORD",
        "SPOTIFY_CLIENT_ID": "",
        "SPOTIFY_CLIENT_SECRET": "",
        "SPOTIFY_REFRESH_TOKEN": "",
        "SPOTIFY_LOGIN_DATE": "",  # the token is valid for 6 months from here
    }
    lines = ["// Login data for the ESP32. Never share or upload this file!", "#pragma once", ""]
    lines += [f'#define {key} "{values.get(key, default)}"' for key, default in keys.items()]
    SECRETS_FILE.write_text("\n".join(lines) + "\n", encoding="utf-8")


# ---------- Spotify login ----------
def wait_for_code(state):
    result = {}

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            url = urllib.parse.urlparse(self.path)
            query = urllib.parse.parse_qs(url.query)
            if url.path != "/callback" or query.get("state") != [state]:
                self.send_error(404)
                return
            result["code"] = query.get("code", [None])[0]
            result["error"] = query.get("error", [None])[0]
            text = "Login successful." if result["code"] else "Login cancelled."
            page = f"<meta charset='utf-8'><h2>{text}</h2><p>You can close this window.</p>"
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            self.wfile.write(page.encode("utf-8"))

        def log_message(self, *args):
            pass  # no log lines, they would contain the login code

    try:
        server = HTTPServer(("127.0.0.1", PORT), Handler)
    except OSError:
        raise SetupError(f"Port {PORT} is in use. Close the other program and start again.")

    params = {"client_id": CREDS["SPOTIFY_CLIENT_ID"], "response_type": "code",
              "redirect_uri": REDIRECT_URI, "scope": SCOPE, "state": state}
    login_url = AUTH_URL + "?" + urllib.parse.urlencode(params)
    print("\nYour browser opens now for the Spotify login.")
    print("If it does not, open this link yourself:\n" + login_url + "\n")
    webbrowser.open(login_url)

    deadline = time.monotonic() + LOGIN_TIMEOUT
    server.timeout = 1
    try:
        while not result and time.monotonic() < deadline:
            server.handle_request()
    finally:
        server.server_close()
    if not result:
        raise SetupError("No login within 5 minutes. Start the script again.")
    if not result["code"]:
        raise SetupError(f"Spotify rejected the login: {result['error']}")
    return result["code"]


def token_request(data):
    pair = f"{CREDS['SPOTIFY_CLIENT_ID']}:{CREDS['SPOTIFY_CLIENT_SECRET']}"
    auth = "Basic " + base64.b64encode(pair.encode()).decode()
    return request(TOKEN_URL, data, {"Authorization": auth})


def login():
    code = wait_for_code(secrets.token_urlsafe(16))
    status, answer, _ = token_request(
        {"grant_type": "authorization_code", "code": code, "redirect_uri": REDIRECT_URI})
    if status != 200:
        raise SetupError(f"No token received ({status}): {error_text(answer)}\n"
                      "Check your Client ID and Client Secret.")
    CREDS["SPOTIFY_REFRESH_TOKEN"] = answer["refresh_token"]
    CREDS["SPOTIFY_LOGIN_DATE"] = date.today().isoformat()
    save_secrets(CREDS)
    return answer["access_token"]


def access_token():
    """Gets a new access token, the same way the ESP32 will."""
    if not CREDS.get("SPOTIFY_REFRESH_TOKEN"):
        return login()
    status, answer, _ = token_request(
        {"grant_type": "refresh_token", "refresh_token": CREDS["SPOTIFY_REFRESH_TOKEN"]})
    if status == 200:
        if answer.get("refresh_token"):
            CREDS["SPOTIFY_REFRESH_TOKEN"] = answer["refresh_token"]
            save_secrets(CREDS)
        return answer["access_token"]
    if isinstance(answer, dict) and answer.get("error") == "invalid_grant":
        print("The saved login is no longer valid, please log in again.")
        return login()
    if isinstance(answer, dict) and answer.get("error") == "invalid_client":
        raise SetupError("Client ID or Client Secret is wrong. Delete secrets.h and start again.")
    raise OSError(f"The Spotify login answers with {status}: {error_text(answer)}")


# ---------- Lyrics ----------
# A lyric line is (ms, text, marks). marks = [(character position, ms), ...]
# tell when each word starts. Without word timings, marks is None.

def join_chunks(chunks):
    """Turns [(word, ms), ...] into a text with marks."""
    text, marks = "", []
    for part, ms in chunks:
        marks.append((len(text), ms))
        text += unicodedata.normalize("NFC", part)
    times = [ms for _, ms in marks]
    if times != sorted(times):
        marks = None  # unusable timings, treat as a line without word timings
    return text, marks


def parse_lrc(text):
    """Reads lines like '[00:12.50] text', also with word timings '<00:12.90>'."""
    def to_ms(minutes, seconds):
        return int(minutes) * 60000 + round(float(seconds) * 1000)

    lines = []
    for raw in (text or "").splitlines():
        found = re.match(r"((?:\[\d+:\d+(?:\.\d+)?\]\s*)+)(.*)", raw.strip())
        if not found:
            continue
        stamps = [to_ms(*t) for t in re.findall(r"\[(\d+):(\d+(?:\.\d+)?)\]", found.group(1))]
        parts = re.split(r"<(\d+):(\d+(?:\.\d+)?)>", found.group(2))
        chunks = [(parts[0], stamps[0])] if parts[0].strip() else []
        chunks += [(parts[i + 2], to_ms(parts[i], parts[i + 1])) for i in range(1, len(parts), 3)]
        body, marks = join_chunks(chunks)
        exact = len(parts) > 1 and len(stamps) == 1
        lines += [(ms, body, marks if exact else None) for ms in stamps]
    return sorted(lines, key=lambda line: line[0])


def yaml_value(raw):
    raw = raw.strip()
    if raw[:1] == '"':
        try:
            return json.loads(raw)
        except ValueError:
            return raw.strip('"')
    if raw[:1] == "'":
        return raw[1:-1].replace("''", "'")
    return re.sub(r"^[|>][+-]?\s+", "", raw)


def parse_lyricsfile(text):
    """Reads the 'lines' section of LRCLIB's YAML format 'Lyricsfile'."""
    items, inside, line_col, target, last = [], False, None, None, None
    for raw in (text or "").splitlines():
        if not raw.strip():
            continue
        if re.match(r"[A-Za-z_]", raw):  # new top-level section
            inside, last = raw.startswith("lines:"), None
            continue
        if not inside:
            continue
        found = re.match(r"(\s*(?:-\s+)?)(text|start_ms|end_ms|words):(?:\s+(.*))?$", raw)
        col = len(found.group(1)) if found else None
        if found and line_col is None:
            line_col = col
        if found and "-" in found.group(1):  # new line or new word
            target = {"words": []}
            if col == line_col:
                items.append(target)
            elif items:
                items[-1]["words"].append(target)
        elif found and col == line_col and items:
            target = items[-1]
        elif not found or target is None or (last and col > last[2]):
            if last:  # continuation of a long text
                last[0][last[1]] += " " + raw.strip()
            continue
        key = found.group(2)
        last = None
        if key != "words":
            target[key] = found.group(3) or ""
            last = (target, key, col)

    lines = []
    for item in items:
        if not str(item.get("start_ms", "")).strip().isdigit():
            continue
        start, body, marks = int(item["start_ms"]), yaml_value(item.get("text", "")), None
        words = item["words"]
        if words and all(str(w.get("start_ms", "")).strip().isdigit() for w in words):
            chunks = [(yaml_value(w.get("text", "")), int(w["start_ms"])) for w in words]
            if " " in body.strip() and not any(re.search(r"\s", part) for part, _ in chunks):
                chunks = [(part + " ", ms) for part, ms in chunks]
            joined, marks = join_chunks(chunks)
            body = joined if marks else body or joined
        end = str(item.get("end_ms", "")).strip()
        lines.append((start, unicodedata.normalize("NFC", body), marks, int(end) if end.isdigit() else None))

    lines.sort(key=lambda line: line[0])
    result = []
    for i, (ms, body, marks, end) in enumerate(lines):
        result.append((ms, body, marks))
        if end and i + 1 < len(lines) and lines[i + 1][0] - end > 4000:
            result.append((end, "", None))  # longer break: show a note
    return result


def clean_words(text):
    """Removes backing vocals in brackets: [(word, position in text), ...]."""
    if HIDE_BACKGROUND:
        def blank(found):
            return " " * len(found.group())  # positions stay the same
        before = None
        while before != text:  # nested brackets too
            before = text
            text = re.sub(r"\([^()]*\)|\[[^\[\]]*\]", blank, text)
        text = re.sub(r"[(\[].*$", blank, text)  # bracket without an end
        text = re.sub(r"^.*[)\]]", blank, text)  # bracket without a start
    words = []
    for found in re.finditer(r"\S+", text):
        if words and re.fullmatch(r"[,.!?;:]+", found.group()):
            words[-1] = (words[-1][0] + found.group(), words[-1][1])  # attach punctuation
        else:
            words.append((found.group(), found.start()))
    while words and not words[-1][0].rstrip(",;"):
        words.pop()
    if words:
        words[-1] = (words[-1][0].rstrip(",;"), words[-1][1])
    return words


def split_word(word):
    """Splits a word that is too long for one row."""
    parts = []
    while len(word) > MAX_CHARS:
        cut = word.rfind("-", 1, MAX_CHARS) + 1  # existing hyphen
        if cut:
            parts.append(word[:cut])
        else:
            cut = min(MAX_CHARS - 1, len(word) - 3)  # no leftover of 1-2 characters
            parts.append(word[:cut] + "-")
        word = word[cut:]
    return parts + [word]


def time_words(words, start, end, marks):
    """Gives every word a start time: [(word, ms), ...], long words split."""
    if marks:  # exact; several words within one mark are spread evenly
        def when(pos):
            i = max(k for k, (p, _) in enumerate(marks) if p <= pos)
            p0, t0 = marks[i]
            if pos == p0:
                return t0
            p1, t1 = marks[i + 1] if i + 1 < len(marks) else (words[-1][1] + len(words[-1][0]), end)
            limit = t0 + (pos - p0) * MS_PER_CHAR
            return min(limit, t0 + max(0, t1 - t0) * (pos - p0) // max(1, p1 - p0))
        times = [when(pos) for _, pos in words]
    else:  # estimated from word length
        total = sum(len(word) + 1 for word, _ in words)
        length = min(end - start, total * MS_PER_CHAR)
        times, done = [], 0
        for word, _ in words:
            times.append(start + length * done // total)
            done += len(word) + 1
    timed = []
    for i, (word, _) in enumerate(words):
        following = times[i + 1] if i + 1 < len(times) else end
        length = max(0, min(following - times[i], len(word) * MS_PER_CHAR))
        parts = split_word(word)
        timed += [(part, times[i] + length * k // len(parts)) for k, part in enumerate(parts)]
    return timed


def wrap(words):
    """Wraps words into rows of at most MAX_CHARS characters."""
    rows, length = [], 0
    for word in words:
        if rows and length + 1 + len(word[0]) <= MAX_CHARS:
            rows[-1].append(word)
            length += 1 + len(word[0])
        else:
            rows.append([word])
            length = len(word[0])
    return rows


def make_pages(words):
    """Splits a lyric line into as few, evenly filled pages as possible."""
    # best[i] = (number of pages, unevenness, pages) for the first i words
    best = [(0, 0, [])]
    for end in range(1, len(words) + 1):
        options = []
        for start in range(end - 1, -1, -1):
            rows = wrap(words[start:end])
            if len(rows) > MAX_ROWS:
                break
            count, cost, pages = best[start]
            size = sum(len(word) + 1 for word, _ in words[start:end])
            bonus = 150 if words[end - 1][0][-1] in ",;.!?" else 0  # prefer breaks at punctuation
            options.append((count + 1, cost + size * size - bonus, pages + [rows]))
        best.append(min(options, key=lambda option: option[:2]))
    return best[-1][2]


def make_timeline(lines, song_end):
    """Finished pages: [(ms, [[(word, ms), ...] per row]), ...]."""
    cleaned = []
    for ms, raw, marks in lines:
        words = clean_words(raw)
        if raw.strip() and not words:
            continue  # backing vocals only: the previous page stays
        cleaned.append((ms, words, marks if EXACT_WORDS else None))

    note = [[("♪", None)]]
    timeline = []
    if cleaned and cleaned[0][0] > 1500:
        timeline.append((0, note))  # Intro
    for i, (ms, words, marks) in enumerate(cleaned):
        end = cleaned[i + 1][0] if i + 1 < len(cleaned) else max(ms, song_end)
        if not any(re.search(r"\w", word) for word, _ in words):
            timeline.append((ms, note))
            continue
        timed = time_words(words, ms, end, marks)
        for k, page in enumerate(make_pages(timed)):
            begin = ms if k == 0 else min(page[0][0][1], end)
            if not marks:  # no word timings: everything equally bright (None)
                page = [[(word, None) for word, _ in row] for row in page]
            timeline.append((begin, page))
        # Long break before the next line: show the note after ample reading time
        length = sum(len(word) + 1 for word, _ in words)
        quiet = max(timed[-1][1] + 3000, ms + max(5000, length * 250))
        if end - quiet > 4000:
            timeline.append((quiet, note))
    return timeline


def song_timeline(lines, song_end):
    """Decides what the whole song shows: lyrics, one note or three notes."""
    if not lines:
        return [(0, [[("♪ ♪ ♪", None)]])]  # no lyrics
    if EXACT_WORDS and ONLY_WORD_TIMES and not any(marks for _, _, marks in lines):
        return [(0, [[("♪", None)]])]      # lyrics without word timings
    return make_timeline(lines, song_end)


def short_title(title):
    """Drops additions like '- Remastered 2011' or '(feat. ...)'."""
    return re.sub(r"\s+-\s+.*$|\s*[\(\[](feat|with|remaster).*$", "", title, flags=re.I) or title


def describe(lines):
    exact = sum(1 for _, _, marks in lines if marks) if EXACT_WORDS else 0
    total = sum(1 for _, text, _ in lines if text.strip())
    if not exact:
        return f"{total} lines, no word timings" + (", note only" if EXACT_WORDS and ONLY_WORD_TIMES else "")
    return f"{total} lines, {exact} with exact word timings"


def same_timing(lines, reference):
    """Checks whether a second entry belongs to the same recording (lines start alike)."""
    def key(text):
        return " ".join(re.findall(r"\w+", text.casefold()))

    starts = {}
    for ms, text, _ in reference:
        starts.setdefault(key(text), []).append(ms)
    gaps = sorted(min(abs(ms - start) for start in starts[key(text)])
                  for ms, text, _ in lines if key(text) and key(text) in starts)
    needed = min(3, sum(1 for _, text, _ in reference if key(text)))
    return len(gaps) >= max(1, needed) and gaps[len(gaps) // 2] <= 300


def most_common_timing(entries):
    """Picks the entry whose timing is confirmed by most other entries."""
    texts, timings = [], []
    for entry in entries:
        lines = parse_lrc(entry.get("syncedLyrics"))
        if lines and entry["syncedLyrics"] not in texts:  # plain copies do not count
            texts.append(entry["syncedLyrics"])
            timings.append(lines)
    if not timings:
        return [], 0
    votes = [sum(same_timing(other, lines) for other in timings) for lines in timings]
    return timings[votes.index(max(votes))], len(timings)  # the first one wins a tie


def find_lyrics(track):
    """Returns (lines, note)."""
    artist, title = track["artists"][0]["name"], track["name"]
    seconds = round(track["duration_ms"] / 1000)
    query = {"artist_name": artist, "track_name": title,
             "album_name": track["album"]["name"], "duration": seconds}
    status, hit, _ = request(f"{LRCLIB_URL}/get?" + urllib.parse.urlencode(query))
    hits = [hit] if status == 200 and hit else []

    if not hits or not (hits[0].get("syncedLyrics") or hits[0].get("instrumental")):
        # Second attempt without album and without additions like "- Remastered 2011"
        query = {"artist_name": artist, "track_name": short_title(title)}
        status, found, _ = request(f"{LRCLIB_URL}/search?" + urllib.parse.urlencode(query))
        if status == 200 and isinstance(found, list):
            hits += [h for h in found if abs((h.get("duration") or 0) - seconds) <= 3]
        elif status != 404 and not hits:
            raise OSError(f"LRCLIB answers with error {status}")  # try again later

    reference, compared = most_common_timing(hits)
    if reference and not (EXACT_WORDS and hits[0].get("hasWordSync")):
        # More entries for the same song: maybe with word timings or better timing
        query = {"artist_name": artist, "track_name": short_title(title)}
        try:
            status, found, _ = request(f"{LRCLIB_URL}/search?" + urllib.parse.urlencode(query))
        except OSError:
            status, found = 0, None  # just an extra, the lyrics are already there
        if status == 200 and isinstance(found, list):
            others = [h for h in found if abs((h.get("duration") or 0) - seconds) <= 2
                      and short_title(h.get("trackName") or "").casefold() == short_title(title).casefold()
                      and (h.get("artistName") or "").casefold() == artist.casefold()]
            reference, compared = most_common_timing(hits + others)
            hits += others

    if EXACT_WORDS:
        for i, hit in enumerate(hits):
            lines = parse_lyricsfile(hit.get("lyricsfile")) if hit.get("hasWordSync") else []
            if any(marks for _, _, marks in lines) and (i == 0 or not reference or same_timing(lines, reference)):
                return lines, describe(lines)
    if reference:
        return reference, describe(reference) + (f", {compared} entries compared" if compared > 1 else "")
    if any(h.get("instrumental") for h in hits):
        return [], "instrumental, no lyrics"
    if any(h.get("plainLyrics") for h in hits):
        return [(0, "", None)], "lyrics exist, but without timing, note only"
    return [], "no lyrics found"


def current_line(lines, position):
    hit = -1
    for i, (ms, *_) in enumerate(lines):
        if ms > position:
            break
        hit = i
    return hit


# ---------- Main program ----------
class Cube:
    """Draws the page in the terminal, always in the same place."""

    def __init__(self):
        self.live = sys.stdout.isatty() and os.environ.get("TERM", "") != "dumb"
        self.drawn = False
        self.last = None

    def message(self, text):
        print(text, flush=True)
        self.drawn, self.last = False, None  # the next page goes below

    def draw(self, ms, rows, position):
        frame = "+" + "-" * (MAX_CHARS + 2) + "+"
        clock = f"{ms // 60000:02d}:{ms // 1000 % 60:02d}"
        above = (MAX_ROWS - 1) // 2 if len(rows) == 1 else 0  # a single row is centred
        rows = [[]] * above + rows
        rows += [[]] * (MAX_ROWS - len(rows))
        out = [f"{clock} {frame}"]
        for row in rows:
            width = len(" ".join(word for word, _ in row))
            left = (MAX_CHARS - width) // 2
            text = " ".join(self.paint(word, start, position) for word, start in row)
            text = " " * left + text + " " * (MAX_CHARS - width - left)
            out.append(f"      |\x1b[48;5;16m {text} \x1b[0m|" if self.live else f"      | {text} |")
        out.append(f"      {frame}")
        if out == self.last:
            return
        up = f"\x1b[{len(out)}A" if self.live and self.drawn else ""
        print(up + "\n".join(out), flush=True)
        self.drawn, self.last = True, out

    def paint(self, word, start, position):
        if not self.live:
            return word
        level = 1 if start is None else min(1, max(0, (position - start) / max(1, FADE_MS)))
        return f"\x1b[38;5;{GREY + round((255 - GREY) * level)}m{word}"


def ask_spotify(token):
    """Asks for the current song and records when the request started and ended."""
    started = time.monotonic()
    answer = request(NOW_URL, headers={"Authorization": f"Bearer {token}"})
    return started, time.monotonic(), answer


def ask_queue(token):
    """Asks for the queue. Returns (status, next song or None)."""
    status, answer, _ = request(QUEUE_URL, headers={"Authorization": f"Bearer {token}"})
    if status == 401 and "permission" in error_text(answer).lower():
        status = 403  # permission missing, the token itself is fine
    queue = (answer or {}).get("queue") if status == 200 else None
    return status, queue[0] if queue else None


def song_key(item):
    return item.get("id") or item.get("uri") or item.get("name")


def prepare(item):
    """Loads the lyrics and builds the pages. Returns (pages, note)."""
    if item.get("type") == "episode":
        return [], "podcast, no lyrics"
    lines, note = find_lyrics(item)
    return song_timeline(lines, item["duration_ms"]), note


def poll_delay(remaining):
    """Seconds until the next request, matched to the end of the song."""
    if remaining <= 0:
        return min(1, POLL_SECONDS)          # the change is due any moment
    delay = min(2, POLL_SECONDS) if remaining < 14 else POLL_SECONDS  # crossfade possible
    return min(delay, remaining + 0.2)


def run():
    token = access_token()
    print("Spotify access works. The login data is in secrets.h.")
    print(f"Logged in on {CREDS.get('SPOTIFY_LOGIN_DATE') or '?'}, valid for 6 months.")
    print("Now play a song. Stop with Ctrl+C.")

    item, song_id, lines, shown = None, None, None, None  # lines None = lyrics still loading
    progress = polled_at = next_poll = retry_at = 0.0
    playing, idle_shown = False, False
    cube = Cube()
    background = ThreadPoolExecutor(max_workers=3)  # so the animation does not stutter
    pending = queue_job = None
    texts = {}                 # lyrics, loaded or in progress: {song: job}
    queue_checks = 0           # how often the next song was looked up during this one
    queue_allowed = True

    while True:
        now = time.monotonic()

        # 1. What is playing?
        if pending is None and now >= next_poll:
            pending = background.submit(ask_spotify, token)
        if pending and pending.done():
            result, pending = pending, None
            next_poll = now + POLL_SECONDS
            try:
                started, done, (status, answer, head) = result.result()
                if status == 401:
                    token = access_token()
                    next_poll = 0
                    continue
                if status == 403:
                    raise SetupError(
                        f"Spotify denies access (403): {error_text(answer)}\n"
                        "Check: does the app belong to a Premium account? Is the account you logged in with\n"
                        "listed under 'User Management' in the app? After a plan change\n"
                        "this can take a few hours.")
                if status == 429:
                    wait = int(head.get("Retry-After") or 30)
                    cube.message(f"Too many requests, pausing for {wait} seconds.")
                    next_poll = done + wait
                elif status == 204 or (status == 200 and not (answer or {}).get("item")):
                    playing = False
                    if not idle_shown:
                        cube.message("\n(Nothing is playing.)")
                        idle_shown = True
                elif status == 200:
                    idle_shown = False
                    item = answer["item"]
                    key = song_key(item)
                    middle = (started + done) / 2  # compensate for the request time
                    reported = answer.get("progress_ms") or 0
                    expected = progress + (middle - polled_at) * 1000
                    if playing and key == song_id and abs(reported - expected) < 400:
                        reported = expected + (reported - expected) / 4  # smooth small jumps
                    progress, polled_at = reported, middle
                    playing = bool(answer.get("is_playing"))
                    if playing:
                        remaining = (item["duration_ms"] - progress) / 1000 - (now - polled_at)
                        next_poll = now + poll_delay(remaining)
                    if key != song_id:
                        song_id, shown, lines = key, None, None
                        queue_checks, retry_at = 0, 0
                        names = ", ".join(a["name"] for a in item.get("artists") or [])
                        cube.message(f"\n=== {names + ': ' if names else ''}{item['name']} ===")
                        ready = key in texts and texts[key].done() and not texts[key].exception()
                        if ready:
                            lines, note = texts[key].result()
                            cube.message(f"[{note}; preloaded]")
                else:
                    cube.message(f"Spotify answers with error {status}, will try again.")
            except OSError as err:
                cube.message(f"Connection problem: {getattr(err, 'reason', err)}")
                next_poll = time.monotonic() + 10

        # 2. Lyrics for the current song, unless they were preloaded
        if song_id and lines is None:
            if song_id not in texts and now >= retry_at:
                texts[song_id] = background.submit(prepare, item)
            elif song_id in texts and texts[song_id].done():
                try:
                    lines, note = texts[song_id].result()
                    cube.message(f"[{note}]")
                except OSError as err:
                    del texts[song_id]
                    retry_at = now + 10
                    cube.message(f"Lyrics not loaded, will try again: {getattr(err, 'reason', err)}")

        # 3. Preload the next song: right at the start and again shortly before the end
        if playing and lines is not None and queue_allowed and queue_job is None:
            remaining = item["duration_ms"] / 1000 - progress / 1000 - (now - polled_at)
            if queue_checks == 0 or (queue_checks == 1 and remaining < 25):
                queue_checks += 1
                queue_job = background.submit(ask_queue, token)
        if queue_job and queue_job.done():
            result, queue_job = queue_job, None
            try:
                status, following = result.result()
            except OSError:
                status, following = 0, None  # just an extra, try again next time
            if status == 403:
                queue_allowed = False
                cube.message("This login is not allowed to read the next song.\n"
                             "Stop the script and start it once with --login.")
            if following:
                key = song_key(following)
                if key in texts and texts[key].done() and texts[key].exception():
                    del texts[key]
                if key not in texts:
                    texts[key] = background.submit(prepare, following)
            for key in list(texts)[:-6]:  # only keep the latest songs
                if key != song_id:
                    del texts[key]

        # 4. Draw
        if playing and lines:
            position = progress + (time.monotonic() - polled_at) * 1000 + OFFSET_MS
            index = current_line(lines, position)
            if index >= 0:
                cube.draw(*lines[index], position)
            elif shown not in (None, -1):
                cube.draw(0, [], position)  # rewound to the beginning
            shown = index
        time.sleep(0.04)


CREDS = {}


def main():
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8", errors="replace")
    CREDS.update(load_secrets())
    if "--login" in sys.argv:
        CREDS.pop("SPOTIFY_REFRESH_TOKEN", None)
    try:
        if not CREDS.get("SPOTIFY_CLIENT_ID") or not CREDS.get("SPOTIFY_CLIENT_SECRET"):
            print("You find the Client ID and Client Secret in your app at")
            print("https://developer.spotify.com/dashboard\n")
            CREDS["SPOTIFY_CLIENT_ID"] = input("Client ID: ").strip()
            CREDS["SPOTIFY_CLIENT_SECRET"] = getpass("Client Secret (input stays hidden): ").strip()
            if not CREDS["SPOTIFY_CLIENT_ID"] or not CREDS["SPOTIFY_CLIENT_SECRET"]:
                raise SetupError("Both values are needed.")
        run()
    except KeyboardInterrupt:
        print("\nStopped.")
        return 0
    except SetupError as err:
        print(f"\nERROR: {err}")
    except OSError as err:
        reason = str(getattr(err, "reason", err))
        print(f"\nERROR: {reason}")
        if "CERTIFICATE" in reason.upper():
            print("On a Mac: run 'Install Certificates.command' in the Python folder under Applications.")
    if sys.stdin.isatty():
        input("Press Enter to continue ...")
    return 1


if __name__ == "__main__":
    sys.exit(main())
