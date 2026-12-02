# Optional NBT validation helpers

These two source-only helpers support the diagnostic-data and patch-inspection portions of the November 30 validation. **Neither helper is required to select a firmware profile, build IDEmu, cold-boot the HMI, or check ordinary controller input.** They contain no BMW binaries, firmware bytes, VIN, owner consent, credentials, or vehicle captures. The original `PRIVATE` comments describe their historical test-only role and are retained for source identity; these are not production diagnostic tools.

The application bundles, XML/resources, workers, stock dependencies, coding, and firmware must be supplied separately. These files do not reconstruct the private combined application snapshots behind every row of the historical matrix.

## Host-only check

Run the following from this directory. They were checked with host Clang on December 2, 2026. The self-test calls the UDS handler directly and returns before `socket()`; it starts no listener and connects to nothing.

```sh
clang -std=c99 -O2 -Wall -Wextra -Werror fake-gateway.c -o fake-gateway-host
./fake-gateway-host --self-test
clang -std=c99 -O2 -Wall -Wextra -Werror read-words.c -o read-words-host
```

The expected self-test output is `synthetic gateway self-test passed`. It checks accepted and rejected measurement definitions, sample responses, rejected identity reads, and rejection of clear/write/control/routine services. It does not validate a QNX executable, the socket framing, or an application/phone session. Do not run the host gateway without `--self-test` for this check. The read helper can be compiled on the host, but its process-memory use is for the QNX guest.

## QNX build requirements

The recorded native helpers are ARM little-endian QNX executables. The gateway imports `libsocket.so.3` and `libc.so.3`; the read helper imports only `libc.so.3`. Neither needs BMW AppFramework/Core headers or libraries.

Use a matching, licensed QNX ARM toolchain and sysroot. The original exact standalone helper compiler command was not retained. This is an **example cross-compile command, not a command re-run in the December 2 audit**; the historical application toolchain used QNX GCC 4.9.4 with this target prefix:

```sh
QNX_CC=arm-unknown-nto-qnx6.5.0eabi-gcc
"$QNX_CC" -std=c99 -O2 -Wall -Wextra -mno-unaligned-access fake-gateway.c -o fake-gateway-qnx -lsocket
"$QNX_CC" -std=c99 -O2 -Wall -Wextra -mno-unaligned-access read-words.c -o read-words-qnx
```

No compiler, sysroot, native output, or proprietary dependency is included here. Cross-compiler choice can change the binary hash.

## Synthetic diagnostic fixture

Use only inside a disposable IDEmu guest with no external NIC or vehicle connection. Package the compiled helper into your supplemental shim image, for example as `/fs/shim/fake-gateway-qnx`, with execute permission. The recorded setup added a guest loopback alias and started the helper before the N57 workers:

```sh
ifconfig lo0 alias 192.0.2.1
/fs/shim/fake-gateway-qnx --self-test
/fs/shim/fake-gateway-qnx > /var/fixture-gateway.log 2>&1 &
```

The server binds only `192.0.2.1:6801`. There is no wildcard bind, gateway discovery, ENET scan, or non-loopback fallback. Its limited HSFZ transport accepts control `1` and tester address `F4`, then exchanges tester/ECU/UDS payloads. It is not a complete HSFZ implementation.

For the exact N57 candidate, the recorded worker preferences were `/var/opt/hmi/data/ID5/gateway-ip.txt` containing `192.0.2.1` and `n57-sgbd.txt` containing `0F1F70`. The latter is an ECU software-description index, not a vehicle identity. Worker executable paths expected `/var/opt/hmi/data/ID5/Plugins/<App>/...`; the test stage provided an alias to the RAM plugin tree. Match these details to your application source before staging. No VIN/actuation-consent file was created.

Accepted requests are limited to `22 F150` on the four configured logical ECUs; DDE `22 F303` following a valid per-connection measurement definition; EGS `22 DA12`, `22 4306`, `22 DA27`; ICM `22 DBE1`; VTG `22 4002`; and DDE `19 02 <mask>`. DDE `2C 03 F3 03` clears the temporary measurement slot, while `2C 01 F3 03 ...` defines one or two listed DIDs with exact widths. This is a volatile server-side measurement-definition operation, so describe the fixture as **non-actuating**, rather than claiming it accepts read services exclusively.

Services `14`, `2E`, `2F`, and `31` always return `7F <service> 33`. Unsupported requests return NRC `31`. `F190` VIN reads are unsupported. The source lists the exact measurement DID/width/raw-value whitelist and optional negative-test marker files.

Ordinary synthetic displays include 800 RPM, zero speed, about 18.9 psi boost, 194 F coolant, 67.9 F intake air, 181.4 F transmission temperature, and 26107 psi rail pressure. The default fault list contains five fabricated records. These exercise the real worker decoder, IPC, and HMI rendering; they are not ECU measurements or calibration validation.

Creating `/var/fixture-vary` selects a clock-driven RPM/torque ramp for the PowerDeck recording test; removing it restores constants. RPM rises from 800 to 4750 in an eight-second sawtooth; torque follows a separate four-second sawtooth. Speed remains zero. The app records worker packets and renders its saved CSV through its normal GUI. This checks recording/plot/save behavior, not dyno accuracy, acceleration, or a physically coherent drive. Other marker branches in the source were not all exercised by the published matrix.

## Read-only word inspection

Inside the guest, `read-words-qnx PID ADDRESS...` opens `/proc/PID/as` with `O_RDONLY`, reads four bytes at each supplied address with `pread`, and prints little-endian 32-bit values. It rejects invalid PID/address input and fails on short reads. It performs no ptrace, writes, injection, signals, or process control. The caller must supply the correct live PID and a separately verified readback plan for that exact binary; this helper does not discover or validate patch addresses.

## Exact source identity

- `fake-gateway.c`: 224 lines, SHA-256 `bd7ba0e48a84020a9be5e7e36dcd3ecfa9aebba8fb671150ff60775e519f9d1a`.
- `read-words.c`: 50 lines, SHA-256 `c93fe251b7b96779ebba862d59d1bf00fcf7475710b9d8bede74776193185840`.
