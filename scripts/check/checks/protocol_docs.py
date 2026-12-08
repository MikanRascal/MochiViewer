"""Keep interop documentation aligned with implemented defaults, units and protocol versions."""
import os
import re

NAME = "protocol-docs"
STAGE = "source"
DESCRIPTION = "position privacy/weather design docs match code; optional developer wiki consistency"
GUARDS = "Outdated privacy defaults, weather ranges/units/formula, or mismatched consent/AO versions"


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding="utf-8") as stream:
            return stream.read()

    pos = read("doc/SLBRIDGE_POSITION_SYNC.md")
    weather = read("doc/weather_region_protocol.md")
    weather_header = read("indra/newview/slweather.h")
    parser = read("indra/newview/slweatherregion.cpp")
    runtime = read("indra/newview/slweather.cpp")
    settings = read("indra/newview/app_settings/settings.xml")
    for key in ("SLPosSyncShare", "SLPosSyncReceive"):
        match = re.search(r'<key>' + key + r'</key>\s*<map>(.*?)</map>', settings, re.S)
        if not match or not re.search(r'<key>Value</key>\s*<integer>0</integer>', match[1]):
            result.fail(key + " no longer defaults off; review protocol design docs")
        if key not in pos:
            result.fail("position design doc missing " + key)
    if '**off by default**' not in pos or 'Receiving is always on' in pos:
        result.fail("position design doc must describe independent off defaults")
    snow = re.search(r'kSnowFallMax\s*=\s*([0-9]+)\.f', weather_header)
    if not snow or 'cm/h 0..' + snow[1] not in weather:
        result.fail("snowcm documented maximum differs from implementation")
    for passed, reason in [
        ('llclamp(t.rain + 0.3f * t.snow, 0.f, 1.f)' in runtime and
         'clamp(rain + 0.3 × snow, 0, 1)' in weather, "lightning formula must specify weighted snow amount"),
        ('std::fmod(std::fmod(dir, 360.f) + 360.f, 360.f)' in parser and
         'wraps modulo 360' in weather, "wind wraps rather than clamps"),
        ('depth (m), rate (m/h)' in parser and 'metres per hour' in weather, "shared snow units must be metres/metres per hour"),
        ('consent v3' in read('indra/newview/slposesync.h'), "header must identify consent v3"),
        ('Script command protocol v2' in read('doc/client_ao.md'), "AO design note must describe protocol v2"),
    ]:
        if not passed:
            result.fail(reason)
    website = ctx.options.get("website_root")
    if website:
        dev = os.path.join(website, "wiki/docs/dev")
        expected = {
            "pose-sharing.md": ["R3|<target>|<nonce>", "Accept3", "RAND_bytes", "32768", "unfinished full or delta", "independent counter"],
            "bridge.md": ["ask3|", "R3|", "independent counter"],
            "client-ao-commands.md": ["slao:set2:", "slao,2,error,invalid_channel", "1397510209", "10 per 10 s"],
            "index.md": ["consent v3", "protocol 2"],
            "parcel-weather.md": ["0..3600", "modulo 360", "rain + 0.3 x snow"],
            "position-sync.md": ["SLPosSyncShare", "SLPosSyncReceive", "Both are off by default"],
        }
        for name, needles in expected.items():
            with open(os.path.join(dev, name), encoding="utf-8") as stream:
                text = stream.read()
            for needle in needles:
                if needle not in text:
                    result.fail(name + " missing documented contract: " + needle)
    result.summary = "privacy/weather/consent/AO source-doc contracts" + (" + owned developer wiki" if website else "")
