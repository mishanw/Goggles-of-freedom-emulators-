# The log format, tgbb-0.2

A plain CSV, one reading per line, UTF-8. Always this header:

    t_ms,kind,name,value,unit,status,source,age_ms

| Column | Meaning |
|---|---|
| t_ms | milliseconds since power-on (CLOCK_BOOTTIME), whole number, never goes back |
| kind | `meta`, `event` or `metric` |
| name | such as `fan_speed`; lower case with _ |
| value | the reading; empty if there is none |
| unit | such as degC, dBm, mV, %, or raw |
| status | `ok`, `stale`, `read_error`, `unsupported` or `freshness_unknown` |
| source | who measured it, such as `mod:kookaburra` |
| age_ms | how old the value was when written; may be empty |

- Start with five `meta` rows: `schema` (tgbb-0.2), `session` (random, the same for all files of one session), `model`, `firmware`, `recorder`.
- Events worth having: `start`, `stop`, `mark`, and your own, such as `link_lost`.
- No reading: leave the value empty and use `read_error` or `unsupported`. Never write 0 for "missing".
- No commas in values. No serial numbers, IDs or network names.
- New names need no change in the analyzer; each gets its own chart.

`example-kookaburra.csv` shows how radio readings could look. **Its names and values are invented, not taken from Kookaburra.** Open it in the analyzer, or check any file with `python3 tgbb.py check FILE.csv`.

Antenna strengths can go straight to the Black Hole Recorder 0.2.0, see `../recorder/FOR-MOD-AUTHORS.md`. For anything else a mod writes its own file, from a thread that is not the video or radio thread. Once a second is plenty.
