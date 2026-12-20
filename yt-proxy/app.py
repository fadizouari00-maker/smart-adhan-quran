import asyncio
import base64
import os
import re
import subprocess
from pathlib import Path
from typing import Optional
from urllib.parse import urlparse

import httpx
from fastapi import FastAPI, HTTPException, Query
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import StreamingResponse

app = FastAPI(title="Smart Adhan YouTube-to-MP3 Relay", version="1.0.0")

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=False,
    allow_methods=["GET", "OPTIONS"],
    allow_headers=["*"],
)

COOKIES_PATH = Path("/tmp/cookies.txt")
YT_HOSTS = {
    "youtube.com",
    "www.youtube.com",
    "m.youtube.com",
    "music.youtube.com",
    "youtu.be",
    "www.youtu.be",
}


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
    patterns = [
        r"(?:v=|/)([0-9A-Za-z_-]{11})(?:[&?/]|$)",
        r"youtu\.be/([0-9A-Za-z_-]{11})",
        r"shorts/([0-9A-Za-z_-]{11})",
    ]
    for pat in patterns:
        m = re.search(pat, url)
        if m:
            return m.group(1)
    return None


def base_ytdlp_cmd() -> list[str]:
    cmd = [
        "yt-dlp",
        "--no-playlist",
        "--no-warnings",
        "--quiet",
    ]
    if ACTIVE_COOKIES and ACTIVE_COOKIES.exists():
        cmd.extend(["--cookies", str(ACTIVE_COOKIES)])
    return cmd


@app.get("/health")
async def health():
    return {
        "status": "ok",
        "service": "smart-adhan-yt-proxy",
        "cookiesLoaded": bool(ACTIVE_COOKIES and ACTIVE_COOKIES.exists()),
    }


@app.get("/info")
async def info(url: str = Query(..., description="YouTube video URL")):
    clean_url = validate_youtube_url(url)
    vid = extract_video_id(clean_url)

    # Fast path: YouTube oEmbed (~150ms, works reliably on datacenter IPs)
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

    # Fallback: yt-dlp metadata extraction
    cmd = base_ytdlp_cmd() + ["--print", "%(title)s\n%(uploader)s\n%(thumbnail)s", clean_url]
    proc = await asyncio.create_subprocess_exec(
        *cmd, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE
    )
    stdout, stderr = await proc.communicate()
    if proc.returncode != 0:
        err_msg = stderr.decode("utf-8", errors="replace").strip() or "Failed to fetch video info"
        raise HTTPException(status_code=502, detail=err_msg[:220])

    lines = stdout.decode("utf-8", errors="replace").splitlines()
    return {
        "title": lines[0] if len(lines) > 0 else "YouTube Audio",
        "author": lines[1] if len(lines) > 1 else "YouTube",
        "thumbnail": lines[2] if len(lines) > 2 else (f"https://i.ytimg.com/vi/{vid}/hqdefault.jpg" if vid else ""),
        "videoId": vid or "",
        "url": clean_url,
    }


@app.get("/stream")
async def stream(url: str = Query(..., description="YouTube video URL to transcode to 64kbps MP3")):
    clean_url = validate_youtube_url(url)

    # Pipe best audio from yt-dlp directly into ffmpeg -> live 64kbps 44.1kHz stereo MP3
    yt_cmd = base_ytdlp_cmd() + [
        "-f", "bestaudio/best",
        "--no-part",
        "-o", "-",
        clean_url,
    ]
    ff_cmd = [
        "ffmpeg",
        "-hide_banner",
        "-loglevel", "error",
        "-i", "pipe:0",
        "-vn",
        "-ar", "44100",
        "-ac", "2",
        "-b:a", "64k",
        "-f", "mp3",
        "-write_xing", "0",
        "pipe:1",
    ]

    yt_proc = subprocess.Popen(
        yt_cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
    )
    ff_proc = subprocess.Popen(
        ff_cmd,
        stdin=yt_proc.stdout,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
    )
    # Allow yt_proc to receive SIGPIPE if ffmpeg exits early
    if yt_proc.stdout:
        yt_proc.stdout.close()

    def iter_mp3():
        try:
            assert ff_proc.stdout is not None
            while True:
                chunk = ff_proc.stdout.read(4096)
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
