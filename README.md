# VAAA for Wi-Fi A-MPDU aggregation

[繁體中文](README.zh-TW.md) · [Team instructions](docs/vaaa-study.md) · [Algorithm and pilots](docs/vaaa.md) · [Experiment design](docs/experiment_design.md)

VAAA limits the airtime of competing aggregates when voice is waiting or expected soon. It estimates the next arrival from the last packet gap. The study measures the trade-off between voice deadlines and bulk throughput against Four-Delay and six other configurations.

## Run your assigned block

Use the **[patched ns-3.48 setup](docs/vaaa-study.md#setup-once-per-member)** first. Start in the ns-3 root. Replace 1 with your member number (1–5). Each member uses one RngRun for all methods and scenarios.

~~~bash
member=1
study=scratch/wifi-sweet-spot/tools/vaaa_study.py
python3 "$study" "$member"             # preview only
python3 "$study" "$member" --run --jobs 4
python3 "$study" "$member" --pack
~~~

Send the printed ZIP from `out/vaaa-study/`. The runner verifies **143 cases per member**, including 18 VAAA and 19 Four-Delay runs. Across five members the study covers 715 cases. Use `--check` to inspect a block without starting or packing any simulations.

## Research and reproduction

- [Controller](lib/vaaa.cc) and [runtime patch](runtime/ns-3.48.patch). Both simulators select VAAA with `--algo=vaaa`. The [study runner](tools/vaaa_study.py) sets every controller explicitly.
- [Paper A and B](cc/sweet-spot-paper.cc) cover one AP and 16 APs. B uses even N from 2 to 20 plus a separate N = 40 stress test.
- [S1–S4](cc/wifi-realistic-scenarios.cc) cover mixed traffic, priority isolation, roaming and co-channel interference.
- [Collection and plots](docs/vaaa-study.md#collection-and-analysis). [Pilot measurements](docs/vaaa.md#development-checks) are separate from the formal benchmark.
- [Historical experiments](docs/history.md) include the original paper launchers and earlier results. Keep their output separate from the VAAA study.

## Citation

If you use this code, please cite the next research article (final reference still pending):

Jose Saldana, Omer Topal, Jose Ruiz-Mas, Julian Fernandez-Navajas, "Finding the Sweet Spot for Frame Aggregation in 802.11 WLANs," in IEEE Communications Letters, vol. 25, no. 4, pp. 1368-1372, April 2021, doi: [10.1109/LCOMM.2020.3044231](https://doi.org/10.1109/LCOMM.2020.3044231)

https://ieeexplore.ieee.org/document/9291427

Author's self-archive version: https://github.com/wifi-sweet-spot/ns3/blob/main/LCOMM3044231_authors_version.pdf
