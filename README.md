# clockprobe — standalone CLOCK_REALTIME probe

A ~60-line C program that proves whether a host's wall clock advances continuously
or in coarse steps. It reads `CLOCK_REALTIME` directly via `clock_gettime(2)` — **no
`date`, no coreutils, no BusyBox `%N`** — so the result reflects the host/runtime
clock, not shell tooling. Built to diagnose the Bunny Magic Containers hosts whose
`CLOCK_REALTIME` only updates at ~1 Hz.

It is deliberately separate from pmtime: a single static binary, nothing else, so
there's no app complexity to attribute the behavior to.

## Why not `date +%s.%N`?

Two reasons that test misleads:
1. **BusyBox `date` doesn't implement `%N`** — you get an empty string after the
   `.`. That's a missing feature, *not* a frozen clock. Installing GNU coreutils
   only changes whether `%N` prints; it doesn't change the clock.
2. **The bug is per-host** (luck of which host you land on within a PoP). A single
   `date` run on one healthy host looks fine and "clears" nothing.

This probe sidesteps both: it reads the clock itself and prints a clear verdict.

## Prebuilt image

CI publishes a multi-arch (amd64/arm64) image on every push to `main`:

```
ghcr.io/pulsemeshlabs/clock-probe:latest
```

```bash
docker run --rm -e PROBE_ONCE=1 ghcr.io/pulsemeshlabs/clock-probe:latest
```

## Build & run locally

```bash
docker build -t clockprobe .
docker run --rm -e PROBE_ONCE=1 clockprobe
```

## What you'll see

Healthy host — fractional seconds advance every line, verdict OK:

```
[?/host] six raw CLOCK_REALTIME reads, ~100ms apart:
    1782480034.907469000
    1782480035.008709000
    1782480035.113895000
    ...
[?/host] VERDICT: OK — fine-grained; smallest step 0.000045 ms (~22000000.00 Hz updates), ...
```

Degraded host — the same second repeats and then jumps a whole second, verdict BAD:

```
[il/host] six raw CLOCK_REALTIME reads, ~100ms apart:
    1782471522.000000000
    1782471522.000000000
    1782471522.000000000
    1782471523.000000000   <- jumped 1s
    1782471523.000000000
    1782471523.000000000
[il/host] VERDICT: BAD — quantized/cached clock; smallest step 1000.000000 ms (~1.00 Hz updates), ...
```

`smallest step` is the clock's effective resolution; `~Hz` is its update rate. A
healthy clock steps in nanoseconds (millions of Hz); the degraded hosts step ~1 s
(~1 Hz).

## Deploying on Bunny to catch a bad host

The probe loops by default, printing a verdict every few seconds, so you can leave
it running and watch the logs.

1. Build and push the image to your registry, then create a Magic Container from it.
2. **Pin it to the region where you saw the failure first (IL)** — that's the
   fastest way to get a clean `BAD … ~1.00 Hz` line for the ticket.
3. Because it's per-host, **scale it up / restart it a few times** to land on
   different hosts within a PoP. Each instance prints its own host id and verdict;
   collect the ones that report BAD.
4. Hand Bunny the BAD verdict lines (region + host id + measured rate) alongside an
   OK line from a healthy host — same image, same Alpine base, different host.

## Environment variables

- `PROBE_ONCE=1` — run a single cycle and exit (default: loop forever).
- `BUNNYNET_MC_REGION` / `PMTIME_REGION` — labels the output with the region (Bunny
  sets `BUNNYNET_MC_REGION` automatically).
