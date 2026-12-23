#!/usr/bin/env python3
"""Render Open-Meteo powder forecasts for firmware using the older JPEG service."""

import argparse
from datetime import datetime, timedelta
from functools import lru_cache
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
import json
import math
import re
import time
from urllib.error import HTTPError
from urllib.parse import parse_qs, urlencode, urlsplit
from urllib.request import HTTPRedirectHandler, build_opener

from PIL import Image, ImageDraw, ImageFont


RESORTS = {
    "monarch": ("Monarch", 38.5122, -106.3322, 3300),
    "breckenridge": ("Breckenridge", 39.4817, -106.0384, 3000),
    "keystone": ("Keystone", 39.6069, -105.9437, 2900),
    "crestedbutte": ("Crested Butte", 38.8991, -106.9656, 2800),
    "telluride": ("Telluride", 37.9306, -107.8483, 2900),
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
        raise ValueError("Open-Meteo response exceeds the size limit")
    return body


def ski_days(forecast):
    """The 24 snowfall intervals per local ski day end at 6 PM."""
    if forecast["hourly_units"]["snowfall"] != "cm":
        raise ValueError("Unexpected snowfall unit")
    model_time = datetime.fromisoformat(forecast["current"]["time"])
    today = model_time.replace(hour=0, minute=0, second=0, microsecond=0)
    hourly = forecast["hourly"]
    amounts = dict(zip(hourly["time"], hourly["snowfall"], strict=True))
    days = []
    for day in range(5):
        end = today + timedelta(days=day, hours=18)
        values = [
            amounts.get((end - timedelta(hours=hours)).isoformat(timespec="minutes"))
            for hours in range(23, -1, -1)
        ]
        complete = all(type(value) in {int, float} and math.isfinite(value) and value >= 0 for value in values)
        days.append((end.strftime("%m/%d"), sum(values) if complete else None))
    if not any(total is not None for _, total in days):
        raise ValueError("Open-Meteo response has no complete ski day")
    return days, model_time


def format_amount(cm, units):
    if cm is None:
        return "--"
    value = cm / 2.54 if units == "imperial" else cm
    return f"{value:.1f} {UNITS[units]}"


def render_card(slug, units, forecast):
    days, model_time = ski_days(forecast)
    summary = sum(total for _, total in days) if all(total is not None for _, total in days) else None
    image = Image.new("RGB", (800, 400), BACKGROUND)
    draw = ImageDraw.Draw(image)

    def write(x, y, label, size, color=WHITE, anchor="lt"):
        draw.text((x, y), label, fill=color, font=ImageFont.load_default(size=size), anchor=anchor)

    write(24, 11, RESORTS[slug][0], 34)
    write(24, 62, "Forecast by Open-Meteo", 17, MUTED)

    draw.rounded_rectangle((24, 95, 776, 162), radius=8, fill=PANEL)
    write(40, 110, "5 ski days", 17, AQUA)
    write(40, 134, format_amount(summary, units), 22)
    for i, (day, total) in enumerate(days):
        x = 24 + i * 152
        draw.rounded_rectangle((x, 177, x + 144, 256), radius=8, fill=PANEL)
        write(x + 72, 193, "Today " + day if i == 0 else day, 16, AQUA, "mt")
        write(x + 72, 222, format_amount(total, units), 18, WHITE, "mt")

    write(24, 302, "Ski-day totals: 6 PM to 6 PM (local)", 22, AQUA)
    write(24, 338, model_time.strftime("Model time: %Y-%m-%d %H:%M (local)"), 16, MUTED)

    output = BytesIO()
    image.save(output, "JPEG", quality=94, subsampling=0, progressive=False)
    return output.getvalue()


@lru_cache(maxsize=10)
def fetch_card(slug, units, refresh_period):
    _, lat, lon, elevation = RESORTS[slug]
    query = urlencode({
        "latitude": lat, "longitude": lon, "elevation": elevation,
        "current": "temperature_2m", "hourly": "snowfall",
        "timezone": "auto", "past_days": 1, "forecast_days": 5,
    })
    forecast = json.loads(download(f"https://api.open-meteo.com/v1/forecast?{query}"))
    return render_card(slug, units, forecast)


class ForecastHandler(BaseHTTPRequestHandler):
    timeout = 8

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
            card = fetch_card(match[1], units, int(time.monotonic() // 900))
        except HTTPError as error:
            self.send_error(502, f"Open-Meteo returned HTTP {error.code}")
            return
        except (OSError, ValueError, KeyError, TypeError):
            self.send_error(502, "Could not load the Open-Meteo forecast")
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
    with ThreadingHTTPServer((args.bind, args.port), ForecastHandler) as server:
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
