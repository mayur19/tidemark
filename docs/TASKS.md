# Tidemark tasks

Everything left to build, grouped into milestones. Sizes are relative: **S** is small and contained, **M** is a solid piece of work, **L** spans several parts of the system, **XL** is a project in its own right. "Done when" is the bar; a task is not done until that check passes.

Task IDs are referenced from stubs in the code (`NotImplemented("TM-…")`), from `bench/budgets.json`, and from runner output.

## Summary

| Milestone | Area | Tasks | S | M | L | XL |
|---|---|---|---|---|---|---|
| M01 | Ingest protocol and front door | 12 | 2 | 7 | 3 | 0 |
| M02 | Write-ahead log and durability | 12 | 1 | 6 | 4 | 1 |
| M03 | Compression | 14 | 1 | 8 | 5 | 0 |
| M04 | Block encoding | 12 | 2 | 6 | 4 | 0 |
| M05 | Segment storage engine | 14 | 1 | 5 | 6 | 2 |
| M06 | Equipment tree and metadata | 9 | 1 | 5 | 3 | 0 |
| M07 | Rollups | 10 | 1 | 6 | 3 | 0 |
| M08 | Query engine | 17 | 0 | 8 | 7 | 2 |
| M09 | Ingest pipeline and concurrency | 16 | 0 | 8 | 7 | 1 |
| M10 | Retention, tiering and maintenance | 9 | 1 | 5 | 3 | 0 |
| M11 | Server and API | 11 | 2 | 8 | 1 | 0 |
| M12 | Web UI | 13 | 1 | 10 | 2 | 0 |
| M13 | Bars, runners and benchmarks | 13 | 1 | 7 | 4 | 1 |
| M14 | Operations and data movement | 9 | 1 | 5 | 3 | 0 |
| | **Total** | **171** | **15** | **94** | **55** | **7** |

## M01 · Ingest protocol and front door

Getting batches in from the network safely and fast. The batch codec exists; everything around it does not.

- **TM-101** · M · **Fast batch decode.** Decode straight into per-sensor staging buffers without an intermediate vector; slicing-by-8 or hardware CRC-32C with a software fallback chosen at startup. Done when P01 is met on one core and every existing codec test still passes.
- **TM-102** · M · **Streaming batch reader.** Read concatenated batches from a socket or file with a bounded buffer, resynchronising on the next valid header after a corrupt one and counting what was skipped. Done when a fuzz test of random corruption never crashes, never applies a damaged batch and always recovers the following intact batch.
- **TM-103** · L · **Ingest TCP listener.** Accept many concurrent producers on one port; each connection gets a framed request/acknowledgement exchange carrying the WAL sequence number. Done when 64 producers sending the full live mix are acknowledged in order per connection and a dropped connection loses nothing it was told was durable.
- **TM-104** · M · **Back-pressure.** When the ingest queue passes a high-water mark, slow producers with explicit wait responses instead of buffering without limit. Done when a producer flooding at 3× the budget keeps resident memory under I04 and every acknowledged reading is stored.
- **TM-105** · M · **Sensor registration on first sight.** Readings for unknown sensor ids are parked, reported once, and applied if the sensor is registered within a configurable window. Done when a test registering a sensor 10 s after its first readings loses none of them.
- **TM-106** · S · **Ingest error accounting.** Per-connection counters for rejected batches by reason, exposed on /api/stats. Done when every rejection path in the decoder and listener increments exactly one counter.
- **TM-107** · M · **Timestamp sanity rules.** Reject readings more than a configurable distance in the future, and route readings older than the open block to the late path (§6.3). Done when the policy is in the spec and a test covers each branch at its boundary.
- **TM-108** · L · **Duplicate and replay handling.** A producer that resends a batch after a lost acknowledgement must not create duplicate readings; identical (sensor, t) pairs are idempotent and conflicting values are reported. Done when a test resending every batch twice yields exactly the reference store.
- **TM-109** · M · **Batch file import.** `tidemark import` loads a file of concatenated batches (as written by `tmgen --emit-live`) through the normal ingest path with progress output. Done when importing 600 s of the full mix gives the same store as live ingest.
- **TM-110** · S · **Protocol document.** Write the wire protocol for producers (framing, acknowledgements, back-pressure, error codes) as docs/PROTOCOL.md. Done when a second producer can be written from the document alone; add a small Node script producer as proof.
- **TM-111** · M · **Producer simulator.** `tmfeed` replays the generated live mix at real time or as fast as possible over N connections, recording acknowledgement latency histograms. Done when it can drive I01 and I02 and its own overhead is measured and reported.
- **TM-112** · L · **Batch v2 with per-sensor runs.** A denser wire format that groups records by sensor with delta timestamps, negotiated per connection; v1 stays supported. Done when v2 cuts bytes on the wire by at least 3× on the full mix and both versions round-trip through the same tests.

## M02 · Write-ahead log and durability

Nothing is acknowledged until it is on disk; nothing acknowledged is ever lost.

- **TM-201** · L · **WAL segments.** Implement `Wal::open` and `append`: 64 MiB segment files, records framed with length and CRC-32C, preallocated, with a segment header carrying the first LSN. Done when appends from four threads produce one totally ordered log and the format is described in the spec.
- **TM-202** · M · **Group commit.** `sync(lsn)` batches waiters so one fsync covers many appends, with the wait capped by `group_commit_ns`. Done when the fsync rate stays under 20 per second at the full live rate and no waiter is released before its record is durable (verified with an injected slow-fsync file system shim).
- **TM-203** · M · **Replay.** Replay intact records after a given LSN, stopping cleanly at a torn tail and truncating it. Done when a test that truncates the log at every byte offset of the last three records always replays exactly the complete records.
- **TM-204** · M · **Checkpoints and truncation.** Record a checkpoint LSN once all data up to it is sealed into segments; delete wholly older log files. Done when the log never grows past two checkpoints of data under sustained ingest.
- **TM-205** · XL · **Crash recovery.** On open, rebuild memory state from the last checkpoint plus the log, so queries serve the same answers as before the crash. Done when R01 is met: kill -9 at random points during I01 (at least 50 trials) loses zero acknowledged readings and restarts within 15 s.
- **TM-206** · L · **Crash-point injection.** Name every durable write point (log append, fsync, segment write, index write, rename, rollup write, checkpoint) and allow a test build to kill the process at the Nth hit of any of them. Done when a runner enumerates all points across three workloads and reports pass/total.
- **TM-207** · L · **Crash-point suite.** `tmcrash`: for each workload and write point, kill at first, middle and last hit, reopen, and check against a log of acknowledged batches, including that trend answers match the reference over acknowledged data. Done when the suite runs in CI on the dev profile and all cases pass.
- **TM-208** · M · **Disk-full behaviour.** When a write fails for lack of space, stop acknowledging, keep serving queries, and resume when space returns. Done when a test with a size-limited directory shows no corruption and no acknowledged loss.
- **TM-209** · M · **Log compression.** Compress log records with a fast built-in byte-level scheme to halve log bandwidth at the full rate. Done when log bytes per reading fall by half and replay speed stays above 10 M readings/s.
- **TM-210** · S · **WAL inspection tool.** `tidemark wal dump` prints segment headers, record counts and the first torn record. Done when it is used by the crash suite to explain failures.
- **TM-211** · M · **Fsync policy options.** Support `always`, `group` and `interval` durability modes with documented loss windows. Done when each mode's loss window is tested by killing the process and counting what survives.
- **TM-212** · L · **Torn-write protection.** Segment and manifest files are written so a torn page is always detected and never half-trusted (page checksums, write-new-then-rename). Done when crash injection that tears writes at 512-byte granularity never yields a store that opens with wrong data.

## M03 · Compression

The heart of the storage saving. The checker that defines correctness is written; the compressors are not.

- **TM-301** · M · **Compression parameters per sensor.** Store bound, interpolation and nominal period per sensor in the tree and pass them to the ingest path; changing a bound applies only to readings after the change. Done when a bound change mid-stream is honoured and the checker passes on both sides of it.
- **TM-302** · L · **Slope-corridor compressor.** Implement `compress_series` for linear sensors per §4.1, honouring every rule in §4.2 including gaps, quality changes, bad readings and the one-hour heartbeat. Done when every linear case in `tmcompress` passes.
- **TM-303** · M · **Change-band compressor.** Implement `compress_series` for step sensors. Done when every step case in `tmcompress` passes, including lossless valve and status sensors.
- **TM-304** · L · **Streaming compressor.** `StreamCompressor` with bounded delay: each pending reading is released once it is known to be kept or dropped, holding O(1) state per sensor. Done when its output is identical to `compress_series` on every suite case and it adds under 40 ns per reading.
- **TM-305** · M · **Counter wrap handling.** Counters wrap at 10^7; the compressor must treat the wrap as a discontinuity, not a steep ramp. Done when counter cases pass losslessly and a test with wraps every few hundred samples keeps exactly the readings around each wrap.
- **TM-306** · M · **Compression across batch boundaries.** State carries across batches and across process restarts (persisted pending reading), so a restart never changes which readings are kept. Done when a run killed and restarted at random points produces the same kept set as an uninterrupted run.
- **TM-307** · L · **Ratio tuning on the full mix.** Measure ratio per kind on the full live mix and fix weak spots (noise-limited corridors, jittered timestamps, flatlines). Done when C01 (12:1) is met without any bound violation.
- **TM-308** · M · **Compression property tests.** Randomised series (random walks, spikes, constant runs, alternating quality) checked against §4.2 for thousands of seeds. Done when a seeded property test runs in CI and a deliberately broken compressor fails it within 100 seeds.
- **TM-309** · M · **Per-sensor compression statistics.** Track raw and kept counts and worst observed deviation per sensor, exposed on the API and in the UI. Done when the numbers match a recount from stored data.
- **TM-310** · L · **Recompression at rest.** When a sensor's bound is widened for old data, recompress sealed blocks offline to the new bound, with the checker run against the original kept series. Done when recompressing a year of an archive sensor passes the checker against both the stored series and the raw generator data.
- **TM-311** · S · **Compression suite in CI.** Make `tmcompress` a required step with a threshold file so a ratio regression of more than 5 % fails the build. Done when a deliberate regression is caught.
- **TM-312** · M · **Late data and compression.** Merge late readings into compressed history so §4.2 holds across the merged series (§6.3). Done when a workload with 1 % late readings by up to an hour passes the checker on the merged series.
- **TM-313** · L · **Full-profile bound proof.** After backfill and I01, run the checker over every sensor of the full profile against the generator. Done when zero violations are reported across all 200,000 sensors and the run time is documented.
- **TM-314** · M · **Noise-aware reporting.** Estimate each sensor's noise from recent data and flag sensors whose bound sits below their noise (they will barely compress). Done when every generated vibration sensor is flagged and no temperature sensor is.

## M04 · Block encoding

Turning kept readings into as few bytes as possible.

- **TM-401** · L · **Timestamp encoding.** Delta-of-delta timestamps with variable-length integers and a fast path for zero second differences. Done when encode then decode is lossless on every suite series and kept-timestamp storage averages under 2 bytes.
- **TM-402** · L · **Value encoding.** XOR against the previous value with leading/trailing zero runs, plus a decimal-scaled integer mode chosen per block when values sit on a resolution grid. Done when both modes round-trip bit for bit and the encoder picks the smaller per block.
- **TM-403** · S · **Quality encoding.** Run-length quality codes. Done when a block of all-good readings spends a fixed handful of bytes on quality.
- **TM-404** · M · **Block decoder.** Decode a block into points with bounds checks on every field; a corrupt block is reported, not trusted. Done when a fuzz run over corrupted blocks never crashes or reads out of bounds.
- **TM-405** · M · **Block checksums and headers.** Per-block header with sensor, time range, count and CRC-32C. Done when single-bit corruption anywhere in a block is detected in a test.
- **TM-406** · M · **Vectorised decode.** Decode timestamps and values in batches with no per-point branches on the hot path. Done when decode runs above 300 M points/s on one core for typical blocks.
- **TM-407** · M · **Block sizing policy.** Choose block length per sensor from its kept rate so blocks are 4–64 KiB. Done when block size distribution on the full profile is reported and within range for 95 % of blocks.
- **TM-408** · L · **C02 storage budget.** Measure bytes on disk per raw reading across the whole archive (blocks, indexes, rollups) and close the gap. Done when C02 (0.6 bytes) is met.
- **TM-409** · M · **Encoding benchmark.** `tmbench` section for encode/decode throughput and bytes per point by kind. Done when the numbers appear in bench output and the README.
- **TM-410** · S · **Format version field.** Every block and segment carries a format version; readers refuse unknown versions clearly. Done when a test with a future version gets a clear error.
- **TM-411** · L · **Block summaries for skipping.** Store count, bad and the four points per block so queries can skip decoding whole blocks inside a bucket. Done when a ten-year query decodes only edge blocks and its answer is unchanged.
- **TM-412** · M · **Dictionary mode for discrete values.** Status and valve sensors with few distinct values use a dictionary and bit-packing. Done when status storage per kept reading falls below 2 bits plus timestamp.

## M05 · Segment storage engine

Where the bytes live: directory layout, segments, indexes, compaction.

- **TM-501** · L · **Store directory and open.** Implement `Store::open`: directory layout (log, segments, rollups, tree, manifest), lock file, creation and reopening. Done when two processes cannot open the same store and a reopened empty store is usable.
- **TM-502** · L · **Manifest.** An atomically replaced manifest listing live segments and the checkpoint LSN, written with write-new-then-rename and fsync of the directory. Done when crash injection at every manifest write point leaves a consistent store.
- **TM-503** · L · **Open block buffers.** Per-sensor in-memory open blocks fed by the streaming compressor, with a global memory cap that forces early sealing. Done when 200,000 sensors at the full rate stay within I04.
- **TM-504** · L · **Segment writer.** Seal open blocks into immutable segment files in sensor and time order with a footer index. Done when segments written during I01 can be read back completely and their index answers point lookups in O(log n).
- **TM-505** · M · **Flush.** `Store::flush` seals all open buffers and records a checkpoint. Done when flush followed by kill -9 replays nothing from the log.
- **TM-506** · L · **Segment reader with page cache awareness.** Memory-map segments, read indexes eagerly and blocks lazily, with read-ahead tuned for long scans. Done when a cold ten-year raw scan of one sensor touches only that sensor's blocks.
- **TM-507** · XL · **Compaction.** Merge small segments into larger ones by time tier, rewriting per-sensor blocks contiguously, and fold late data in. Done when after a full-profile ingest and compaction, one sensor's ten years sit in at most 40 extents and queries never see a partial compaction.
- **TM-508** · M · **Compaction scheduling.** Run compaction in the background with an I/O budget so ingest and query budgets hold while it runs. Done when I01 and Q06 are met with compaction active.
- **TM-509** · M · **Global sensor-to-extent index.** An index from sensor to the list of segments and offsets covering it, rebuilt from segment footers on open. Done when opening a full-profile store builds it within the R01 window.
- **TM-510** · M · **Store integrity check.** `tidemark fsck` verifies every checksum, manifest entry and index against segment contents. Done when it detects each of ten kinds of injected damage.
- **TM-511** · S · **Store statistics.** Size by component, segment count, open block memory. Done when /api/stats reports them.
- **TM-512** · L · **Concurrent readers during writes.** Readers see a consistent snapshot of the manifest while segments are added and removed, with reference counting before deletion. Done when a stress test of queries during compaction never reads a deleted file.
- **TM-513** · M · **Write path I/O tuning.** Large aligned writes, preallocation and fsync batching for segment output. Done when segment writes reach 80 % of the disk's sequential bandwidth in a benchmark.
- **TM-514** · XL · **Time-partitioned layout.** Partition the store by month so retention drops whole partitions and compaction stays local, with queries spanning partitions transparently. Done when a ten-year query across 120 partitions still meets Q01 and Q02.

## M06 · Equipment tree and metadata

The tree of sites, units and sensors, and everything known about each sensor.

- **TM-601** · M · **Tree model.** Sites, units and sensors with stable ids, names, kinds, units of measure, ranges, bounds and descriptions. Done when the generated tree round-trips through the model unchanged.
- **TM-602** · L · **Persistent tree.** Store the tree in the store directory with versioned changes so renames and moves keep history. Done when `put_tree` survives restart and a moved sensor keeps its data.
- **TM-603** · M · **Tree search.** Search by tag, name and path prefix across 200,000 sensors. Done when typical searches return in under 20 ms on the full profile.
- **TM-604** · M · **Sensor attributes.** Arbitrary key/value attributes per node with inheritance down the tree. Done when an attribute set on a site appears on its sensors unless overridden.
- **TM-605** · L · **Metadata history.** Effective-dated sensor metadata (range, unit, bound) so old data is drawn with the settings it was recorded under. Done when a range change in 2020 shows correctly on a ten-year chart.
- **TM-606** · M · **Bulk tree import.** Import a tree from JSON or CSV with validation and a dry-run diff. Done when importing the full-profile tree takes under 10 s and a bad row is reported with its line number.
- **TM-607** · S · **Tree API pagination.** /api/tree returns one level at a time with counts for lazy expansion. Done when the UI loads the full-profile tree without fetching 200,000 sensors at once.
- **TM-608** · M · **Calculated sensors.** Define a sensor as an expression over others (sum, difference, scaling), evaluated at query time over aligned readings. Done when a calculated flow balance matches a reference computed from raw data.
- **TM-609** · L · **Tree changes during ingest.** Add, move and re-parameterise sensors while ingest runs, without pausing shards. Done when 1,000 tree changes during I01 keep the budget and every reading lands with the right parameters.

## M07 · Rollups

Summaries that make long trends instant while keeping counts and extremes exact.

- **TM-701** · M · **Rollup cell builder.** Accumulate count, bad and the four points per cell from raw readings at ingest. Done when cells built over generated data equal the reference downsampler run on each cell's interval.
- **TM-702** · L · **Rollup sealing and storage.** Seal cells into per-level rollup segments with their own index. Done when a ten-year sensor's 2-day cells are readable in one sequential read.
- **TM-703** · M · **Rollup levels from lower levels.** Build 15-minute, 4-hour and 2-day cells by merging lower cells rather than rescanning raw readings. Done when merged cells equal cells built from raw for a year of every archive sensor.
- **TM-704** · L · **Rollup recovery.** Rebuild unsealed rollup cells from the log after a crash so counts stay exact. Done when the crash suite checks rollup cells as well as raw data.
- **TM-705** · L · **Late data amendments.** Amend sealed cells when late readings arrive, at every level. Done when a workload with late readings yields cells identical to a run where the same readings arrived on time.
- **TM-706** · M · **Rollup compaction.** Merge rollup segments alongside data compaction. Done when rollup storage stays under 10 % of data storage on the full profile.
- **TM-707** · M · **Rollups for lossy sensors.** Ensure cells are computed before compression drops readings, so counts and extremes are exact even where the stored series is not. Done when §5.3 count checks pass on every lossy query in the trend suite.
- **TM-708** · S · **Rollup inspection.** `tidemark rollup dump` prints cells for a sensor and range. Done when used to debug a trend-suite failure in the test log.
- **TM-709** · M · **Time-weighted averages.** Add time-weighted average and integral to cells, honouring interpolation mode and gaps. Done when averages match a reference integration over raw data to 1e-9 relative.
- **TM-710** · M · **Rollups for calculated sensors.** Build cells for calculated sensors on demand and cache them with invalidation. Done when a ten-year trend of a calculated sensor meets Q02.

## M08 · Query engine

Answering trend and raw queries from blocks and rollups.

- **TM-801** · M · **Query planner for trends.** For each bucket, pick whole rollup cells from the coarsest level that fits and the ragged edges from blocks. Done when the plan for a ten-year 1,600 px query touches under 2,000 cells and two edge ranges per bucket at most.
- **TM-802** · L · **Raw range reads.** `Store::raw` returns kept points in a range, merging blocks, the late buffer and open buffers. Done when Q05 is met and results equal the compressed series built offline.
- **TM-803** · L · **Edge-of-bucket assembly.** Combine cell aggregates and edge readings into exact counts and in-bound extremes per §5.3, including min/max timestamps inside the bucket. Done when the trend suite passes on archive windows.
- **TM-804** · XL · **Trend queries.** Implement `Store::trend` end to end with prev/next edge lookup within 24 h. Done when all 120 trend-suite queries pass on the dev and ci profiles and Q01/Q02 are met on full.
- **TM-805** · M · **Live window queries.** Queries that reach into open buffers see readings acknowledged up to the query start. Done when live-window trend-suite queries pass while ingest is running.
- **TM-806** · M · **Query result cache.** Cache trend answers keyed by (sensor, window, width, data version) and invalidate on new data in range. Done when repeated dashboard queries hit the cache and never return stale answers in a test with interleaved writes.
- **TM-807** · L · **Parallel query execution.** Split a large trend query across cores by bucket ranges. Done when a ten-year 3,200 px query scales at least 3× on 4 cores.
- **TM-808** · M · **Multi-sensor trends.** One request for up to 20 sensors sharing a window, scheduled to share I/O. Done when Q04 is met.
- **TM-809** · M · **Interpolated value at a time.** Value of a sensor at an arbitrary time, honouring interpolation mode, gaps and quality. Done when it matches a reference built from raw data within the bound at 10,000 random times.
- **TM-810** · L · **Aligned table export.** Values of many sensors resampled to a common grid (for spreadsheets), with gap and quality flags. Done when a 100-sensor, one-year, hourly export matches a reference and streams in constant memory.
- **TM-811** · M · **Query admission control.** Limit concurrent heavy queries so ingest budgets hold, with queueing and clear errors. Done when 50 concurrent ten-year queries never push I02 past budget.
- **TM-812** · L · **Cold query path.** Minimise page faults for a cold ten-year query: rollup data contiguous on disk, indexes small and read once. Done when Q03 is met after dropping the page cache.
- **TM-813** · M · **Query tracing.** Per-query timing breakdown (plan, cells, edges, decode) returned with a debug flag. Done when the UI can show where time went.
- **TM-814** · M · **Event and limit queries.** Find intervals where a sensor was above, below or outside limits, with durations. Done when results match a reference scan over raw data for 1,000 random queries.
- **TM-815** · L · **State durations for step sensors.** Per-bucket time spent in each state for status and valve sensors. Done when durations match a reference scan to the nanosecond on 1,000 random windows.
- **TM-816** · XL · **Cost-based choice of rollup level.** A cost model of I/O and decode per level, calibrated from measurements, picks cells and raw ranges per bucket. Done when on 1,000 random queries the chosen plan is never more than 20 % slower than the best of the alternatives measured.
- **TM-817** · L · **Percentiles per bucket.** Approximate percentiles from mergeable sketches stored in rollup cells, with a stated rank error. Done when every percentile in 1,000 random queries is within the stated error of the exact reference.

## M09 · Ingest pipeline and concurrency

Moving two million readings a second through decode, log, compression and rollups on four cores.

- **TM-901** · XL · **Ingest pipeline.** Implement `Store::append`: decode, log, route to per-sensor shards, compress, roll up, buffer, acknowledge on group commit. Done when I01 is met: the full live mix replayed as fast as accepted for 600 s, sustaining at least 2,000,000 readings/s.
- **TM-902** · L · **Sharding by sensor.** Assign sensors to worker threads so each sensor's state is touched by one thread, with work stealing for hot shards. Done when no shard exceeds 1.3× the mean load on the full profile.
- **TM-903** · M · **Lock-free hand-off.** Single-producer single-consumer rings between the decoder and shard workers. Done when the hand-off costs under 15 ns per reading in a microbenchmark.
- **TM-904** · L · **Memory accounting.** Track memory by component (open blocks, rollup builders, queues, caches) and enforce the store limit. Done when I04 is met and the accounting matches resident size within 10 %.
- **TM-905** · M · **Acknowledgement latency.** Measure and bound time from batch receipt to durable acknowledgement. Done when I02 (p99 250 ms) is met during I01.
- **TM-906** · M · **Out-of-order within a batch.** Sort readings per sensor within a batch cheaply before compression. Done when a fully shuffled batch is stored identically to a sorted one.
- **TM-907** · M · **Allocation-free hot path.** No heap allocation per reading or per batch in steady state. Done when an allocation counter shows zero allocations during 60 s of ingest after warm-up.
- **TM-908** · L · **Backfill mode.** Bulk historical load path that writes sealed segments and rollups directly, bypassing open buffers, with the log used only for crash safety. Done when backfilled and live-ingested data give identical query answers.
- **TM-909** · M · **Backfill parallelism.** Parallel backfill across sensors with ordered segment output. Done when backfill scales to 4 cores at 3.5× or better.
- **TM-910** · L · **Archive backfill budget.** Load the full profile's ten-year archive (about 1.05e10 readings). Done when I03 (2,400 s) is met.
- **TM-911** · M · **Ingest throughput profiling.** A built-in sampling profiler hook or counters per pipeline stage. Done when the README shows a stage breakdown at the full rate.
- **TM-912** · L · **Concurrent ingest and compaction.** Keep I01 when compaction and rollup sealing run together. Done when a 30-minute soak at the full rate shows no throughput drop over 10 %.
- **TM-913** · M · **Ingest soak test.** A two-hour soak at 80 % of the budget checking memory stays flat and no reading is lost. Done when the soak runs as a documented manual check with a pass/fail summary.
- **TM-914** · M · **Many small producers.** Hold the budget with 1,000 connections each sending small batches. Done when throughput with 1,000 producers is within 15 % of 8 producers.
- **TM-915** · L · **Queries during ingest.** Read paths must not block on ingest locks. Done when Q06 (ten-year p99 200 ms) is met while I01 runs.
- **TM-916** · L · **Ingest under memory pressure.** Spill open blocks early and shed caches before back-pressuring producers. Done when ingest continues at 80 % of the budget with the memory limit halved.

## M10 · Retention, tiering and maintenance

Decades of data need policies, not just space.

- **TM-1001** · M · **Retention policies.** Per-sensor or per-subtree retention for raw kept readings, keeping rollups longer. Done when expiring raw data older than a year leaves ten-year trends answerable from rollups, with the answer marked as rollup-only.
- **TM-1002** · L · **Cold tier.** Move old segments to a second directory (a slower disk) with transparent reads. Done when queries spanning both tiers match the single-tier answers.
- **TM-1003** · M · **Backup.** Consistent online backup of a store to a directory, using the manifest and hard links where possible. Done when a backup taken during ingest restores to a store that passes fsck and the trend suite over the backed-up data.
- **TM-1004** · M · **Restore.** Restore a backup into a new store directory. Done when restore of the dev profile takes under a minute and is verified by the trend suite.
- **TM-1005** · L · **Deletion of a sensor's data.** Delete all data for a sensor or a time range, compacting it away. Done when deleted readings never reappear after compaction or crash recovery.
- **TM-1006** · M · **Store migration between format versions.** An offline upgrader for blocks and segments. Done when a store written by format 1 opens after upgrade to format 2 with identical query answers.
- **TM-1007** · S · **Retention documentation.** Document the retention and tiering model in the spec. Done when every policy knob is described.
- **TM-1008** · M · **Disk usage forecasting.** Estimate when the disk fills from the current ingest and compression rates. Done when the estimate is within 10 % in a simulated run.
- **TM-1009** · L · **Coarser bounds for old data.** After a configured age, recompress raw readings to a wider bound, verified by the checker against the stored series. Done when a ten-year archive shrinks by the expected factor and old trends stay within the new stated bound.

## M11 · Server and API

The local HTTP surface the UI and scripts use.

- **TM-1101** · L · **Threaded HTTP server.** Replace the one-request-at-a-time server with a worker pool, keep-alive and request size limits. Done when 200 concurrent clients get correct answers and one slow client cannot stall others.
- **TM-1102** · M · **Tree endpoint from the store.** Serve /api/tree from the persistent tree (TM-602) with lazy levels. Done when the UI browses the full-profile tree.
- **TM-1103** · M · **Trend endpoint.** Serve /api/trend from `Store::trend`, with validation and clear errors. Done when the UI draws engine answers and they match /api/reference-trend within the bound.
- **TM-1104** · M · **Raw endpoint.** Serve /api/raw with streaming output for large ranges. Done when a one-day raw range of a 20 Hz sensor streams without buffering the whole answer.
- **TM-1105** · M · **Stats endpoint.** Ingest rate, acknowledgement latency, compression ratio, store size and query latency histograms. Done when the UI status page shows them updating every second.
- **TM-1106** · M · **Binary trend responses.** An optional compact binary encoding for trend answers. Done when a 3,200 px answer is under a third of the JSON size and the UI decodes it.
- **TM-1107** · S · **API reference.** Document every endpoint with examples in docs/API.md. Done when each example is exercised by a test.
- **TM-1108** · M · **Server-sent live updates.** Push new readings for subscribed sensors to the UI at most 10 times a second. Done when a live trend updates without polling and 50 subscriptions cost under 2 % CPU.
- **TM-1109** · M · **Export endpoint.** CSV export of raw or aligned data for a selection. Done when exporting a year of 10 sensors streams in constant memory.
- **TM-1110** · S · **Health endpoint.** Readiness that turns true only after recovery completes. Done when R01 measures time to readiness from this endpoint.
- **TM-1111** · M · **Read-only mode.** Serve a store read-only (for replicas and backups) with writes refused clearly. Done when a replica serves the UI and refuses ingest.

## M12 · Web UI

A thin TypeScript client. The tree and a chart drawing reference answers exist.

- **TM-1201** · M · **Lazy tree with search.** Expand the tree one level at a time and search by tag or path. Done when the full-profile tree is usable without loading every sensor.
- **TM-1202** · L · **Zoom and pan.** Wheel zoom and drag pan on the trend chart, refetching at the new window and width. Done when zooming from ten years to one minute takes at most a handful of requests and stays smooth.
- **TM-1203** · M · **Multiple pens.** Overlay up to 10 sensors with separate scales and a legend. Done when Q04-style overlays draw correctly.
- **TM-1204** · M · **Time axis.** Readable time ticks at every zoom level from nanoseconds to decades, in UTC with optional local display. Done when tick placement is unit-tested at 20 zoom levels.
- **TM-1205** · M · **Quality and gaps on the chart.** Show gaps as breaks, uncertain spans shaded and bad readings marked. Done when a chart of a generated sensor matches the generator's event list.
- **TM-1206** · M · **Cursor readout.** Hover shows bucket first/last/min/max and counts; raw values when zoomed in. Done when the readout matches the API answer.
- **TM-1207** · M · **Live mode.** Follow the current time with server-sent updates (TM-1108). Done when a 1-hour live chart scrolls smoothly.
- **TM-1208** · L · **Saved displays.** Save and load chart layouts (pens, ranges, scales) to the store. Done when saved displays survive restart and can be shared by link.
- **TM-1209** · M · **Status page.** Ingest rate, latency, compression and storage charts from /api/stats. Done when it shows I01-style runs live.
- **TM-1210** · S · **Engine/reference toggle.** Show both answers overlaid with differences highlighted, for debugging. Done when an injected mismatch is visible.
- **TM-1211** · M · **UI browser tests.** Playwright tests that load the tree, open a ten-year chart and zoom. Done when they run headless offline against the dev profile.
- **TM-1212** · M · **Chart rendering off the main thread.** Draw in a worker with an offscreen canvas so 10 pens of 3,200 buckets stay responsive. Done when interaction stays above 50 frames a second in a browser test.
- **TM-1213** · M · **Data table view.** A keyboard-navigable table of bucket values beside the chart. Done when every value in the chart can be reached from the keyboard.

## M13 · Bars, runners and benchmarks

Keeping the checks honest as the engine grows.

- **TM-1301** · M · **Trend suite on every profile.** Make `tmtrend` run on dev and ci in CI and on full as a documented manual run with recorded results. Done when the README table is generated from runner output.
- **TM-1302** · M · **Compression sample on the full profile.** Run the checker over a random 1 % of full-profile sensors after I01. Done when C03 is measured from real store contents, not just the suite.
- **TM-1303** · L · **Benchmark harness for store budgets.** Implement measurement of every store-backed budget in `tmbench`, with warm-up, repetitions and percentiles. Done when each budget prints a measured number instead of BLOCKED.
- **TM-1304** · M · **Cold-cache measurement.** A documented way to drop caches on Linux and a fresh process per sample for Q03. Done when Q03 numbers are repeatable within 15 %.
- **TM-1305** · M · **Generator throughput.** Keep the generator at least 3× faster than the ingest budget with 4 threads, so I01 measures the store. Done when the harness check prints ok on the full profile on the target machine.
- **TM-1306** · M · **Second reference implementation.** An independent streaming downsampler that never materialises the series, cross-checked against the existing reference on 10,000 random windows. Done when both agree bit for bit.
- **TM-1307** · L · **Ten-year reference cache.** Precompute reference answers for the 40 ten-year queries per profile into a file with a digest, so the suite does not regenerate 5 M readings per query. Done when the full-profile suite runs in under 10 minutes and the cache is rebuilt if the generator digest changes.
- **TM-1308** · M · **Budget history.** Append every bench run to a local results file and chart trends. Done when a regression of 10 % on any met budget is flagged.
- **TM-1309** · S · **Results in the README.** A script that rewrites the README status table from runner output. Done when the table cannot drift from real numbers.
- **TM-1310** · M · **Generator digests for ci and full.** Pin digests for every profile, checked by a slow test. Done when a one-bit generator change fails all three.
- **TM-1311** · L · **Adversarial signal set.** Extra generated cases aimed at compressor and rollup edge cases: readings exactly on bucket and cell boundaries, equal min/max ties, NaN-free extremes near limits, gaps exactly two periods long. Done when the trend and compression suites include them and pass.
- **TM-1312** · XL · **Full-scale verification run.** On the target 4-core machine: backfill the archive, run I01, sample compression, run the trend suite and every budget, and record the results in the README. Done when the run completes unattended and every reported number comes from it.
- **TM-1313** · L · **Sampled crash suite on the full profile.** Run a sample of crash points during full-profile ingest and recovery. Done when 100 sampled kills lose nothing acknowledged and R01 holds for each.

## M14 · Operations and data movement

What a site needs to run it for years.

- **TM-1401** · M · **Configuration file.** One documented config file for store path, ports, memory limits and durability. Done when every option has a test or a documented manual check.
- **TM-1402** · L · **Store-and-forward producer.** A producer that buffers to local disk when the historian is unreachable and drains in order afterwards. Done when a one-hour outage drains without loss or duplication.
- **TM-1403** · L · **Replication to a second store.** Ship sealed segments and the log tail to a read-only replica. Done when the replica answers the trend suite identically within a stated lag.
- **TM-1404** · M · **Metrics about itself.** Record Tidemark's own ingest rate, latency and storage as sensors in its own tree. Done when the status page reads them like any other sensor.
- **TM-1405** · M · **Log output.** Structured logs with levels and rate limiting for repeated errors. Done when a flood of bad batches produces one summary line per minute.
- **TM-1406** · S · **Command-line help.** Every tool prints usage and exits non-zero on bad arguments. Done when a test runs each tool with bad arguments.
- **TM-1407** · M · **Linux packaging.** A systemd unit and install script that run offline. Done when a clean machine runs the dev profile end to end from the install script.
- **TM-1408** · L · **Batch import from CSV.** Import historical CSV exports with column mapping, unit conversion and quality mapping through the backfill path. Done when a generated 1 GB CSV imports and matches the reference.
- **TM-1409** · M · **Data quality report.** Find stuck, noisy and silent sensors across the archive and list them with time ranges. Done when every generated flatline and outage longer than a day is reported.
