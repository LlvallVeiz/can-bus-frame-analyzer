# Design

## Architecture

```
include/can/   public headers (frame, candump, dbc, decode, stats, json)
src/           one .cpp per header + main.cpp (CLI)
tests/         hand-checkable unit tests, no framework dependency
examples/      vehicle.dbc + drive.log (+ deterministic generator)
tools/         make_preview.py — preview figure from CLI JSON output
```

The library has zero third-party dependencies: C++17 standard library only
(`std::regex` for DBC lines, hand-rolled JSON emission). The CLI is a thin
shell over the library, so every number it prints is unit-testable.

## Data flow

`candump log ──parse_candump──▶ vector<Frame> ──compute_stats──▶ BusStats`
`DBC file ──parse_dbc──▶ Database ──decode_frame──▶ physical signal values`

## Key decisions

### candump parsing (`src/candump.cpp`)
- Accepts `(timestamp) iface ID#DATA`, a missing timestamp, RTR frames
  (`123#R`, `123#R8`) and linux-can error frames (id with `CAN_ERR_FLAG`
  0x20000000). Blank lines and `#` comments are skipped.
- Strict validation with line numbers in errors: odd-length hex, payload
  > 8 bytes (classic CAN), a 3-digit id above 0x7FF (candump zero-pads
  extended ids, so a bare `800#…` is malformed, not extended), bad
  timestamps. A log that parses is a log you can trust downstream.

### DBC subset (`src/dbc.cpp`)
- Parses `BO_` messages and `SG_` signals (start bit, length, `@0/@1` byte
  order, sign, factor/offset, min/max, unit). The 0x80000000 extended-id
  flag is stripped and remembered. All other sections (`NS_`, `BU_`, `VAL_`,
  `CM_`, attributes, …) are ignored — including look-alikes such as
  `BO_TX_BU_` inside the `NS_` symbol list.
- Malformed `BO_`/`SG_` lines throw with their line number instead of being
  silently dropped: a half-parsed database decodes wrong values quietly.

### Signal decoding (`src/decode.cpp`)
- DBC bit position `p` maps to payload byte `p/8`, bit `p%8` from the LSB,
  so position 7 is the MSB of byte 0.
- Intel (`@1`): start bit is the LSB; following bits ascend.
- Motorola (`@0`): start bit is the MSB; the walk descends within the byte
  and jumps +15 to the next byte's MSB (the DBC "sawtooth"). This makes a
  `23|16@0` signal exactly bytes 2–3 big-endian, and a `7|12@0` signal the
  top 12 bits of bytes 0–1 — both covered by hand-checked tests.
- Signed signals are sign-extended; physical value = raw × factor + offset;
  values outside the DBC [min|max] range are flagged (`in_range`), not
  clamped. A signal that does not fit the payload throws `out_of_range`.

### Statistics (`src/stats.cpp`)
- Per-id count, rate, period mean / min / max and jitter (population
  standard deviation of inter-frame periods). RTR frames count toward their
  id (with a separate `rtr_count`); error frames are counted but excluded
  from load estimation.
- Bus load uses estimated on-wire bits: 47 + 8·DLC (standard) or
  67 + 8·DLC (extended), plus a **worst-case stuff-bit allowance**
  `floor((stuffable − 1)/4)`. This is an upper-bound approximation — real
  stuffing depends on the bit pattern — and is labelled as an estimate in
  every output. A standard 8-byte frame is thus 135 bits.
- A 20-bin load timeline is included in JSON output for plotting.

### JSON output
Hand-rolled emitters (`src/json.cpp`) with proper string escaping and
full-precision timestamps, so the tool composes with `jq`, Python, etc.
`tools/make_preview.py` consumes exactly this JSON — the preview figure
cannot drift from the tool's own numbers.

## Limitations

- Classic CAN only: no CAN FD (payload > 8 bytes is rejected), no CAN XL.
- DBC subset: no multiplexed signals (`SG_ … m0/M`), no value tables
  (`VAL_`) decoding, no signal groups or attributes.
- Bus load is a worst-case-stuffing estimate, not a measurement; error
  frames contribute 0 estimated bits.
- Timestamps are taken as-is from the log; out-of-order logs produce
  negative periods (visible in period min) rather than being re-sorted.
