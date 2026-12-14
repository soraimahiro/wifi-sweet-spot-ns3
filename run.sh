#!/bin/bash
# Optional VAAA smoke test on patched ns-3.48. Excluded from team results.
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p out/vaaa-smoke
OUT=$(mktemp -d "$PWD/out/vaaa-smoke/run.XXXXXX")
echo "VAAA smoke test in $OUT"

ARGS=(
  --simulationTime=10
  --numberVoIPupload=2
  --numberTCPdownload=2
  --nodeMobility=2
  --constantSpeed=1
  --number_of_APs=4
  --number_of_APs_per_row=2
  --distance_between_APs=50
  --arpAliveTimeout=1.0
  --outputFileName=smoke
  --outputFileSurname=test
  --rateModel=Ideal
  --writeMobility=0
  --numChannels=4
  --verboseLevel=1
  --printSeconds=1
  --channelWidth=20
  --propagationLossModel=2
  --powerLevel=-3
  --prioritiesEnabled=0
  --RtsCtsThreshold=0
  --algo=vaaa
  --nativeCohortAudit=1
  --timeMonitorKPIs=0.25
  --latencyBudget=0.004
)

./ns3 run --cwd "$OUT" "scratch/wifi-sweet-spot/cc/sweet-spot-paper.cc ${ARGS[*]}" 2>&1 \
  | tee "$OUT/run.log"
