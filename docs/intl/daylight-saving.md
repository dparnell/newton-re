# Daylight saving: the ROM's rules and today's

Setup, Time Zones and the clock ask `DSTOffset(time, city)`
(`romsrc/objects/system/builtinFunctions.ns`) for a city's minutes of
daylight saving. It reads the WorldData package's store
(`romsrc/rex/WorldData/entries.ns`): the city's country names a rule by its
`daylight` slot, an entry of the `DaylightSavings` soup with the days it
starts and stops; a city with a `daylight: nil` of its own has none.

The ROM's rules are those of its time, and laws have changed since. Nor does
any country of Europe name the ROM's European rule, so that Europe had no
summer time at all; whether that was meant is not known. Since 2027-01-02 the
store holds today's rules. That is a DEVIATION, in data, and so without a
switch. `--rom <image>` and the tag `romsrc-rom` have the ROM's own.

| | the ROM's | now |
|---|---|---|
| USA, Canada, Bahamas | first Sunday of April to last of October | second Sunday of March to first of November |
| Australia | last Sunday of October to first of March | first Sunday of October to first of April |
| New Zealand | first Sunday of October to third of March | last Sunday of September to first of April |
| Europe | no country has the rule | last Sunday of March to last of October, at 1:00 GMT: three rules, `'europeWest` (UK, Ireland, Portugal), `'europe`, `'europeEast` (Finland to Cyprus) |
| China | April to September | none |

Cities changed:

- Brisbane and Perth: none of Australia's daylight saving. South Bend: Indiana's.
- British Columbia, Alberta and Manitoba keep summer time all year since 2026:
  an hour more `gmt`, and no rule. Saskatchewan's `gmt` was an hour short.
- Lisbon, Kiev and The Hague: `gmt` put right, an hour each.
- The Titanic, a city of the UK's in the ROM, still has none.

## How it was checked

`tools/tables/daylight_check.py` compares every city, each hour of a year, with
the computer's IANA time zone database. With version 2026f no city of a country
that has a rule differs in 2027, 2028 or 2033. ctest `host.NewtonDaylight`
(`src/host/demo/daylight.ns`) asks the booted machine just before and after each
change.

## What is left

- A country has one rule, whatever the year: a date in the past gets today's.
- The home city is kept as it was when it was chosen. Who chose Vancouver,
  Winnipeg, Calgary, Regina, Brisbane, Perth, Lisbon, Kiev, The Hague or South
  Bend before this must choose it again.
- Countries with daylight saving that the ROM gives none, outside Europe
  (Chile, Cuba, Egypt, Haiti, Israel, Lebanon), and the `gmt` of others, among
  them Russia's and Turkey's, are the ROM's still: the tool lists them.
