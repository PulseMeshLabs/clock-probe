# Standalone clock probe — builds a static binary that reads CLOCK_REALTIME
# directly, so the runtime image needs no shell tooling (no `date`, no coreutils).
# Base image is irrelevant to the result (clock_gettime is a kernel/runtime call);
# we use the same Alpine you tested on so it's apples-to-apples.
FROM alpine:3 AS build
RUN apk add --no-cache gcc musl-dev
COPY clockprobe.c /clockprobe.c
RUN gcc -O2 -static -o /clockprobe /clockprobe.c

FROM alpine:3
COPY --from=build /clockprobe /usr/local/bin/clockprobe
# Loops, printing a verdict every few seconds. Set PROBE_ONCE=1 for a one-shot.
ENTRYPOINT ["/usr/local/bin/clockprobe"]
