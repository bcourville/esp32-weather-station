#!/usr/bin/env python3
"""Render OpenSnow powder forecasts for the station's 800x400 JPEG view."""

import argparse
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, HTTPServer
from io import BytesIO
import json
import math
import os
import re
from urllib.error import HTTPError
from urllib.parse import parse_qs, urlencode, urlsplit
from urllib.request import HTTPRedirectHandler, build_opener

from PIL import Image, ImageDraw, ImageFont
import qrcode


RESORTS = {
    "monarch": "Monarch",
    "breckenridge": "Breckenridge",
    "keystone": "Keystone",
    "crestedbutte": "Crested Butte",
    "telluride": "Telluride",
}
UNITS = {"imperial": "in", "metric": "cm"}
BACKGROUND = "#10151b"
PANEL = "#202f3b"
WHITE = "#f1f6fa"
MUTED = "#b9c8d3"
AQUA = "#8ad8ed"


class NoRedirects(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


def download(url):
    with build_opener(NoRedirects).open(url, timeout=4) as response:
        body = response.read(512 * 1024 + 1)
    if len(body) > 512 * 1024:
        raise ValueError("OpenSnow response exceeds the size limit")
    return body


def opensnow_url(url):
    parts = urlsplit(url)
    host = parts.hostname or ""
    if (
        parts.scheme not in {"http", "https"}
        or parts.netloc != host
        or not (host == "opensnow.com" or host.endswith(".opensnow.com"))
    ):
        raise ValueError("Unexpected OpenSnow attribution URL")
    return parts._replace(scheme="https").geturl()


def snowfall(period, unit):
    def amount(field):
        value = period.get(field)
        if type(value) in {int, float} and 0 <= value < 10000:
            return value
        return None

    low = amount("precip_snow_min")
    high = amount("precip_snow_max")
    if low is not None and high is not None and low <= high:
        if f"{low:.1f}" == f"{high:.1f}":
            return f"{high:.1f} {unit}"
        return f"{low:.1f}-{high:.1f} {unit}"
    estimate = amount("precip_snow")
    return None if estimate is None else f"{estimate:.1f} {unit}"


def render_card(slug, units, forecast, logo):
    unit = UNITS[units]
    days = [
        (day["display_at_local_label"], snowfall(day, unit))
        for day in (forecast.get("forecast_snow_daily") or [])[:5]
        if isinstance(day, dict) and day.get("display_at_local_label")
    ]
    summary = next(
        (snowfall(period, unit) for period in (forecast.get("forecast_snow_summary") or [])
         if isinstance(period, dict)),
        None,
    )
    if summary is None and not any(total is not None for _, total in days):
        raise ValueError("OpenSnow response has no snowfall amounts")

    attribution = forecast["attribution"]
    link = opensnow_url(
        attribution.get("link_url") or f"https://opensnow.com/location/{slug}/snow-summary"
    )
    image = Image.new("RGB", (800, 400), BACKGROUND)
    draw = ImageDraw.Draw(image)

    def write(x, y, label, size, color=WHITE, anchor="lt"):
        draw.text((x, y), label, fill=color, font=ImageFont.load_default(size=size), anchor=anchor)

    write(24, 11, RESORTS[slug], 34)
    credit = attribution.get("description") or "Powered by OpenSnow"
    write(24, 62, credit, 17, MUTED)
    logo.thumbnail((130, 26))
    credit_width = math.ceil(draw.textlength(credit, font=ImageFont.load_default(size=17)))
    image.paste(logo, (37 + credit_width, 55), logo)

    draw.rounded_rectangle((24, 95, 776, 162), radius=8, fill=PANEL)
    write(40, 110, "Next 5 days", 17, AQUA)
    write(40, 134, summary or "Unavailable", 22)
    for i, (day, total) in enumerate(days):
        x = 24 + i * 152
        draw.rounded_rectangle((x, 177, x + 144, 256), radius=8, fill=PANEL)
        write(x + 72, 193, day[:14], 16, AQUA, "mt")
        write(x + 72, 222, total or "--", 18, WHITE, "mt")

    details_label = attribution.get("link_text") or "View Forecast Details"
    write(24, 302, details_label, 22, AQUA)
    write(24, 338, "Scan to open the resort forecast.", 16, MUTED)
    write(24, 369, datetime.now(timezone.utc).strftime("Fetched %H:%M UTC"), 14, MUTED)
    qr = qrcode.QRCode(box_size=1, border=4)
    qr.add_data(link)
    qr_image = qr.make_image().convert("RGB")
    scale = max(1, 134 // qr_image.width)
    qr_size = qr_image.width * scale
    qr_image = qr_image.resize((qr_size, qr_size), Image.Resampling.NEAREST)
    image.paste(qr_image, (776 - qr_image.width, 332 - qr_image.height // 2))

    output = BytesIO()
    image.save(output, "JPEG", quality=94, subsampling=0, progressive=False)
    return output.getvalue()


def fetch_card(slug, units, key):
    query = urlencode({"v": 1, "units": units, "api_key": key})
    forecast = json.loads(download(f"https://api.opensnow.com/forecast/snow-detail/{slug}?{query}"))
    logo_url = opensnow_url(forecast["attribution"]["image_dark_url"])
    with Image.open(BytesIO(download(logo_url))) as logo:
        return render_card(slug, units, forecast, logo.convert("RGBA"))


class ForecastHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        url = urlsplit(self.path)
        if url.path == "/healthz":
            self.send_response(204)
            self.end_headers()
            return
        match = re.fullmatch(r"/forecast/([a-z]+)", url.path)
        if match is None or match[1] not in RESORTS:
            self.send_error(404, "Unknown resort")
            return
        units = parse_qs(url.query).get("units", ["imperial"])[0]
        if units not in UNITS:
            self.send_error(400, "Unknown units")
            return

        try:
            card = fetch_card(match[1], units, self.server.opensnow_key)
        except HTTPError as error:
            self.send_error(502, f"OpenSnow returned HTTP {error.code}")
            return
        except (OSError, ValueError, KeyError, TypeError):
            self.send_error(502, "Could not load the OpenSnow forecast or attribution")
            return

        self.send_response(200)
        self.send_header("Content-Type", "image/jpeg")
        self.send_header("Content-Length", str(len(card)))
        self.end_headers()
        self.wfile.write(card)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1", help="LAN IP address of this host")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    key = os.environ.get("OPENSNOW_API_KEY", "").strip()
    if not key:
        parser.error("Set OPENSNOW_API_KEY to an OpenSnow partner API key")
    with HTTPServer((args.bind, args.port), ForecastHandler) as server:
        server.opensnow_key = key
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
