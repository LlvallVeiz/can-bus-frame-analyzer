# Research notes

Sources consulted for the CAN frame format, the candump log format, and the
DBC signal-description format. Only well-established references are cited.

## CAN protocol

- **Bosch, "CAN Specification Version 2.0" (1991)** — the original protocol
  definition: standard (11-bit) and extended (29-bit) identifiers, data /
  remote / error frames, bit stuffing after five consecutive equal bits in
  the SOF-to-CRC-sequence field, CRC, ACK, EOF and interframe space. The
  frame-length arithmetic in `src/stats.cpp` (47 + 8·DLC bits standard,
  67 + 8·DLC extended, before stuff bits) follows this layout.
  <https://www.bosch-semiconductors.com/ip-modules/can-protocol/>
- **ISO 11898-1:2015, "Road vehicles — Controller area network (CAN) —
  Part 1: Data link layer and physical signalling"** — the standardized
  successor of the Bosch specification, including classic CAN and CAN FD.
  This project implements classic CAN only (payload ≤ 8 bytes).
  <https://www.iso.org/standard/63648.html>

## candump log format (Linux SocketCAN)

- **Linux kernel documentation, "SocketCAN"** — describes the CAN network
  subsystem, error frames (`CAN_ERR_FLAG`, 0x20000000) and frame flags.
  <https://www.kernel.org/doc/html/latest/networking/can.html>
- **linux-can/can-utils** — the `candump` tool whose log format this project
  parses: `(timestamp) interface ID#DATA`, RTR frames printed as `ID#R` /
  `ID#R<dlc>`, extended ids zero-padded to 8 hex digits.
  <https://github.com/linux-can/can-utils>

## DBC signal database format

- **Vector Informatik, CANdb++ / DBC file format** — the de-facto standard
  text format describing messages (`BO_`) and signals (`SG_`): start bit,
  length, byte order (`@1` Intel/little-endian, `@0` Motorola/big-endian),
  sign (`+`/`-`), factor/offset scaling, min/max and unit. Extended message
  ids carry the 0x80000000 flag in the `BO_` id field. Vector's product page
  for its CAN analysis tooling: <https://www.vector.com/int/en/products/products-a-z/software/canalyzer/>
- **cantools documentation** — an open-source DBC parser whose docs describe
  the same `BO_`/`SG_` subset and the Intel vs Motorola start-bit convention
  (LSB position for Intel, MSB position in "sawtooth" numbering for
  Motorola) implemented in `src/decode.cpp`.
  <https://cantools.readthedocs.io/en/latest/>
- **CSS Electronics, "CAN DBC File Explained"** — a practical walkthrough of
  DBC sections (`VERSION`, `NS_`, `BU_`, `BO_`, `SG_`, `VAL_`, …) and signal
  scaling; this parser intentionally handles only the `BO_`/`SG_` subset and
  ignores the rest.
  <https://www.csselectronics.com/pages/can-dbc-file-database-intro>

## Bus-load estimation

Bus load is estimated, not measured: frame lengths follow the Bosch/ISO
layout above, plus a worst-case stuff-bit allowance of
`floor((stuffable_bits - 1) / 4)` where the stuffable field runs from SOF
through the CRC sequence. Real stuffing depends on the actual bit pattern,
so the reported load is an upper bound — see `docs/DESIGN.md`.
