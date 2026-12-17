# Experiment B · Focused load sweep

[All results](../../README.md) · [Run protocol](../../../docs/extension.md) · [Algorithm definitions](../../../docs/vaaa-family.md)

**Window Practical had the lowest mean deadline miss rate at all five loads.** It also delivered higher mean TCP throughput than Four-Delay at every load. Compared with VAAA Practical, Window Practical gave up throughput at B8 through B20. At B20 its missing rate reached 11.96% versus 8.96% for Practical, even as its combined late-or-missing rate fell.

Each cell shows **4 ms miss rate / total TCP download Mbps**. Lower miss rates and higher throughput are preferable. Each row averages five matched RngRuns equally.

| Load | VAAA Window Practical | VAAA Practical | Four-Delay |
|---|---:|---:|---:|
| B4 | 10.94% / 121.02 | 11.16% / 120.04 | 12.63% / 115.00 |
| B8 | 21.42% / 171.48 | 22.84% / 174.60 | 21.93% / 162.27 |
| B12 | 18.42% / 240.14 | 19.97% / 249.49 | 20.39% / 231.27 |
| B16 | 28.52% / 269.89 | 30.96% / 288.67 | 31.09% / 235.38 |
| B20 | 33.27% / 298.75 | 36.13% / 330.12 | 36.03% / 263.36 |

## Scope

The patched ns-3.48 simulation used 16 APs and AP-only control for 60 seconds of traffic per case. BN denotes N mobile voice uplinks and N TCP downloads across the network. B uses continuous traffic without voice priority. The five loads, three algorithms and RngRun 6–10 form 75 cases in 25 matched groups. The runner checked creation schedules and initial station positions within each group. The two extra ideal-information B4 timing checks are excluded.

All 75 cases use release `20545bf132e6`. These are the completed `B-focused` cases, a subset of the 275-case five-method B design. Do not add the two counts or pool this batch with historical runs. The means describe five runs per load, with variation between seeds. They do not establish a win on every individual run.

## Files

- [Summary](summary.csv) gives the 15 method and load means. The miss rate includes late first receipts and missing packets among attempts with complete deadlines. P95 is the mean of per-run 95th percentiles among received packets.
- [Runs](runs.csv) and [flows](flows.csv) contain the 75 collected records and 900 per-flow records. Phase −1 denotes continuous voice. Use scenario, run and method as the run key.
- [Paired differences](paired.csv) subtract the named control from Window Practical within each RngRun, then average. Rate differences are in percentage points. The counts compare misses across the five pairs.
- [Timing](timing.csv) records per-process elapsed seconds, CPU seconds and peak resident memory in KiB. The run used up to four workers on one machine. Overlapping durations do not add up to batch elapsed time. Hardware and scheduling influence these measurements.

The tracked tables contain derived metrics. Packet traces and member ZIPs are retained locally.
