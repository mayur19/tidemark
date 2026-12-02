# Tidemark specification

This is the document the code is checked against. Where the code and this
file disagree, one of them has a bug; fix whichever is wrong and say so in the
commit.

## 1. What Tidemark is

A process historian. It records readings from sensors in plants, pipelines
and power stations, keeps them for decades, and draws any sensor over any
period quickly. Three properties define it:

1. **Ingest keeps up.** The full live mix (about two million readings a
   second across 200,000 sensors) goes in on a 4-core machine, durably.
2. **Compression is lossy but bounded.** Each sensor has a stated deviation.
   Readings that can be recovered within that deviation from their neighbours
   are dropped at ingest. No reading is ever read back further than its bound
   from what was recorded.
3. **Long trends are instant.** A ten-year chart of one sensor returns in tens
   of milliseconds, and its numbers agree with a reference computed from raw
   readings.

Everything is generated. There is no real plant data anywhere in the repo.

## 2. Readings and the batch format

A reading is `(t, v, q)`:

- `t` — signed 64-bit nanoseconds since the Unix epoch, UTC.
- `v` — IEEE-754 binary64, always finite.
- `q` — quality: `good` (0xC0), `uncertain` (0x40) or `bad` (0x00). Bad
  readings carry no usable value (the generator writes 0).

Readings arrive in batches. Wire format v1 (all integers little-endian):

| offset | size | field |
|---|---|---|
| 0 | 4 | magic `TMB1` |
| 4 | 4 | record count (at most 2^24) |
| 8 | 4 | CRC-32C of the payload |
| 12 | 4 | CRC-32C of bytes 0..11 |
| 16 | 21 × count | records: u32 sensor, i64 t, f64 v bits, u8 quality |

A decoder accepts a batch only if every check passes: magic, both checksums,
exact length, known quality codes and finite values. Anything else is
rejected whole; no partial batch is ever applied. Within a batch, records may
be in any order and may belong to any sensors.

## 3. The generated corpus

### 3.1 Profiles

| profile | sites | units per site | sensors per unit | sensors | archive sensors | live window |
|---|---|---|---|---|---|---|
| dev | 3 | 4 | 10 | 120 | 8 | 3,600 s |
| ci | 8 | 10 | 25 | 2,000 | 80 | 1,800 s |
| full | 40 | 50 | 100 | 200,000 | 2,000 | 600 s |

Sites rotate through plant, pipeline and power station. Every Nth sensor is
an **archive sensor**: it has recorded once a minute for ten years
(3,653 days, 2016-01-01 to 2026-01-01) and keeps going after that. The other
sensors start at 2026-01-01T00:00:00Z ("live start").

Live periods are 50 ms (40 %), 100 ms (30 %), 1 s (20 %) and 10 s (10 %);
counters and status points report every second. The full profile's nominal
live rate is 2,013,052 readings a second before gaps.

### 3.2 Sensor kinds

| kind | tag | range | noise (σ, of span) | resolution | bound (of span) | read back as |
|---|---|---|---|---|---|---|
| temperature | TT | 0–400 °C | 0.2 % | 0.01 % | 0.1 % | linear |
| pressure | PT | 0–2,500 kPa | 0.1 % | 0.01 % | 0.25 % | linear |
| flow | FT | 0–1,200 m³/h | 0.4 % | 0.01 % | 0.5 % | linear |
| level | LT | 0–100 % | 0.15 % | 0.1 % | 0.2 % | linear |
| vibration | VT | 0–50 mm/s | 3 % | 0.1 % | 1 % | linear |
| valve | ZT | 0–100 % | none | 0.5 % | lossless | step |
| counter | FQ | 0–10⁷, wraps | none | 1 | lossless | linear |
| status | XS | 0/1 | none | — | lossless | step |

Vibration is deliberately noisier than its bound: it should compress badly,
and a compressor that claims otherwise is broken.

### 3.3 Signals

Sample `k` of a sensor is a pure function of `(seed, sensor, k)`. Samples are
grouped into epochs of 4,096; each epoch carries exactly one event:

| event | share | effect |
|---|---|---|
| drift | 50 % | the setpoint moves linearly to the next epoch's setpoint |
| step | 15 % | the setpoint jumps to the next epoch's at a random sample |
| ramp | 15 % | the setpoint ramps to the next epoch's over 64–1,023 samples |
| flatline | 7 % | the sensor sticks: one value repeats exactly for 64–1,023 samples |
| gap | 7 % | no samples for 64–1,023 sample periods |
| uncertain | 3 % | a span of readings is marked uncertain |
| bad | 2 % | a span of readings is marked bad, value 0 |
| outage | 1 % | the whole epoch is missing |

On top of the setpoint: daily and seasonal cycles (temperature, pressure,
flow), noise (sum of four uniforms, unit variance) and rounding to the
sensor's resolution. Timestamps carry jitter below one eighth of the period,
so order is never ambiguous.

The generator uses only integer hashing, `+`, `*`, `/` and `floor`, and the
build disables fused multiply-add, so the same profile gives the same bits on
every machine. `tests/testdata/dev_digest.txt` pins the digest of the dev
corpus (all sensors for the first 60 s live, archive sensors for the last 30
days).

## 4. Compression

### 4.1 Methods

- **Slope corridor** (linear sensors): keep a reading only when no straight
  line from the last kept reading can pass within the bound of every reading
  since. Values between kept readings are read back by linear interpolation.
- **Change band** (step sensors): keep a reading when it differs from the
  last kept value by more than the bound. Values between kept readings are
  read back as the previous kept value.

Lossless sensors (bound 0) still drop readings that are exactly recoverable:
repeated step values, collinear counter readings.

### 4.2 Rules the checker enforces

`compress/check.cpp` is the definition. A compressor's output passes only if:

1. Kept readings are original readings, unchanged and in time order.
2. The first and last readings, every bad reading, both readings around every
   quality change, and both readings around every gap (consecutive readings
   more than two periods apart) are kept.
3. Two consecutive kept readings are never more than one hour apart unless
   they were consecutive in the original (that is, a gap lies between them).
4. Every dropped reading, read back from the kept readings, is within the
   bound of its recorded value.

### 4.3 The compression suite

`tmcompress`: 48 cases — eight kinds × a 6-hour live window and a 30-day
archive window × bound at 0.5×, 1× and 2× nominal. Each case passes or fails
under §4.2. The runner prints the compression ratio of every passing case and
the aggregate. `--self-check` keeps every reading and must pass all 48 at
1.0:1; it proves the harness is sound.

## 5. Trend queries

### 5.1 Buckets

A query is `(sensor, t0, t1, width)`. The window `[t0, t1)` is split into
`width` buckets; bucket `i` covers

    [t0 + floor(i·(t1−t0)/width), t0 + floor((i+1)·(t1−t0)/width))

computed in 128-bit arithmetic (a ten-year window times 1,600 overflows 64
bits).

### 5.2 Answer

For each bucket: `count` (good and uncertain readings), `bad` (bad readings),
and when `count > 0` the four points `first`, `last`, `min`, `max`. Ties for
`min` and `max` go to the earliest reading. Bad readings never affect the four
points. The answer also carries `prev` (the last good-or-uncertain reading
before `t0`, at most 24 hours earlier) and `next` (the first at or after
`t1`, at most 24 hours later), so the line can be drawn to the edges.

`query/downsample.cpp` is the reference: a single pass over raw readings.

### 5.3 Matching the reference

- Lossless sensors: the answer must match the reference bit for bit.
- Lossy sensors: `count` and `bad` must still match exactly (rollups are built
  from raw readings at ingest, before compression). Each of the four values
  and the edge values must be within the bound of the reference; each
  timestamp must fall inside its bucket.

### 5.4 The trend suite

`tmtrend` loads the profile into a store — every archive sensor's ten years
and the live window for every sensor, in one-hour batches per sensor — then
runs 120 seeded queries:

- 40 ten-year queries on archive sensors,
- 40 archive windows from one hour to about three and a half years,
- 40 live windows from one second to the whole live window,

at widths of 400, 800, 1,600 and 3,200. Each answer is compared with the
reference over exactly the data that was loaded.

## 6. Storage

### 6.1 Write-ahead log

Batches are appended to log segments of 64 MiB, each record framed with its
length and CRC-32C. An append is acknowledged after a group commit that
waits at most `group_commit_ns` (200 ms). Replay stops at the first torn
record. Segments wholly before the last checkpoint are deleted.

### 6.2 Column blocks

Kept readings of one sensor for one time slice are stored as a block:
delta-of-delta timestamps in variable-length integers, values XORed against
their predecessor with leading and trailing zero runs, quality run-length
coded. Blocks are grouped into immutable segment files with a per-segment
index of `(sensor, t_first, t_last, offset)`.

### 6.3 Late and out-of-order data

Readings older than the open block of their sensor go to a late buffer and
are merged at compaction. Compression of late readings restarts from the
nearest kept neighbours so §4.2 still holds across the merge.

## 7. Rollups

Four levels: 1 minute, 15 minutes, 4 hours and 2 days. Each cell stores
`count`, `bad`, and the four points, computed from raw readings at ingest.
A trend query combines whole cells from the coarsest level that fits inside
each bucket with readings from the compressed series for the bucket's ragged
edges. Late data amends sealed cells.

## 8. Budgets

`bench/budgets.json` lists every budget with its target and the task that
blocks it. A budget is met only when measured on the full profile (or marked
`any`) with correct answers. `tmbench` reports runs on smaller profiles as NOT
ELIGIBLE.

## 9. HTTP API

Served on 127.0.0.1 only.

| path | answer |
|---|---|
| `GET /api/tree` | the equipment tree |
| `GET /api/trend?sensor=&t0=&t1=&width=` | §5.2 answer from the store |
| `GET /api/reference-trend?…` | §5.2 answer from the reference over generated data (development aid) |
| `GET /api/raw?sensor=&t0=&t1=` | kept readings |
| `GET /api/stats` | ingest rate, compression ratio, store size |

Errors are `{"error": {"code", "message"}}`.
