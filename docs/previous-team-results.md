# Previous team benchmark

Four supplied archives, 145 realistic summaries and 73 paper B rows. No A runs were supplied. No data below are Frame balanced results. The S1/S2 assignments match the new plan for all 90 historical cases. All realistic summaries identify f503484. The newer S3 downlink QoS fix changes the roaming comparison. Rerun S3 baselines together. All historical S3 runs recorded six handoffs.

## Realistic scenarios

Arithmetic means over five runs. TCP is bulk Mbps. Voice P95 is the mean of per-run pooled received-packet percentiles in ms. Late is the share of received voice packets above 4 ms. Loss is separate.

| Scenario | Method | Scope | TCP | P95 | Late % | Loss % |
|---|---|---|---:|---:|---:|---:|
| s1 | always | primary | 40.956 | 9.889 | 48.118 | 0.000 |
| s1 | four-delay | AP only | 40.282 | 8.126 | 36.143 | 0.000 |
| s1 | four-delay | primary | 40.350 | 8.086 | 36.553 | 0.000 |
| s1 | m1 | AP only | 40.356 | 8.253 | 36.288 | 0.000 |
| s1 | m1 | primary | 40.125 | 8.156 | 37.353 | 0.000 |
| s1 | m2 | AP only | 40.008 | 8.340 | 34.363 | 0.000 |
| s1 | m2 | primary | 40.015 | 8.150 | 33.368 | 0.000 |
| s1 | noagg | primary | 14.993 | 1.493 | 0.000 | 0.000 |
| s2a | always | primary | 58.489 | 8.754 | 46.539 | 0.000 |
| s2a | four-delay | primary | 57.616 | 7.142 | 34.750 | 0.000 |
| s2a | m1 | primary | 57.825 | 7.232 | 35.652 | 0.000 |
| s2a | m2 | primary | 57.656 | 7.158 | 32.883 | 0.000 |
| s2a | noagg | primary | 21.293 | 1.432 | 0.000 | 0.000 |
| s2b | always | primary | 61.172 | 32.612 | 86.137 | 0.000 |
| s2b | four-delay | primary | 22.883 | 95.191 | 50.691 | 0.000 |
| s2b | m1 | primary | 22.883 | 95.191 | 50.691 | 0.000 |
| s2b | m2 | primary | 21.988 | 95.209 | 50.408 | 0.000 |
| s2b | noagg | primary | 21.407 | 98.297 | 50.392 | 0.000 |
| s3 | always | primary | 110.385 | 36.525 | 68.979 | 14.400 |
| s3 | four-delay | no reset | 53.081 | 80.895 | 47.520 | 5.026 |
| s3 | four-delay | primary | 53.081 | 80.895 | 47.520 | 5.026 |
| s3 | m1 | primary | 86.237 | 79.901 | 50.793 | 5.071 |
| s3 | m2 | primary | 81.264 | 81.003 | 47.648 | 5.238 |
| s3 | noagg | primary | 42.638 | 96.636 | 49.633 | 5.109 |
| s4 | always | primary | 9.836 | 10.871 | 51.240 | 0.000 |
| s4 | four-delay | primary | 0.545 | 9.873 | 48.250 | 0.000 |
| s4 | m1 | primary | 0.513 | 9.963 | 48.330 | 0.000 |
| s4 | m2 | primary | 0.334 | 9.881 | 48.358 | 0.000 |
| s4 | noagg | primary | 0.064 | 10.081 | 48.818 | 0.000 |

## Paper B

60 seconds, runs 1–3. The no-aggregation file lacks N=16/run 1 and N=20/run 2. Leave them missing. There is no N=40 result in these archives. For matched comparisons restrict every method to shared run IDs. This table reports available cases.

| Test | N | Runs | TCP Mbps | Mean voice latency ms |
|---|---:|---|---:|---:|
| test411 | 4 | [1, 2, 3] | 64.238 | 2.415 |
| test411 | 8 | [1, 2, 3] | 101.031 | 2.183 |
| test411 | 12 | [1, 2, 3] | 128.325 | 5.444 |
| test411 | 16 | [2, 3] | 175.293 | 6.461 |
| test411 | 20 | [1, 3] | 136.834 | 7.865 |
| test412 | 4 | [1, 2, 3] | 133.086 | 6.455 |
| test412 | 8 | [1, 2, 3] | 222.315 | 3.531 |
| test412 | 12 | [1, 2, 3] | 236.855 | 18.804 |
| test412 | 16 | [1, 2, 3] | 327.059 | 16.221 |
| test412 | 20 | [1, 2, 3] | 306.056 | 19.230 |
| test431 | 4 | [1, 2, 3] | 128.311 | 3.217 |
| test431 | 8 | [1, 2, 3] | 209.822 | 2.603 |
| test431 | 12 | [1, 2, 3] | 202.907 | 7.992 |
| test431 | 16 | [1, 2, 3] | 276.924 | 8.332 |
| test431 | 20 | [1, 2, 3] | 239.424 | 8.992 |
| test521 | 4 | [1, 2, 3] | 127.786 | 2.742 |
| test521 | 8 | [1, 2, 3] | 213.641 | 2.496 |
| test521 | 12 | [1, 2, 3] | 197.407 | 6.082 |
| test521 | 16 | [1, 2, 3] | 265.176 | 6.732 |
| test521 | 20 | [1, 2, 3] | 237.160 | 7.524 |
| test_four_delay | 4 | [1, 2, 3] | 129.979 | 3.117 |
| test_four_delay | 8 | [1, 2, 3] | 209.054 | 2.550 |
| test_four_delay | 12 | [1, 2, 3] | 206.753 | 7.707 |
| test_four_delay | 16 | [1, 2, 3] | 268.663 | 8.148 |
| test_four_delay | 20 | [1, 2, 3] | 235.062 | 8.382 |

## Input fingerprints (SHA-256)

- member1_exp2.tar.gz — `58a2ecb084726d34d7a2f5b0b68d6859467539be8ebf7a5e77eaab115be27c7b`
- member2_s1_s4.tar.gz — `88748f443ce103cff5de9317545bab28b7c9c5514c5ae9712dc5072153536eb1`
- member3_s2.tar.gz — `a9d8ebeb19ed22205dbf59bf34e479f4154fa4e47b0073183db79503f765e698`
- member4_s3.tar.gz — `4d86937f2ad2e55275876ef128792c0687484e44d1a9b16d7583667b4079128a`
