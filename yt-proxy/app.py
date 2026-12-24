import asyncio
import base64
import hashlib
import hmac
import json
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path
from typing import Optional
from urllib.parse import parse_qs, quote, urlparse

import httpx
from fastapi import FastAPI, File, Header, HTTPException, Query, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse, StreamingResponse

app = FastAPI(title="Smart Adhan YouTube & Cloud OTA Relay", version="2.3.0")

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=False,
    allow_methods=["GET", "POST", "HEAD", "OPTIONS"],
    allow_headers=["*"],
)

TMP_ROOT = Path(tempfile.gettempdir())
COOKIES_PATH = TMP_ROOT / "cookies.txt"
CACHE_DIR = Path(os.environ.get("YT_CACHE_DIR", str(TMP_ROOT / "yt_cache")))
CACHE_DIR.mkdir(parents=True, exist_ok=True)

OTA_PATH = TMP_ROOT / "ota_firmware.bin"
OTA_META_PATH = TMP_ROOT / "ota_firmware.json"
OTA_MAX_BYTES = 2 * 1024 * 1024  # 2 MB max (fits ESP32 1.9 MB OTA partition)
# Optional env-only override key (NO hardcoded fallback key!). Primary auth uses Owner Firebase ID token.
OTA_KEY = os.environ.get("OTA_KEY", "").strip()
FIREBASE_WEB_API_KEY = os.environ.get(
    "FIREBASE_WEB_API_KEY", "AIzaSyBoYNs3ImUxtyTuw9KaqWTKXMuhEz8Hez0"
).strip()
ALLOWED_OWNER_UIDS = {
    uid.strip()
    for uid in os.environ.get("ALLOWED_OWNER_UIDS", "y8BUSLk6XgUuQP6BrzXxCSgFCSm1").split(",")
    if uid.strip()
}

MAX_CACHE_FILES = 3
MAX_CACHE_BYTES = 50 * 1024 * 1024   # 50 MB cap (safe on Render 512 MB Free Tier tmpfs)
MAX_CACHE_DURATION_SEC = 20 * 60     # 20 minutes; longer videos fall back to buffered streaming
ACTIVE_PROTECT_SEC = 600             # Protect recently served MP3s (10 min) from eviction while playing
VIDEO_ID_RE = re.compile(r"^[0-9A-Za-z_-]{11}$")

YT_HOSTS = {
    "youtube.com",
    "www.youtube.com",
    "m.youtube.com",
    "music.youtube.com",
    "youtu.be",
    "www.youtu.be",
}

BOT_ERROR_MARKERS = (
    "sign in to confirm",
    "not a bot",
    "login_required",
    "confirm your age",
    "cookies",
    "http error 403",
    "bot",
)

# Per-video locks so concurrent /prepare calls don't double-transcode
_PREPARE_LOCKS: dict[str, asyncio.Lock] = {}


def get_video_lock(video_id: str) -> asyncio.Lock:
    lock = _PREPARE_LOCKS.get(video_id)
    if lock is None:
        lock = asyncio.Lock()
        _PREPARE_LOCKS[video_id] = lock
    return lock


def init_cookies() -> Optional[Path]:
    """Decode optional base64 Netscape cookies from YT_COOKIES_B64 env var."""
    b64 = os.environ.get("YT_COOKIES_B64", "").strip()
    if not b64:
        return None
    try:
        raw = base64.b64decode(b64)
        COOKIES_PATH.write_bytes(raw)
        return COOKIES_PATH
    except Exception as exc:
        print(f"[WARN] Failed to decode YT_COOKIES_B64: {exc}")
        return None


ACTIVE_COOKIES: Optional[Path] = init_cookies()


def validate_youtube_url(url: str) -> str:
    url = url.strip()
    parsed = urlparse(url)
    if parsed.scheme not in ("http", "https"):
        raise HTTPException(status_code=400, detail="URL must start with http:// or https://")
    host = (parsed.hostname or "").lower()
    if host not in YT_HOSTS:
        raise HTTPException(status_code=400, detail="Only YouTube URLs (youtube.com / youtu.be) are supported")
    return url


def extract_video_id(url: str) -> Optional[str]:
    """Extract clean 11-char YouTube video ID, ignoring playlist/mix (?list=RD..., &index=...) params."""
    raw = (url or "").strip()
    if VIDEO_ID_RE.match(raw):
        return raw
    try:
        parsed = urlparse(raw)
        host = (parsed.hostname or "").lower()
        path_parts = [p for p in (parsed.path or "").split("/") if p]
        if host in ("youtu.be", "www.youtu.be") and path_parts:
            cand = path_parts[0]
            if VIDEO_ID_RE.match(cand):
                return cand
        qs = parse_qs(parsed.query or "")
        for v in qs.get("v", []):
            if VIDEO_ID_RE.match(v):
                return v
        if len(path_parts) >= 2 and path_parts[0] in ("shorts", "embed", "live", "v"):
            cand = path_parts[1]
            if VIDEO_ID_RE.match(cand):
                return cand
    except Exception:
        pass

    patterns = [
        r"(?:[?&]v=)([0-9A-Za-z_-]{11})(?:[&?#]|$)",
        r"youtu\.be/([0-9A-Za-z_-]{11})(?:[&?#/]|$)",
        r"(?:shorts|embed|live)/([0-9A-Za-z_-]{11})(?:[&?#/]|$)",
    ]
    for pat in patterns:
        m = re.search(pat, raw)
        if m:
            return m.group(1)
    return None


def canonicalize_youtube_url(url: str) -> tuple[str, Optional[str]]:
    """Validate YouTube URL and strip playlist/mix parameters into a clean watch?v=<id> URL."""
    validated = validate_youtube_url(url)
    vid = extract_video_id(validated)
    if vid and VIDEO_ID_RE.match(vid):
        return f"https://www.youtube.com/watch?v={vid}", vid
    return validated, None


def build_ytdlp_cmd(strategy: str) -> list[str]:
    """Build yt-dlp base command for a specific client strategy ('cookies' or 'cookieless')."""
    cmd = [
        "yt-dlp",
        "--no-playlist",
        "--quiet",
        "--no-warnings",
        "--js-runtimes",
        "deno",
        "--js-runtimes",
        "node",
        "--remote-components",
        "ejs:github",
    ]
    if strategy == "cookies" and ACTIVE_COOKIES and ACTIVE_COOKIES.exists():
        # Cookie-compatible clients (android_vr skips cookies)
        cmd.extend([
            "--extractor-args",
            "youtube:player_client=web_safari,default,-ios_downgraded",
            "--cookies",
            str(ACTIVE_COOKIES),
        ])
    elif strategy == "cookieless_web":
        cmd.extend([
            "--extractor-args",
            "youtube:player_client=web_safari,default",
        ])
    else:
        # Cookie-less mobile/TV clients (often bypass bot-check even when web cookies are stale)
        cmd.extend([
            "--extractor-args",
            "youtube:player_client=android_vr,ios,tv_embedded",
        ])
    return cmd


def ordered_strategies(preferred: Optional[str] = None) -> list[str]:
    has_cookies = bool(ACTIVE_COOKIES and ACTIVE_COOKIES.exists())
    order = ["cookies", "cookieless"] if has_cookies else ["cookieless", "cookieless_web"]
    if preferred and preferred in order:
        order = [preferred] + [s for s in order if s != preferred]
    return order


def base_ytdlp_cmd() -> list[str]:
    return build_ytdlp_cmd(ordered_strategies()[0])


def summarize_ytdlp_error(stderr_text: str) -> str:
    lines = [ln.strip() for ln in (stderr_text or "").splitlines() if ln.strip()]
    for ln in reversed(lines):
        if "ERROR:" in ln:
            return ln[:240]
    return (lines[-1][:240] if lines else "")


def is_bot_check_error(stderr_text: str) -> bool:
    low = stderr_text.lower()
    return any(marker in low for marker in BOT_ERROR_MARKERS)


def raise_ytdlp_http_error(
    stderr_text: str,
    fallback: str = "Failed to extract YouTube audio",
    strategies_tried: Optional[list[str]] = None,
):
    cleaned = summarize_ytdlp_error(stderr_text) or (stderr_text or "").strip()[:240] or fallback
    cookies_loaded = bool(ACTIVE_COOKIES and ACTIVE_COOKIES.exists())
    tried = strategies_tried or []
    print(f"[yt-dlp ERROR] tried={tried} cookies={cookies_loaded} err={cleaned}", flush=True)
    if is_bot_check_error(cleaned):
        hint = (
            "YouTube rejected the loaded YT_COOKIES_B64 (stale/rotated cookies or Render US IP block) "
            "and cookieless android_vr/ios fallback also failed. Export fresh YouTube cookies from a new Incognito sign-in and update YT_COOKIES_B64 in Render."
            if cookies_loaded
            else "YouTube bot-check blocked this Render server IP. Export YouTube cookies as base64 and set YT_COOKIES_B64 in Render Environment Variables."
        )
        raise HTTPException(
            status_code=403,
            detail={
                "code": "YT_BOT_CHECK",
                "needsCookies": True,
                "cookiesLoaded": cookies_loaded,
                "proxyVersion": "2.3.0",
                "strategiesTried": tried,
                "message": cleaned,
                "hint": hint,
            },
        )
    raise HTTPException(
        status_code=502,
        detail={
            "code": "YTDLP_ERROR",
            "needsCookies": False,
            "cookiesLoaded": cookies_loaded,
            "proxyVersion": "2.2.2",
            "strategiesTried": tried,
            "message": cleaned,
        },
    )


def cache_mp3_path(video_id: str) -> Path:
    return CACHE_DIR / f"{video_id}.mp3"


def cache_meta_path(video_id: str) -> Path:
    return CACHE_DIR / f"{video_id}.json"


def touch_cache_file(path: Path) -> None:
    try:
        now = time.time()
        os.utime(path, (now, now))
    except OSError:
        pass


def get_cache_stats() -> tuple[int, int]:
    files = [p for p in CACHE_DIR.glob("*.mp3") if not p.name.endswith(".tmp.mp3")]
    total = 0
    for p in files:
        try:
            total += p.stat().st_size
        except OSError:
            pass
    return len(files), total


def enforce_cache_limits(
    exclude_id: Optional[str] = None,
    max_files: int = MAX_CACHE_FILES,
    max_bytes: int = MAX_CACHE_BYTES,
) -> None:
    """Keep /tmp/yt_cache lean on Render 512 MB Free Tier (LRU, protecting active streams)."""
    mp3s = []
    now = time.time()
    for p in CACHE_DIR.glob("*.mp3"):
        if p.name.endswith(".tmp.mp3"):
            # Clean stale abandoned tmp files older than 3 minutes
            try:
                if now - p.stat().st_mtime > 180:
                    p.unlink(missing_ok=True)
            except OSError:
                pass
            continue
        try:
            st = p.stat()
            mp3s.append((st.st_mtime, st.st_size, p))
        except OSError:
            continue

    # Oldest first
    mp3s.sort(key=lambda item: item[0])
    total_bytes = sum(item[1] for item in mp3s)
    count = len(mp3s)

    # Pass 1: Evict files that are NOT actively playing (older than ACTIVE_PROTECT_SEC)
    # Pass 2: If still strictly over max_bytes, evict oldest remaining (except exclude_id)
    for respect_active in (True, False):
        if count <= max_files and total_bytes <= max_bytes:
            break
        remaining = []
        for mtime, size, path in mp3s:
            vid = path.stem
            if count <= max_files and total_bytes <= max_bytes:
                remaining.append((mtime, size, path))
                continue
            if exclude_id and vid == exclude_id:
                remaining.append((mtime, size, path))
                continue
            if respect_active and (now - mtime) < ACTIVE_PROTECT_SEC:
                remaining.append((mtime, size, path))
                continue
            try:
                path.unlink(missing_ok=True)
                cache_meta_path(vid).unlink(missing_ok=True)
                total_bytes -= size
                count -= 1
            except OSError:
                remaining.append((mtime, size, path))
        mp3s = remaining


async def fetch_oembed_meta(clean_url: str, vid: Optional[str]) -> Optional[dict]:
    try:
        async with httpx.AsyncClient(timeout=6.0, follow_redirects=True) as client:
            r = await client.get(
                "https://www.youtube.com/oembed",
                params={"url": clean_url, "format": "json"},
            )
            if r.status_code == 200:
                data = r.json()
                thumb = data.get("thumbnail_url") or (
                    f"https://i.ytimg.com/vi/{vid}/hqdefault.jpg" if vid else ""
                )
                return {
                    "title": data.get("title", "YouTube Audio"),
                    "author": data.get("author_name", "YouTube"),
                    "thumbnail": thumb,
                    "videoId": vid or "",
                    "url": clean_url,
                }
    except Exception:
        pass
    return None


async def probe_video_metadata(clean_url: str, vid: str) -> dict:
    """Probe duration, live flag, title, and uploader via yt-dlp with automatic client fallback."""
    tried: list[str] = []
    last_err = ""
    for strat in ordered_strategies():
        tried.append(strat)
        cmd = build_ytdlp_cmd(strat) + [
            "--skip-download",
            "--print",
            "%(duration)s\n%(is_live)s\n%(title)s\n%(uploader)s\n%(thumbnail)s",
            clean_url,
        ]
        proc = await asyncio.create_subprocess_exec(
            *cmd, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE
        )
        try:
            stdout, stderr = await asyncio.wait_for(proc.communicate(), timeout=25.0)
        except asyncio.TimeoutError:
            proc.kill()
            last_err = f"Timed out probing YouTube video ({strat})"
            continue

        if proc.returncode == 0:
            lines = stdout.decode("utf-8", errors="replace").splitlines()
            raw_dur = lines[0].strip() if len(lines) > 0 else ""
            raw_live = lines[1].strip().lower() if len(lines) > 1 else "false"
            title = lines[2].strip() if len(lines) > 2 and lines[2].strip() else "YouTube Audio"
            author = lines[3].strip() if len(lines) > 3 and lines[3].strip() else "YouTube"
            thumb = (
                lines[4].strip()
                if len(lines) > 4 and lines[4].strip() and lines[4].strip() != "NA"
                else f"https://i.ytimg.com/vi/{vid}/hqdefault.jpg"
            )
            duration_sec = 0
            try:
                if raw_dur and raw_dur != "NA":
                    duration_sec = int(float(raw_dur))
            except ValueError:
                duration_sec = 0

            return {
                "durationSec": duration_sec,
                "isLive": raw_live in ("true", "1", "yes"),
                "title": title,
                "author": author,
                "thumbnail": thumb,
                "strategy": strat,
            }

        last_err = stderr.decode("utf-8", errors="replace").strip()
        print(f"[yt-dlp probe fallback] strategy={strat} failed: {summarize_ytdlp_error(last_err)}", flush=True)

    raise_ytdlp_http_error(last_err, "Failed to inspect YouTube video", strategies_tried=tried)


def _transcode_single_sync(clean_url: str, tmp_path: Path, strategy: str) -> tuple[bool, str]:
    """Download best audio/stream via yt-dlp and transcode to lightweight 64kbps 44.1kHz mono CBR MP3."""
    yt_cmd = build_ytdlp_cmd(strategy) + [
        "-f",
        "bestaudio/best/b",
        "--no-part",
        "-o",
        "-",
        clean_url,
    ]
    ff_cmd = [
        "ffmpeg",
        "-y",
        "-hide_banner",
        "-loglevel",
        "error",
        "-threads",
        "1",
        "-i",
        "pipe:0",
        "-vn",
        "-ar",
        "44100",
        "-ac",
        "1",
        "-b:a",
        "64k",
        "-f",
        "mp3",
        "-write_xing",
        "0",
        str(tmp_path),
    ]

    yt_proc = subprocess.Popen(
        yt_cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    ff_proc = subprocess.Popen(
        ff_cmd,
        stdin=yt_proc.stdout,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
    )
    if yt_proc.stdout:
        yt_proc.stdout.close()

    try:
        _, ff_err = ff_proc.communicate(timeout=85)
        yt_err = yt_proc.stderr.read() if yt_proc.stderr else b""
        yt_rc = yt_proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        for p in (ff_proc, yt_proc):
            try:
                p.kill()
            except Exception:
                pass
        return False, f"Transcode timed out after 85s ({strategy})"

    if ff_proc.returncode != 0 or yt_rc != 0 or not tmp_path.exists() or tmp_path.stat().st_size < 1024:
        err_text = (
            yt_err.decode("utf-8", errors="replace").strip()
            or ff_err.decode("utf-8", errors="replace").strip()
            or "Failed to transcode audio"
        )
        return False, err_text
    return True, ""


def _transcode_to_mp3_sync(
    clean_url: str, tmp_path: Path, preferred_strategy: Optional[str] = None
) -> tuple[bool, str, list[str]]:
    tried: list[str] = []
    last_err = ""
    for strat in ordered_strategies(preferred_strategy):
        tried.append(strat)
        tmp_path.unlink(missing_ok=True)
        ok, err_text = _transcode_single_sync(clean_url, tmp_path, strat)
        if ok:
            return True, "", tried
        last_err = err_text
        print(f"[yt-dlp transcode fallback] strategy={strat} failed: {summarize_ytdlp_error(err_text)}", flush=True)
    return False, last_err, tried


def _read_cached_meta(video_id: str) -> dict:
    mpath = cache_meta_path(video_id)
    if mpath.exists():
        try:
            return json.loads(mpath.read_text(encoding="utf-8"))
        except Exception:
            pass
    return {}


def _detect_ytdlp_version() -> str:
    try:
        import yt_dlp  # type: ignore
        return str(getattr(yt_dlp.version, "__version__", "unknown"))
    except Exception:
        try:
            return subprocess.check_output(["yt-dlp", "--version"], text=True, timeout=10).strip()
        except Exception:
            return "unknown"


def _detect_js_runtimes() -> list[str]:
    found = []
    for bin_name in ("deno", "node"):
        try:
            subprocess.check_output([bin_name, "--version"], text=True, timeout=3)
            found.append(bin_name)
        except Exception:
            pass
    return found


YTDLP_VERSION: str = _detect_ytdlp_version()
JS_RUNTIMES: list[str] = _detect_js_runtimes()


@app.get("/health")
async def health():
    cached_count, cached_bytes = get_cache_stats()
    return {
        "status": "ok",
        "version": "2.3.0",
        "ytDlpVersion": YTDLP_VERSION,
        "jsRuntimes": JS_RUNTIMES,
        "service": "smart-adhan-yt-proxy",
        "cookiesLoaded": bool(ACTIVE_COOKIES and ACTIVE_COOKIES.exists()),
        "cachedFiles": cached_count,
        "cacheSizeMB": round(cached_bytes / (1024 * 1024), 2),
        "otaReady": OTA_PATH.exists(),
    }


async def verify_owner_ota_auth(
    authorization: Optional[str],
    x_ota_key: Optional[str],
) -> str:
    """Verify Owner Firebase Auth Bearer ID token via Google Identity Toolkit (or optional env-only OTA_KEY)."""
    auth_hdr = (authorization or "").strip()
    if auth_hdr.lower().startswith("bearer "):
        id_token = auth_hdr[7:].strip()
        if not id_token or not FIREBASE_WEB_API_KEY:
            raise HTTPException(status_code=401, detail="Missing Firebase ID token")
        try:
            async with httpx.AsyncClient(timeout=8.0) as client:
                resp = await client.post(
                    f"https://identitytoolkit.googleapis.com/v1/accounts:lookup?key={FIREBASE_WEB_API_KEY}",
                    json={"idToken": id_token},
                )
        except httpx.HTTPError as exc:
            raise HTTPException(status_code=502, detail=f"Firebase token verification unreachable: {exc}") from exc

        if resp.status_code != 200:
            raise HTTPException(status_code=401, detail="Invalid or expired Firebase ID token")

        users = (resp.json() or {}).get("users") or []
        uid = str((users[0] if users else {}).get("localId") or "").strip()
        if not uid or not any(hmac.compare_digest(uid, allowed) for allowed in ALLOWED_OWNER_UIDS):
            raise HTTPException(status_code=403, detail="Authenticated user is not an authorized station owner")
        return f"firebase:{uid}"

    provided_key = (x_ota_key or "").strip()
    if OTA_KEY and provided_key and hmac.compare_digest(provided_key, OTA_KEY):
        return "env:ota_key"

    raise HTTPException(
        status_code=401,
        detail="Owner Firebase Bearer token required for OTA upload",
    )


@app.post("/ota/upload")
async def ota_upload(
    file: UploadFile = File(...),
    authorization: Optional[str] = Header(default=None, alias="Authorization"),
    x_ota_key: Optional[str] = Header(default=None, alias="x-ota-key"),
):
    await verify_owner_ota_auth(authorization, x_ota_key)

    data = await file.read(OTA_MAX_BYTES + 1)
    if not data:
        raise HTTPException(status_code=400, detail="Empty firmware file")
    if len(data) > OTA_MAX_BYTES:
        raise HTTPException(status_code=413, detail=f"Firmware exceeds {OTA_MAX_BYTES // (1024 * 1024)} MB limit")
    if data[0] != 0xE9:
        raise HTTPException(
            status_code=400,
            detail="Invalid ESP32 firmware binary (first byte must be 0xE9; select firmware.bin)",
        )

    sha256 = hashlib.sha256(data).hexdigest()
    tmp_ota = TMP_ROOT / "ota_firmware.tmp.bin"
    tmp_ota.write_bytes(data)
    os.replace(tmp_ota, OTA_PATH)

    uploaded_at = int(time.time())
    meta = {
        "filename": file.filename or "firmware.bin",
        "sizeBytes": len(data),
        "sha256": sha256,
        "uploadedAt": uploaded_at,
    }
    try:
        OTA_META_PATH.write_text(json.dumps(meta), encoding="utf-8")
    except OSError:
        pass

    return {
        "status": "ok",
        "path": "/ota/firmware.bin",
        **meta,
    }


@app.get("/ota/firmware.bin")
@app.head("/ota/firmware.bin")
async def ota_download():
    if not OTA_PATH.exists():
        raise HTTPException(status_code=404, detail="No OTA firmware uploaded yet")
    return FileResponse(
        path=OTA_PATH,
        media_type="application/octet-stream",
        filename="firmware.bin",
        headers={
            "Accept-Ranges": "bytes",
            "Cache-Control": "no-store",
            "X-Content-Type-Options": "nosniff",
        },
    )


@app.get("/info")
async def info(url: str = Query(..., description="YouTube video URL")):
    clean_url, vid = canonicalize_youtube_url(url)

    # Fast path: YouTube oEmbed (~150ms, works reliably on datacenter IPs)
    oembed = await fetch_oembed_meta(clean_url, vid)
    if oembed:
        return oembed

    # Fallback: yt-dlp metadata extraction
    meta = await probe_video_metadata(clean_url, vid or "")
    return {
        "title": meta["title"],
        "author": meta["author"],
        "thumbnail": meta["thumbnail"],
        "videoId": vid or "",
        "url": clean_url,
    }


async def _handle_prepare(url: str) -> dict:
    clean_url, vid = canonicalize_youtube_url(url)
    if not vid or not VIDEO_ID_RE.match(vid):
        raise HTTPException(status_code=400, detail="Could not extract a valid 11-character YouTube video ID")

    target_mp3 = cache_mp3_path(vid)
    lock = get_video_lock(vid)

    async with lock:
        # 1. Instant cache hit!
        if target_mp3.exists() and target_mp3.stat().st_size > 1024:
            touch_cache_file(target_mp3)
            size_bytes = target_mp3.stat().st_size
            meta = _read_cached_meta(vid)
            if not meta.get("title"):
                oembed = await fetch_oembed_meta(clean_url, vid)
                if oembed:
                    meta.update(oembed)
            dur = int(meta.get("durationSec") or meta.get("duration") or round(size_bytes / 8000.0))
            return {
                "status": "ready",
                "mode": "cached",
                "videoId": vid,
                "audioPath": f"/audio/{vid}.mp3",
                "sizeBytes": size_bytes,
                "duration": dur,
                "durationSec": dur,
                "title": meta.get("title", "YouTube Audio"),
                "author": meta.get("author", "YouTube"),
                "thumbnail": meta.get("thumbnail", f"https://i.ytimg.com/vi/{vid}/hqdefault.jpg"),
            }

        # 2. Probe duration & metadata before downloading
        meta = await probe_video_metadata(clean_url, vid)
        duration_sec = int(meta["durationSec"] or 0)
        is_live = meta["isLive"]

        # 3. Long videos (>20 min) or live streams -> fall back to clean buffered streaming
        if is_live or (duration_sec > MAX_CACHE_DURATION_SEC):
            return {
                "status": "ready",
                "mode": "stream",
                "videoId": vid,
                "audioPath": f"/stream?url={quote(clean_url, safe='')}",
                "sizeBytes": 0,
                "duration": 0 if is_live else duration_sec,
                "durationSec": 0 if is_live else duration_sec,
                "isLive": is_live,
                "title": meta["title"],
                "author": meta["author"],
                "thumbnail": meta["thumbnail"],
            }

        # 4. Evict old cached MP3s BEFORE transcoding so Render 512 MB RAM/disk never fills up
        enforce_cache_limits(
            exclude_id=vid,
            max_files=max(1, MAX_CACHE_FILES - 1),
            max_bytes=int(MAX_CACHE_BYTES * 0.7),
        )

        # 5. Download & transcode cleanly to /tmp/yt_cache/<id>.mp3 (trying winning probe strategy first)
        tmp_mp3 = CACHE_DIR / f"{vid}.tmp.mp3"
        tmp_mp3.unlink(missing_ok=True)
        ok, err_text, tried = await asyncio.to_thread(
            _transcode_to_mp3_sync, clean_url, tmp_mp3, meta.get("strategy")
        )
        if not ok:
            tmp_mp3.unlink(missing_ok=True)
            raise_ytdlp_http_error(err_text, "Failed to prepare MP3 audio", strategies_tried=tried)

        os.replace(tmp_mp3, target_mp3)
        touch_cache_file(target_mp3)
        size_bytes = target_mp3.stat().st_size
        if duration_sec <= 0:
            duration_sec = max(1, int(round(size_bytes / 8000.0)))
        meta["durationSec"] = duration_sec
        meta["duration"] = duration_sec
        try:
            cache_meta_path(vid).write_text(json.dumps(meta), encoding="utf-8")
        except OSError:
            pass
        enforce_cache_limits(exclude_id=vid)

        return {
            "status": "ready",
            "mode": "cached",
            "videoId": vid,
            "audioPath": f"/audio/{vid}.mp3",
            "sizeBytes": size_bytes,
            "duration": duration_sec,
            "durationSec": duration_sec,
            "title": meta["title"],
            "author": meta["author"],
            "thumbnail": meta["thumbnail"],
        }


@app.get("/prepare")
@app.post("/prepare")
async def prepare(url: str = Query(..., description="YouTube video URL to prepare as cached MP3")):
    return await _handle_prepare(url)


@app.get("/audio/{video_id}.mp3")
@app.head("/audio/{video_id}.mp3")
async def serve_audio(video_id: str):
    if not VIDEO_ID_RE.match(video_id):
        raise HTTPException(status_code=400, detail="Invalid video ID")
    target = cache_mp3_path(video_id)
    if not target.exists():
        raise HTTPException(status_code=404, detail="Cached MP3 not found; call /prepare first")
    touch_cache_file(target)
    return FileResponse(
        path=target,
        media_type="audio/mpeg",
        filename=f"{video_id}.mp3",
        headers={
            "Accept-Ranges": "bytes",
            "Cache-Control": "public, max-age=3600",
            "X-Content-Type-Options": "nosniff",
        },
    )


@app.get("/stream")
async def stream(url: str = Query(..., description="YouTube video URL to stream as 64kbps MP3")):
    clean_url, vid = canonicalize_youtube_url(url)

    # Serve cached file directly with exact Content-Length & Range support if already prepared
    if vid and VIDEO_ID_RE.match(vid):
        cached = cache_mp3_path(vid)
        if cached.exists() and cached.stat().st_size > 1024:
            touch_cache_file(cached)
            return FileResponse(
                path=cached,
                media_type="audio/mpeg",
                filename=f"{vid}.mp3",
                headers={
                    "Accept-Ranges": "bytes",
                    "Cache-Control": "public, max-age=3600",
                    "X-Content-Type-Options": "nosniff",
                },
            )

    # Buffered streaming fallback for long (>20m) or live videos (lightweight single-thread mono 64k MP3)
    yt_cmd = base_ytdlp_cmd() + [
        "-f",
        "bestaudio/best/b",
        "--no-part",
        "-o",
        "-",
        clean_url,
    ]
    ff_cmd = [
        "ffmpeg",
        "-hide_banner",
        "-loglevel",
        "error",
        "-threads",
        "1",
        "-i",
        "pipe:0",
        "-vn",
        "-ar",
        "44100",
        "-ac",
        "1",
        "-b:a",
        "64k",
        "-f",
        "mp3",
        "-write_xing",
        "0",
        "pipe:1",
    ]

    yt_proc = subprocess.Popen(
        yt_cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        bufsize=65536,
    )
    ff_proc = subprocess.Popen(
        ff_cmd,
        stdin=yt_proc.stdout,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        bufsize=65536,
    )
    if yt_proc.stdout:
        yt_proc.stdout.close()

    def iter_mp3():
        try:
            assert ff_proc.stdout is not None
            while True:
                chunk = ff_proc.stdout.read(16384)
                if not chunk:
                    break
                yield chunk
        finally:
            for proc in (ff_proc, yt_proc):
                try:
                    if proc.poll() is None:
                        proc.terminate()
                        proc.wait(timeout=2)
                except Exception:
                    try:
                        proc.kill()
                    except Exception:
                        pass

    return StreamingResponse(
        iter_mp3(),
        media_type="audio/mpeg",
        headers={
            "Cache-Control": "no-store",
            "X-Content-Type-Options": "nosniff",
        },
    )
