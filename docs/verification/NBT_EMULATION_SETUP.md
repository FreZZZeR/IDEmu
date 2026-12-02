# NBT Evo validation: execution model, inputs and reproduction

Audited on 2026-12-02 against the recorded 2026-11-30 runs. This explains the
[five-firmware matrix](COMPATIBILITY_MATRIX_2026-11-30.md), including its extra
test fixtures. Those fixtures are not assembled by the normal environment builder.
The results concern guest HMI/application execution, not a complete physical head unit.

## Review and reproduce the core PR

This PR changes common firmware selection, the 001 input layout and the shared GL
transport. It does not add a general vehicle ECU model, a decoder, or the app bundles.

| Firmware | Registry/runtime contract |
|---|---|
| `006_016_002` | Minimal ABI1: 29 address slots (10 enabled), 4 layout fields and 36 signature words: 69 records. Touch/TPM/Lua/debug hooks are disabled. |
| `007_001_016` | Full ABI2: all 29 addresses, 4 layout fields and 36 signature words: 69 records. Full feature gates are retained; home flags are `0x583`/`0x582`, home offset `0x990`. |
| `007_030_001`, `007_039_008`, `007_051_002` | Existing full 29-address tables; not the new 69-record runtime-signature contract. |

All five require exact extracted HMI and both companion-library hashes at build
time. The additional all-or-nothing nine-signature/ten-export runtime preflight
belongs to the two guarded ABIs above. The fixed `1803` / `006_017_006` shim remains
separate. See [registry format](../../idemu/data/firmwares/README.md) and
[profile contracts](../NBT_PROFILES.md).

Host checks, without a car or QNX VM:

```sh
python3 -m unittest discover -s tests -p 'test_firmware_registry.py' -v
python3 -m unittest discover -s tests -p 'test_addr_table.py' -v
python3 -m unittest discover -s tests -p 'test_bridge_processes.py' -v
env -u SSH_AUTH_SOCK python3 -m unittest discover -s tests -v
```

The C/ARM/ASan checks require Clang and its sanitizer runtime; the process bridge
test uses POSIX processes. The full suite also needs local socket/IPC permissions,
host process statistics and the platform's SSH test prerequisites. Unsetting
`SSH_AUTH_SOCK` prevents unrelated agent keys from exhausting the test SSH server's
authentication attempts; it does not disable its authentication checks.
Full-suite fixture skips depend on local CIC/iDrive8
assets and host binaries. The dated 416/404/12 result is a recorded local run,
not a promise that an unconfigured checkout has all those assets.

For a cold guest, supply your own matching OS/BMW-brand/HMI SWFL triple
(`0000271a` / `00002719` / `00002720`) for the selected firmware. Use the normal
environment creation/build workflow, select the common/default shim, and verify
the extracted identities against its registry entry. A shim source rebuild uses:

```sh
SHIM_PROFILE=default bash src/shim/build.sh /path/to/matching/boot/lib/libc.so.3
python3 -m idemu build ENVIRONMENT_ID
```

The shim build uses Clang plus `ld.lld` (or Python `ziglang`'s `ld.lld` fallback);
it does not require the application SDK. Optional native helper/app builds have
their own QNX toolchain requirements.

Use the project's custom QEMU/renderer builds, not an arbitrary upstream OMAP
binary. Normal profile boot/input and host regressions do not require the N57
gateway or multimedia/app fixture below. The builder's SWFL-manifest `sha256`
currently fingerprints the first 64 MiB; it is not a whole-package/archive digest.
The registry ELF hashes and recorded whole-image hashes are separate full digests.

## What executes, and what is substituted

| Layer | Recorded implementation |
|---|---|
| Board/CPU | Custom `omap5-uevm`, Cortex-A15, TCG, SMP=2, 2,048 MiB. Minimal register/ready-bit models and `stub.bin` replace absent board/secure-monitor behavior; this is not full OMAP peripheral emulation. |
| Boot/storage | The matching OS boot IFS is decompressed/repacked for a serial shell and selected stock tools. Physical eMMC startup/waits, DSP logger and factory starter commands are suppressed. Generated QNX4/QNX6 images load into RAM; boot is not an untouched stock starter chain. |
| Services | A minimum service list is selected from that firmware's `starter.cfg`. Servicebroker/MOST use local master/loopback arrangements; io-ipc uses `ioipc-idemu.so` and virtual V850 transport. MOST heartbeat defaults to 0, HMI heartbeat to 40000; SMP runs pin HMI using `on -R 1`. Stock watchdog timing is not being certified. |
| Graphics | Common Screen/EGL/GLES/ILM/OTF translation DSOs and host `glhost` draw the genuine HMI/plugin output. Screen objects/events and ILM behavior are partial models; many hardware calls are stubs. This is not native PowerVR/IVA rasterization or QNX composition. Typed Screen-window creation deliberately returns `-1`, `ENOSYS=89`, null handle. |
| HMI/coding | Stock application bytes are loaded, then the shim installs in-memory coding/variant, power/display and event hooks. Input packages/source images staying unchanged does not mean execution has no patches. Coding was synthetic BMW/F30, English, metric, `A4A=1`; 006 used the 1280×480 preset, the four 007 cases 1440×540. No owner VIN consent/FSC/real-vehicle coding acceptance was tested. |
| Vehicle data | Normal runs retain internal V850, MOST and virtual CAN/GPS services. Separate synthetic HSFZ supplies the N57 readings. No physical ECU or external CAN/GPS connection was involved. |

The frozen normal driver set `IDEMU_SMP=2`, `IDEMU_NO_SNAPSHOT=1`,
`IDEMU_QEMU_EXTRA='-nic none'`, `net={}`, `fast_boot=false`, `show_window=false`,
and `map_source='off'`. It explicitly disabled the host SSH starter in its private
`Runtime` driver. `net={}` alone does not mean every internal service is absent:
CanBus/GpsSim/V850 and local MapService plumbing still existed, with no external
CAN/GPS ports or map downloads. The AAD-only fault runner instead started just
the local shell multiplexer and V850 transport.

GUI scenarios mostly sent direct controller events (`1 key pressed 1`) and rotor
events. Standard `Runtime.key` delivery was separately exercised on 001. Do not
generalize this to validation of the default CCS route on every firmware, physical
touch, map behavior or snapshot restore.

`shim.img` was exactly 30,720 sectors (15 MiB), placed at `0x7f000000` by
`Runtime._shim_addr`. Keep it outside the GL command/reply region
`0x7e000000`–`0x7f000000` and below registers at `0x7ff00000`. Enlarging the fixture
past this layout is not a harmless way to fit more dependencies.

## Extended application fixture

The exact historical app payload hashes/source pins are in the
[matrix JSON](COMPATIBILITY_MATRIX_2026-11-30.json). Supply complete, matched
plugin folders, XML/text/image resources, DSOs and daemon/workers. A release name
alone is insufficient: the historical F30 AAD integration and local full CarPlay
030 snapshot are not identical to the named projects' current public main/release.
The later main-based AAD revalidation is linked from [PR #401](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/401).

| Application source | What the recorded pin means |
|---|---|
| [N57 candidate `888c1c2`](https://github.com/FreZZZeR/ID6_apps_prerelease/commit/888c1c2511860c77a29950723e6f27d81464e970) / [compiled production inputs `e4f0d16`](https://github.com/FreZZZeR/ID6_apps_prerelease/commit/e4f0d1681591823b7fa1a35bae4354c319d554fd) | Publicly retrievable source; all 105 production inputs match. The tested package was built locally. Apps: BoostDeck, ShiftDeck, EngineCodes, LaunchDeck, PowerDeck and XDriveControl. |
| [CarPlay repository](https://github.com/st1ng/nbtevo-carplay-advanced) | Local combined baseline `2b1877f`; local 030 base `5a2a44f` plus captured edits. Neither commit was retrievable from upstream/fork at this audit. These hashes identify local snapshots, not downloadable public bundles. |
| [NBT-AAD repository](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) | Historical v1.9.124 F30 integration: `ab28129` plus `7df8f67ee2d245c3` source fingerprint, not a public release pin. [Published main-based fix `dcb44b1`](https://github.com/FreZZZeR/Supra-iDrive6-Android-Auto/commit/dcb44b18a0772891f35df126b08e701c0b1fafd8) and PR #401 are independently retrievable and have their own narrower revalidation. |

`A4A=1` is essential: enumeration of manifests alone did not make HMI load the
plugin DSOs. It was explicitly coded in all five stands before the app checks.

The normal builder stages `idemu/plugins/<Name>/` into writable
`/var/idemu-plugins` and exposes `/opt/hmi/ID5/data/ro/Plugins`. The private fixture
also exposed `/var/opt/hmi/data/ID5/Plugins` and `/var/opt/hmi/data/rw/Plugins`.
QNX `/dev/shmem` supports files, not the required directory tree; use guest RAM
directories. Normal plugin staging does not automatically run the fixture setup.

The builder excludes `/opt/conn`. To repeat the AAD service/lifecycle conditions:

1. Extract the selected service files from each environment's own matching OS
   package. The [stock-file BOM](NBT_STOCK_SERVICE_BOM_2026-11-30.json) records full
   file SHA-256, sizes, source/target paths and provider classifications. The
   recorded selection is 40 MMR files (1,953,626 bytes) plus two 17,336-byte client
   files. It is not an additional 21-library bundle: ten audited providers are
   already among the 40, nine are in SDA, libc is in IFS, and stock Screen is
   superseded by the common shim.
2. Keep both regular stock records `libmmrndclient.so` and `.so.1`; their bytes
   match, but they are not a stock symlink. Stage the two client files in
   `/fs/shim/deps` and at their `/opt/conn/lib/carplay/` paths. AAD's absolute
   `dlopen` cannot be satisfied by a search-path change alone.
3. Copy the chosen tree to `/var/idemu-conn`; use QNX path-manager alias
   `ln -sP /var/idemu-conn /opt/conn`. Stage the matched daemon at
   `/var/idemu-aa/nbt-aad`, executable, and alias that directory as `/opt/aa`.
   Preserve the common graphics DSOs and the matching firmware libc. Do not let
   a copied stock Screen/EGL/GLES library supersede the shim.
4. Export `LD_LIBRARY_PATH=/fs/shim/deps:$LD_LIBRARY_PATH` in the environment
   sourced by HMI/children, not only in a short-lived setup subshell. Insert the
   fixture setup after ordinary plugin/service staging, **before** the
   `IDEMU_STAGE hmi` marker in a private copy of `/fs/shim/boot.sh`. The recorded
   QNX4 overlay was built using `idemu.qnxfs.qnx4`/`mkdisk`, retaining base entries
   and repacking at 30,720 sectors. This is a private overlay operation, not a
   new builder option supplied by this PR.
5. Start native PPS and MMR before HMI. The following is the recorded service
   environment/order (the original setup paused one second, then tested `/pps`):

```ksh
/bin/pps > /var/fixture-pps.log 2>&1 &
sleep 1
[ -d /pps ] || exit 1
mkdir -p /pps/services/multimedia
LD_LIBRARY_PATH=/opt/conn/lib/carplay:/opt/conn/lib/carplay/mmedia:/boot/lib:/lib:/usr/lib:/opt/os/lib:/opt/sys/lib:/opt/core/lib:/opt/car/lib:/lib/graphics/omap5430 \
MM_RENDERER_CONFIG=/opt/conn/etc/carplay/mm-renderer.conf \
MM_PLAYLIST_CONFIG=/opt/conn/etc/carplay/mm-playlist.conf \
MM_INIT=/opt/conn/lib/carplay/mm \
/opt/conn/bin/carplay/mm-renderer -f -vvvvvv \
  -r /pps/services/multimedia/renderer > /var/fixture-mmr.log 2>&1 &
```

PPS was the native `/bin/pps` already present in each SDA, not a fake PPS server.
Its hash is in the BOM. Starting MMR without PPS/parents failed in earlier setup
attempts. The CarPlay-first library order matters: same-basename `/opt/mm`
libraries are not necessarily the same ELF/provider.

The copied IVA-HD/screen-writer/audio modules belong to that stock closure.
Successful imports, client connection and `idle` establish service availability,
not decoder operation: the decoder context was deferred until phone connection,
and no phone was connected.

## Synthetic diagnostic and CarPlay inputs

The optional [source-only bench helpers](../../examples/nbt-validation/README.md)
make the diagnostic responder and read-only patch reader inspectable. They are
not included in normal guest images. In the combined stands, setup aliased
`192.0.2.1` on **guest lo0**, bound TCP 6801 there, selected N57 SGBD `0F1F70` and
wrote the worker's `gateway-ip.txt`. There was no fallback to a car connection.

The responder provides known synthetic measurements and fault records. It refuses
VIN DID F190 and DTC clear/write/actuation/routine services; the only setup it
accepts is volatile per-connection F303 measurement-slot configuration. PowerDeck
RPM/torque variation is a synthetic monotonic-clock trace with zero vehicle speed,
not road/dyno measurement, engine physics or calibration. Native ECU/DSI/MOST
diagnostic behavior was not validated by those N57 numbers.

CarPlay 006 used the `2b1877f` bundle plus an exact-firmware scan table and
fullscreen/controller/touchpad flags. The fixture copied matching Connectivity
and INI to its RAM shadow and ran the plugin's boot setup; HUD output was off.
The test independently read 26 fixed words and four hook words from HMI memory.
Connectivity itself was not launched, so no working INI/preload execution or
projection is established. 030 used a separately frozen local full port (13 fixed,
4 hook, 5 touch-trampoline words). 001/039/051 used HUD-only menus/guards; they are
not new full-patch support. Owner-consent, xDrive mode changes, DTC clears, real
launch runs and physical HUD actions were not requested.

## Observations and fault tests

Wait for a positive kernel process and a matching ready record after native MMR
connectivity; `starting` is not ready. Only then begin the ≥60-second same-PID
observation. Check old-process exit before exactly one Restart replacement, actual
absence on Stop, and unchanged HMI/factory MMR/PPS. The guest boot loop can restart
HMI: `Runtime.state == running` alone is insufficient; check the original HMI PID,
`/var/hmi.exit` and dumps. Pair nonempty-frame checks with visual review of Stop,
About/Version/Media/Home and returned app pages. Cold times under parallel load
are not performance comparisons.

The private serialized UART/UI harness and exact app payloads/raw captures are not
distributed. These steps, input pins, source-only helpers and BOM document the
conditions; they are not a public one-command replay of all 411 screenshots.
Core source/regression review is independent of these optional app snapshots.

Separate controlled experiments supported the fixes:

- A legitimate native Screen client repeatedly requesting the explicitly refused
  typed-window API corrupted old shared GL batches, leaving 1–2 nonblack pixels.
  The fixed bridge retained rendering. The public production-C ASan process test
  covers private batches/replies, owner death, EPERM and bounds without firmware.
- An AAD-only 006 fixture stopped its verified fixture MMR and temporarily hid its
  executable in guest RAM. Default 90-second MMR wait was retained; early GUI Stop
  published a positive PID, cancelled startup and cleaned partial resources.
- A different fixture paused only an owned daemon generation and temporarily hid
  its executable identity. No signal was allowed while identity was unavailable;
  the RAM path and kernel PID/start-time/current inode check were restored before
  continuing. An expired watchdog could then legitimately send verified SIGTERM.
  This is distinct from the ordinary quit-only timings, and not a signal-free test.

The full v1.9.124/RHMI102 integration matrix and the separate v1.9.125/RHMI102
main-based smoke in PR #401 remain distinct. Native USB/AOA/iAP2/wireless pairing,
projected video, hardware audio/microphone/decoding/composition, physical touch/
HUD/cluster, map behavior and real ECU compatibility remain untested. The white
selected-row shader artifact remains. No VM or car was started for this offline
documentation audit.

## Offline publication check, 2026-12-02

The production runtime sources and six shipped common DSOs are unchanged from
the published matrix-fix commit `b4cbc9f`. The full host suite passed again:
416 tests, 404 passed, 12 fixture-dependent skips (4 CIC, 8 iDrive8 coding),
zero failures, with `SSH_AUTH_SOCK` unset as above. Both original helper sources
compiled with `-Wall -Wextra -Werror`; the gateway's no-socket self-test passed,
and the reader rejected an invalid PID before opening process memory. JSON,
relative documentation links and the 42-file BOM were checked offline.
This is documentation/source-helper publication, not another five-VM matrix run.
