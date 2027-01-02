#!/usr/bin/env python3
"""The Newton's cities checked against the IANA time zone database.

Purpose
    romsrc/rex/WorldData/entries.ns says what each city's time is: its `gmt`,
    and the daylight saving rule its country names (`daylight`; a city's own
    `daylight: nil` is none).  Laws change, so this compares every city's
    time, each hour of one year, with this computer's time zone database, and
    lists the cities that differ.  DSTOffset (romsrc/objects/system/
    builtinFunctions.ns) is re-expressed here.

Usage
    python tools/tables/daylight_check.py [--year 2027] [--entries <entries.ns>]

Inputs / outputs
    The entries, and the system's zoneinfo directory (Linux, macOS; its
    version is printed).  A city is given the zone of its country whose own
    city is nearest, but for those in ZONES below, near a zone's border.  One line for each country
    and difference; exits 1 when a country that has a rule has a city that
    differs.
"""

import argparse
import collections
import datetime
import math
import os
import re
import sys
import zoneinfo

HERE = os.path.dirname(os.path.abspath(__file__))
ENTRIES = os.path.join(HERE, "..", "..", "romsrc", "rex", "WorldData", "entries.ns")
HOUR = datetime.timedelta(hours=1)

# countries whose names are not the database's
NAMES = {"USA": "United States", "UK": "Britain (UK)", "NewZealand": "New Zealand", "Czech": "Czech Republic"}
# cities whose nearest zone is not their own, by country, and their region
# where there are more of the name
ZONES = {(country, name): zone for country, zone, names in (
    ("Canada", "America/Edmonton", "Banff, Calgary"),
    ("Canada", "America/Toronto", "Thunder Bay, Chicoutimi, Québec City, Sherbrooke"),
    ("USA", "America/Los_Angeles", "Olympia, Portland OR, Reno, Seattle, Spokane"),
    ("USA", "America/Denver", "Albuquerque, Billings, El Paso"),
    ("USA", "America/Chicago", "Amarillo, Austin, Birmingham, Centralia, Dallas, Decatur, Fort Worth, Grand Island, "
     "Kansas City, Montgomery, Nashville, New Orleans, Oklahoma City, San Antonio, Springfield IL, Springfield MO, "
     "St. Louis, Topeka, Tulsa, Tyler, Wichita"),
    ("USA", "America/Detroit", "Grand Rapids, Marquette"),
    ("USA", "America/Indiana/Indianapolis", "South Bend"),
    ("UK", "Etc/GMT", "Titanic"),					# (in the ROM's table, at sea)
) for name in names.split(", ")}


def slot(line, name):
    m = re.search(r"\b%s: (\"[^\"]*\"|[^,}]+)" % name, line)
    return m.group(1).strip("\"'|") if m else None


def read_entries(path):
    soups, soup = collections.defaultdict(list), None
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r'soup\("(\w+)"', line)
            if m:
                soup = m.group(1)
            elif line.startswith("{_uniqueID"):
                soups[soup].append(line)
    return soups


def degrees(line):
    lat, lon = (int(slot(line, s)) * 360 / 2 ** 29 for s in ("latitude", "longitude"))
    return (lat + 180) % 360 - 180, (lon + 180) % 360 - 180


def read_zones():
    for directory in zoneinfo.TZPATH:
        table = os.path.join(directory, "zone.tab")
        if os.path.exists(table):
            break
    else:
        sys.exit("no zone.tab: this computer has no time zone database")
    zones = []
    with open(table, encoding="utf-8") as f:
        for line in f:
            if line[0] != "#":
                code, at, name = line.rstrip("\n").split("\t")[:3]
                m = re.match(r"([+-])(\d\d)(\d\d)\d*([+-])(\d{3})(\d\d)", at)
                lat, lon = int(m[2]) + int(m[3]) / 60, int(m[5]) + int(m[6]) / 60
                zones.append((lat if m[1] == "+" else -lat, lon if m[4] == "+" else -lon, name, code))
    data = os.path.join(directory, "tzdata.zi")
    version = open(data, encoding="utf-8").readline().strip("# \n") if os.path.exists(data) else "version unknown"
    with open(os.path.join(directory, "iso3166.tab"), encoding="utf-8") as f:
        codes = {line.rstrip("\n")[3:]: line[:2] for line in f if line[0] != "#"}
    return zones, codes, version


def nearest(zones, code, lat, lon):
    def distance(zone):
        a, b, c, d = map(math.radians, (lat, lon, zone[0], zone[1]))
        return -(math.sin(a) * math.sin(c) + math.cos(a) * math.cos(c) * math.cos(b - d))
    return min([z for z in zones if z[3] == code] or zones, key=distance)[2]


def change_day(year, rule):
    """The moment of a rule's `start` or `stop`, as DSTOffset finds it."""
    first = datetime.datetime(year, rule["month"], 1)
    day = 1 + (rule["dayOfWeek"] - (first.weekday() + 1)) % 7 + 7 * (rule["ordinal"] - 1)
    month_end = (first.replace(day=28) + datetime.timedelta(days=4)).replace(day=1) - first
    if day > month_end.days and rule["ordinal"] == 5:
        day -= 7
    return first + datetime.timedelta(days=day - 1, minutes=rule["Time"])


def newton_offsets(hours, year, gmt, rule):
    """The city's offset at each hour, by DSTOffset of the time shown."""
    base = datetime.timedelta(seconds=gmt)
    if rule is None:
        return [base] * len(hours)
    start, stop = (change_day(year, rule[k]) for k in ("start", "stop"))
    saving = datetime.timedelta(minutes=rule["change"])

    def on(now):
        return start <= now < stop if start < stop else not stop <= now < start
    # (the time shown has the saving in it while there is one)
    return [base + saving if on(h + base) and on(h + base + saving) else base for h in hours]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--year", type=int, default=2027)
    ap.add_argument("--entries", default=ENTRIES)
    options = ap.parse_args()
    soups = read_entries(options.entries)
    rules = {}
    for line in soups["DaylightSavings"]:
        rule = {"change": int(slot(line, "change"))}
        for edge in ("start", "stop"):
            inner = re.search(r"%s: \{([^}]*)\}" % edge, line).group(1)
            rule[edge] = {k: int(v) for k, v in re.findall(r"(\w+): (\d+)", inner)}
        rules[slot(line, "symbol")] = rule
    countries = {slot(line, "symbol"): slot(line, "daylight") for line in soups["Countries"]}
    zones, codes, version = read_zones()
    first = datetime.datetime(options.year, 1, 1, 12)
    hours = [first + i * HOUR for i in range(364 * 24)]
    known, differ, wrong = {}, collections.defaultdict(list), False
    for line in soups["Cities"]:
        name, country = slot(line, "name"), slot(line, "country")
        region = "%s %s" % (name, slot(line, "region"))
        zone = ZONES.get((country, region)) or ZONES.get((country, name)) or nearest(zones, codes.get(NAMES.get(country, country)), *degrees(line))
        if zone not in known:
            tz = zoneinfo.ZoneInfo(zone)
            known[zone] = [h.replace(tzinfo=datetime.timezone.utc).astimezone(tz).utcoffset() for h in hours]
        own = " daylight: " in line
        rule = None if own else countries.get(country)
        mine = newton_offsets(hours, options.year, int(slot(line, "gmt")), rules[rule] if rule else None)
        bad = sum(a != b for a, b in zip(mine, known[zone]))
        if bad:
            differ[country, zone, bad].append(name)
            wrong = wrong or bool(countries.get(country))
    print("time zone database: %s; %d cities, %d" % (version, len(soups["Cities"]), options.year))
    for (country, zone, bad), names in sorted(differ.items()):
        print("%-12s %s %5d hours differ from %s: %s" % (country, "RULE" if countries.get(country) else "    ",
                                                         bad, zone, ", ".join(names)))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
