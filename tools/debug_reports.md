# Reading a ModernCore diagnostic report

Use `/mc debug 20` to record gameplay and `/mc debug stop` to finish early. The existing upload settings still apply. In online builds the automatic session runs for 10 seconds at three-minute intervals when telemetry is enabled and the game is in the foreground. A manual capture takes priority. A background report omits the stack sampler, per-tick trace and one-frame dump.

Use the offline reader to extract numeric diagnostics for the last session. The optional time is in seconds from the start of the capture.

```sh
python tools/inspect_report.py ModernCore.log --at 8.3
```

Check `build` first. Compare clean embedded revisions with the local checkout. An older report can still identify a useful scenario. Missing fields in older reports give no evidence about the current build. A PE match alone is tentative.

## Timing and coverage

* `MC_LATENCY` summarizes focused render intervals and active full SIM ticks separately. Percentiles use nearest rank and the observed upper endpoint of each bin, with up to about 1.6% binning error after rounding to microseconds. The lows are 1,000,000 divided by p99 and p99.9 in microseconds. A low of −1 means fewer than 100 or 1,000 eligible samples. `stalls50` counts intervals of at least 50 ms. Focused SIM gaps of 500 ms or more have their own group.
* `MC_TIMING_V1` separates ticks within and over the current target, uncapped ticks and focused gaps. The comparison uses wall time excluding pacing. Only valid scene windows contribute to game, scene and post averages. Game includes preparation before the first scene. The previous Present belongs to the same start-to-start interval. Timers can overlap. Never add world, shader, readback or wait costs to their parent phases.
* `MC_CPU` gives sampler status and estimated wall cost of stack walks. The separate OS thread times include actual CPU usage. A sampled stack can show a blocked call. Sample count alone cannot establish how long it blocked.
* `MC_PRESENT` measures GPU pacing waits. `MC_GPU` uses existing asynchronous timestamps for sampled SIM executions, grouped by retained geometry, skin, custom shaders, fixed-function emulation and offscreen work. `peakSeq` is the originating sequence. Saturated and invalid sets stay out of averages. Zero samples means unavailable. GPU estimates on display spikes can be smoothed or delayed.
* `MC_MEMORY` summarizes once-per-second process snapshots. Private memory, working set, free address space and page fault counts describe different resources. Page faults include soft faults. A single increase does not establish a leak.

## Manual activity

`MC_TRACE_V1` keeps up to 8,192 ticks and 1 MiB of CSV. `MC_ACTIVITY_V1` uses 160 to 512 KiB of associated details. Both retain a chronological suffix. Check `omitted` and `unmatchedExec`. The reader joins the two tables only when both frame and sequence match throughout the suffix. Full-session group totals and the ten worst work ticks survive wrapping. The manual `MC_INCIDENT` rows include their timing, readback, shader and model context.

* Activity durations are in microseconds. The sync, submit and main pause columns time message-pumping waits. The free-slot wait is measured separately. Readback includes surfaces and vertex and index buffers. `before_copy` includes queueing and setup. Map can overlap the caller's wait.
* `shader_key` identifies the slowest observed shader request on the presenting thread. `shader_max` measures its full duration. A first lookup miss can include waiting for prewarm, a second lookup, compilation and shader creation.
* `input_mask` uses bits 1, 2, 4 and 8 for observed game movement state, disabled controls, aim and a renderless tick. `move_x` and `move_y` are the last game movement axes. A zero mask means no observation. `vehicle_step_mm` uses −1 when unavailable. `cut_mask` uses 1 for vehicle and 2 for camera discontinuities.
* `cf_mode` records the last observed colour filter mode for the command sequence. −1 means no observation, 0 no active filter, 1 folded pass and 2 in-shader. Divide `cf_r`, `cf_g` and `cf_b` by 10,000. Skin counts cover capture and observed draw submission. They cannot prove that a particular model was visible on screen.

The reader limits its output to known fields. Treat the original log and attachments as private when sharing results.
