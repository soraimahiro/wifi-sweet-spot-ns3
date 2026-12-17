# Research guide

[English overview](../README.md) · [繁體中文](../README.zh-TW.md)

## Current contribution · VAAA

| Task | Start here |
|---|---|
| Understand the four variants | [Timing, jitter and local observations](vaaa-family.md) · [Original VAAA decision rule](vaaa.md) |
| Find the simulation drivers | [Paper A and B](../cc/sweet-spot-paper.cc) · [S1–S4](../cc/wifi-realistic-scenarios.cc) · [Talk spurts](../cc/spurt-source.h) |
| Follow a decision into the MAC | [Ideal](../lib/vaaa.cc) · [AP sensing](../lib/local-vaaa.cc) · [AP policy](../lib/local-policy.h) · [Window](../lib/arrival-window.h) · [Runtime patch](../runtime/ns-3.48.patch) |
| Run the AP-only study | [English](extension.md) · [繁體中文](extension-zh.md) · [Runner](../tools/extension.py) |
| Read the results | [Data and coverage](../results/README.md) · [Study log](extension-results.md) · [Presentation notes](research-progression.md) |

## Previously presented method · Four-Delay

[Controller](../lib/ampdu-controller.cc) · [Delay history experiment](DELAY_HISTORY_STUDY.md) · [Previous team benchmark](previous-team-results.md)

## Paper reproduction

[Standalone commands and citation](reproduction/README.md) · [中文指令](reproduction/README.zh-TW.md) · [Report](reproduce_report.md) · [Test mapping](PAPER_TESTS.md) · [Historical source](../legacy/README.md)

## Archived study plans

The [original VAAA study](vaaa-study.md) and [中文分工](TEAM_GUIDE.md) describe the 715-case design with different station controls. [Experimental design](experiment_design.md), [historical notes](history.md) and the [Frame experiments](frame-results.md) preserve earlier work. These plans have separate settings and result definitions.
