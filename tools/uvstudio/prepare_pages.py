#!/usr/bin/env python3
"""Prepare the L4S-branded static UV Studio site from a pinned upstream tree."""
import argparse
import hashlib
import re
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urlsplit

from patch_uvstudio import patch, replace_once

RELEASE = "https://github.com/Iu-yang1/uv-k1-k5v3-firmware-custom-look4sat/releases/latest"

class LocalAssets(HTMLParser):
    def __init__(self, root):
        super().__init__()
        self.root = root

    def handle_starttag(self, tag, attrs):
        for key, value in attrs:
            if key not in ("src", "href") or not value:
                continue
            url = urlsplit(value)
            if url.scheme or url.netloc or not url.path:
                continue
            if url.path.startswith("/"):
                raise ValueError(f"Project Pages requires relative URLs: {value}")
            if not (self.root / url.path).exists():
                raise ValueError(f"Missing local asset: {value}")

def main(root):
    patch(root)
    version = root / "js/studio-version.js"
    version.write_text(replace_once(version.read_text(encoding="utf-8"),
        'window.UVSTUDIO_VERSION = "3.0.0";',
        'window.UVSTUDIO_VERSION = "3.0.0-L4S.2";'), encoding="utf-8")
    html = root / "index.html"
    content = html.read_text(encoding="utf-8")
    content = replace_once(content, '<span class="sb-sub">by F4HWN</span>',
        '<span class="sb-sub">L4S edition · by F4HWN</span>')
    content = replace_once(content, '<div class="topbar-actions">',
        '<div class="topbar-actions">\n'
        f'        <a class="btn" href="{RELEASE}" target="_blank" rel="noopener noreferrer" title="L4S firmware and migration instructions">L4S Release</a>')
    # Do not send this independently hosted fork's flash counts to upstream.
    content = replace_once(content, '<script src="js/studio-flash-counter.js?v=2"></script>', '')
    # Content-derived cache keys, especially for the modified package parser.
    def cache_key(match):
        prefix, filename, suffix = match.groups()
        asset = root / filename
        digest = hashlib.sha256(asset.read_bytes()).hexdigest()[:16]
        return f'{prefix}{filename}?v={digest}{suffix}'
    content = re.sub(r'((?:src|href)=")((?:js|css|locales)/[^"?]+)\?v=[^"]+(")', cache_key, content)
    html.write_text(content, encoding="utf-8")
    LocalAssets(root).feed(content)
    for name in ("LICENSE", "NOTICE", "js/firmware-package.js", "js/flash.js"):
        if not (root / name).is_file():
            raise FileNotFoundError(name)
    assert "const ZONE_SIZE = 0x6000;" in (root / "js/firmware-package.js").read_text()
    (root / ".nojekyll").touch()
    print("L4S site verified: relative assets, 24 KiB parser, versioned URLs, upstream attribution")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("uvstudio", type=Path)
    main(parser.parse_args().uvstudio)
