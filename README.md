# Tidemark

Tidemark is a process historian: the database that sits behind a plant,
a pipeline or a power station and records every sensor, every second, for
decades. Engineers use it to look at what a pump did last Tuesday, or what a
boiler temperature has done over the last ten years.

A historian has to do three hard things at once:

- **Keep up.** Two million readings a second from 200,000 sensors, on an
  ordinary 4-core machine, without losing anything it said it had stored.
- **Throw data away carefully.** Most readings say almost nothing new, so
  they're dropped as they arrive. Each sensor has a stated error bound, and
  no reading may ever be read back further from the truth than that.
- **Draw ten years instantly.** A ten-year chart of one sensor should open in
  tens of milliseconds, and its numbers should agree with what a slow,
  obviously correct pass over the raw readings would say.

This repository is the start of that. The ground rules, the generated data,
the reference answers and the checks are in place. The engine itself (log,
storage, compression, rollups, queries) is not built yet.

## Where things stand

| Area | Done | Pending |
|---|---|---|
| Readings and ingest format | Batch format with checksums; decoder rejects every single-bit flip, truncation, unknown quality code and non-finite value | Fast decode (P01), network listener, back-pressure, duplicates, v2 format (M01) |
| Generated data | Seeded equipment trees (dev 120 sensors, ci 2,000, full 200,000); random-access signals with drift, steps, ramps, flatlines, gaps, outages, uncertain and bad spans; ten-year archive sensors; pinned digest | Digests for ci and full, adversarial edge cases (TM-1310, TM-1311) |
| Compression | Rules written down and enforced by a checker; 48-case suite; harness self-check passes 48/48 | Slope-corridor and change-band compressors, streaming form, counters, restarts, late data (M03) |
| Trend queries | Reference downsampler (128-bit bucket maths, four points per bucket, edge points); hand-worked fixtures 6/6; comparison rules for exact and bounded sensors; 120-query suite | The whole query engine (M08) |
| Storage | Interfaces only | WAL, recovery, column blocks, segments, compaction, manifest (M02, M04, M05) |
| Rollups | Interfaces only | Cell building, sealing, recovery, late amendments (M07) |
| Equipment tree | Generated tree, JSON output | Persistent tree, search, metadata history, calculated sensors (M06) |
| Budgets | 15 budgets with numbers in `bench/budgets.json`; bench harness with NOT ELIGIBLE marking | Measuring every store-backed budget and meeting them (M09, M13) |
| Server and UI | Small local server; tree browser and trend chart drawing reference answers | Engine-backed endpoints, zoom, multiple pens, live mode, saved displays (M11, M12) |

### Current numbers

| Check | Result |
|---|---|
| Unit tests | 22/22 pass |
| Downsampler hand-worked fixtures | 6/6 |
| Compression suite (`tmcompress`) | 0/48 (blocked by TM-302, TM-303) |
| Trend suite (`tmtrend`) | 0/120 (blocked by TM-501) |
| Budgets (`tmbench`) | 0/15 met |
| P01 batch codec | about 195 MB/s against 1,500 MB/s |
| Reference ten-year trend (generate 5.26 M readings and downsample) | about 180 ms on a laptop; the engine has to answer in 25 ms |

The task list in [docs/TASKS.md](docs/TASKS.md) has 171 tasks across 14
milestones (15 S, 94 M, 55 L, 7 XL). Every stub in the code throws
`NotImplemented` naming the task that replaces it, and every runner prints
which tasks are blocking it.

## The bars

These are the checks the finished engine has to pass. They're automated and
they don't move.

**Ingest.** The full profile's live mix (nominally 2,013,052 readings a
second) is replayed as fast as the store will take it for ten minutes, with
the log, compression and rollups all on. It has to sustain at least two
million readings a second (I01), acknowledge 99 % of batches within 250 ms
(I02), and stay under 6 GiB (I04). A kill -9 in the middle must lose nothing
that was acknowledged, and the store must be serving again within 15 s (R01).

**Compression.** Every sensor kind has a bound (0.1 % of span for
temperature, 1 % for vibration, lossless for valves, counters and status
points). The checker in `src/compress/check.cpp` defines what correct means:
kept points are untouched originals, gap and quality-change borders are kept,
the line never goes more than an hour without a point, and every dropped
reading reads back within its bound. On the full live mix the ratio has to
reach 12:1 (C01) with zero violations (C03), and the archive has to fit in
0.6 bytes per raw reading including indexes and rollups (C02).

**Ten-year trends.** A trend answer splits the window into one bucket per
pixel and returns first, last, min and max for each, which is exactly enough
to draw the line without losing a spike. Answers are compared with the
reference over raw generated data: bit for bit for lossless sensors; for
lossy ones, counts must still be exact and every value within the bound.
One sensor over ten years at 1,600 pixels has to come back in 25 ms at the
median and 100 ms at p99 with a warm cache (Q01, Q02), and in 500 ms cold
(Q03). Ten sensors overlaid must come back in 250 ms (Q04), and ten-year
queries have to keep a 200 ms p99 while full-rate ingest is running (Q06).

All budgets are for the full profile on a 4-core, 16 GB machine. Runs on
smaller profiles are reported but marked NOT ELIGIBLE.

## Stack

- **Engine:** C++20, built with CMake. No third-party libraries: the log,
  storage format, compression, rollups, JSON reader, HTTP server and test
  runner are all in this repository.
- **UI:** TypeScript compiled with `tsc` (the only dev dependency), plain DOM
  and canvas, no framework.
- **Data:** generated on the fly by `src/gen`. Nothing is downloaded and
  there is no real plant data anywhere.
- **Target:** offline Linux, 4 cores, 16 GB RAM, no GPU.

## Building and running

```sh
make build          # cmake + compile
make test           # unit tests
make bars           # compression suite, trend suite, budgets (dev profile)
make bars PROFILE=full
make serve          # builds the UI and serves it on http://127.0.0.1:8470
```

Other tools:

```sh
build/tmgen --profile full --stats         # shape and rates of a profile
build/tmgen --profile dev --sensor 15 --days 2 > s15.csv
build/tmgen --profile full --emit-live 60 --out live.tmb
build/tmcompress --self-check              # proves the compression harness
build/tmtrend --reference-only             # times the reference alone
```

The UI needs `web/dist`, which `make web` (or `make serve`) builds with
`npx tsc`. Until the engine exists, tick "reference data" in the chart to
draw answers computed straight from the generator.

## Layout

```
src/point      readings and the batch format
src/gen        equipment trees and signals
src/compress   compressors (stubs) and the checker
src/query      reference downsampler and comparison rules
src/storage    WAL, blocks, store (stubs)
src/rollup     rollup builder (stub)
src/server     local HTTP server
tools/         tmgen, tmcompress, tmtrend, tmbench, tidemarkd
tests/         unit tests, hand-worked fixtures, pinned digest
bench/         budgets.json
web/           TypeScript UI
docs/          SPEC.md and TASKS.md
```

## Contributing

Pick a task from [docs/TASKS.md](docs/TASKS.md), read the spec section it
touches, and make its "done when" check pass. If the spec turns out to be
wrong, fix the spec in the same change and say why.

## Licence

MIT. See [LICENSE](LICENSE).
