"""Offline validation of the packaged TV launchers. Uses only the standard library."""

import json
import struct
from html.parser import HTMLParser
from pathlib import Path
from xml.etree import ElementTree

PLATFORMS = Path(__file__).resolve().parent
SITE = "https://telegram-news.top/"
TV_START = SITE + "catalog?zovio=tv"
WIDGET = "{http://www.w3.org/ns/widgets}"
TIZEN = "{http://tizen.org/ns/widgets}"


def check(condition, message):
    if not condition:
        raise SystemExit(message)


class Launcher(HTMLParser):
    def __init__(self):
        super().__init__()
        self.elements = []

    def handle_starttag(self, tag, attrs):
        self.elements.append((tag, dict(attrs)))


def validate_launcher(app, platform):
    start = f"{TV_START}&zovio_platform={platform}&zovio_version=0.1.0"
    page = Launcher()
    page.feed((app / "index.html").read_text(encoding="utf-8"))
    page.close()
    check(all(tag in {"html", "head", "body", "meta", "title", "p", "a"} and
              all(not key.startswith("on") for key in attrs)
              for tag, attrs in page.elements), f"{app}: unexpected launcher element or handler")
    policies = {attrs.get("http-equiv", "").lower(): attrs.get("content")
                for tag, attrs in page.elements if tag == "meta" and "http-equiv" in attrs}
    check(policies == {"content-security-policy": "default-src 'none'; base-uri 'none'; form-action 'none'",
                       "refresh": f"0; url={start}"}, f"{app}: invalid CSP or redirect")
    links = [attrs for tag, attrs in page.elements if tag == "a"]
    check(len(links) == 1 and links[0].get("href") == start and "target" not in links[0],
          f"{app}: fallback link must use the same top-level HTTPS URL")


def validate_icon(path, size):
    header = path.read_bytes()[:24]
    check(header[:16] == b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" and
          struct.unpack(">II", header[16:]) == (size, size), f"{path}: expected {size}×{size} PNG")


def validate_tizen(app):
    root = ElementTree.parse(app / "config.xml").getroot()
    check(root.tag == WIDGET + "widget" and root.get("id") == SITE, "Tizen: invalid widget")
    check(root.findtext(TIZEN + "allow-navigation") == "telegram-news.top" and
          [entry.attrib for entry in root.findall(WIDGET + "access")] ==
          [{"origin": SITE.rstrip("/"), "subdomains": "false"}], "Tizen: invalid navigation policy")
    check(root.find(TIZEN + "profile").get("name") == "tv" and
          root.find(TIZEN + "application").get("id") == "zovioTz001.ZOVIO" and
          root.find(TIZEN + "application").get("package") == "zovioTz001", "Tizen: invalid TV application ID")
    check(root.find(TIZEN + "content") is None and not root.findall(TIZEN + "privilege") and
          root.find(WIDGET + "content").get("src") == "index.html", "Tizen: expected unprivileged local entry point")
    check(root.find(WIDGET + "icon").get("src") == "icon.png", "Tizen: invalid icon path")
    validate_icon(app / "icon.png", 117)
    validate_launcher(app, "tizen")


def validate_webos(app):
    manifest = json.loads((app / "appinfo.json").read_text(encoding="utf-8"))
    check(manifest.get("id") == "app.zovio.webos" and manifest.get("type") == "web" and
          manifest.get("main") == "index.html" and manifest.get("requiredACG") == [],
          "webOS: expected unprivileged local web application")
    for field, filename, size in [("icon", "icon.png", 80), ("largeIcon", "large-icon.png", 130)]:
        check(manifest.get(field) == filename, f"webOS: invalid {field} path")
        validate_icon(app / filename, size)
    validate_launcher(app, "webos")


if __name__ == "__main__":
    validate_tizen(PLATFORMS / "tizen" / "app")
    validate_webos(PLATFORMS / "webos" / "app")
    print("Tizen and webOS launcher source checks passed.")
