# CMP625 | Reliability-aware parent selection for RPL

A stationary wireless sensor network experiment using OMNeT++ 6.5 and INET 4.6.

## Routing changes

| File | Decision rule |
| --- | --- |
| [Stock.cc](Stock.cc) | Models MRHOF. Switch to a usable alternative if it saves at least 192 units or stays cheaper for over 600 seconds. An unavailable parent triggers reselection. |
| [V3.cc](V3.cc) | Adaptive hysteresis. A rise of at least 0.5 ETX triggers margins of 288, 192 and 128 units. The first two stages last four seconds each, or two seconds under severe degradation. |
| [RA.cc](RA.cc) | Evaluates Stock first and adds a reliability check for persistent beacon loss. |

V1 and V2 support earlier regression tests. Only Stock, V3 and RA enter the measured comparison. See [NOTICE](NOTICE) for the Contiki license and attribution.

## Build and run

Use Bash, Python 3 and g++ with C++17 on Linux or WSL. The offline checks require no simulator. For network runs activate OMNeT++ with a release build of INET and set INET_ROOT. Alternatively the launcher uses Nix and opp-env, potentially installing dependencies in a local environment. This requires Nix, Python venv support and network access.

```bash
bash package.sh
python3 CMP625_RA.zip --check

# Choose one simulation command below
python3 CMP625_RA.zip                 # Runs the 51-case pilot for seed 623455
python3 CMP625_RA.zip --gui           # Qtenv, RA, 80% for 90 s (optional --variant Stock or V3)
python3 CMP625_RA.zip --seed 623456   # Runs one validation seed
python3 CMP625_RA.zip --validate      # Runs all ten validation seeds sequentially (510 simulations)
```

Check the pilot before the long batch. The launcher uses a new study directory each time and keeps full logs. Allow several GB free for validation. Each measured seed produces RA-results-*.zip beside the launcher. If a run fails, inspect RA-check-*.zip. The optional validation batch also writes a compact RA-validation-*.zip. Validation excludes pilot seed 623455. Each seed changes the simulation seed and the loss draws. All policies within a seed receive matched schedules.

## Study design

30 stationary nodes. 1 gateway, 9 relays and 20 sensors. 12640 reports per run. Sensor 22 sends once per second and uses relay 1 before the event. Compare the same 120 reports from 300 to 420 simulated seconds, including post-event time. The primary comparison is 80% nominal retention for 90 s versus Stock. Inspect each seed. Fewer lost reports and fewer switches are desirable. A switch is not assigned a synthetic penalty. Each batch includes 17 scenarios x Stock/V3/RA, plus a separate connectivity preflight.
- Stable and flat 90/80/70/60/40/0 percent retention for 20 and 90 s, starting at 300 s.
- Brief 60% for 5 s. Cycling 60% for 10 s then 100% for 10 s, repeated over 90 s.
- Imperfect has 80% primary and 90% alternative retention for beacons and data.
- Asymmetric has 80% primary, healthy alternative beacons and 60% alternative data retention.
Impairment is applied after UDP receipt on the first hop only. It cannot simulate additional radio retries or energy. Four blocks of 90 time-indexed bits apply to primary beacons, primary reports, other beacons, other reports. Alternative paths share their block. The percentages are probabilities. Counts vary. The model uses adapted MRHOF over UDP/IPv4 with one-second advertisements, not full IPv6 RPL.

## Policy

RA.cc extends Stock.cc. All nodes using RA count the previous 10 beacon slots. With <9 hits for at least 5 elapsed seconds, a still-usable parent can be replaced by an acceptable candidate with at least 15 percentage points better reception (two hits at this resolution) and a path cost at least 16 units lower (0.125 ETX on this scale). Lowest qualifying path cost wins. After a switch, the 15 s cooldown applies only to extra RA decisions. Stock switching and emergency expiry always retain priority. Recovered links cancel the persistence timer. The decision receives no loss schedule or future samples.

## Results

output/paired.csv reports sensor 22 delivery, first change, ra_extra_switches and success-only delay. Positive extra_delivered_vs_stock favors RA or V3. output/summary.csv group all covers the full network. Inspect target.csv and raw logs for individual events. For cycling, active_slots includes the entire 90 s event envelope. An RA switch during recovery can reflect stale observations.

## Offline replay

Run `python3 replay.py` to generate replay.csv using the same policy code and loss schedules. This screening model omits MAC, radio, delay and congestion. Use fresh seeds for independent evaluation after tuning.
"# CMP625-RA-RPL" 
