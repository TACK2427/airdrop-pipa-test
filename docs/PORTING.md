# Port design and source comparison

This port supplies CrossPair's monitor TX mechanism using nabu's driver APIs.
AWDL and AirDrop remain implemented in CrossPair/Owly userspace.

## Pinned inputs

| Input | Branch | Commit |
| --- | --- | --- |
| [Kuugo nabu](https://github.com/Kuugo2002/xiaomi_kernel_nabu) | `HyperOS1` | `d785d7c112113aa24ca3cbff231db025e7f361ac` |
| [CrossPair raphael kernel](https://github.com/RenzVillegas24/kernel_xiaomi_raphael) | `CrossPair/main` | `d995071fe69a123aa81f3888892d76dd5162cb97` |
| [CrossPair app](https://github.com/RenzVillegas24/CrossPair) | `main` | `bc17c87dfebd9d99196270cf73a667490854fbaa` |
| [Pinned Owly](https://github.com/RenzVillegas24/owly) | CrossPair submodule | `ba22fd3d174a9ad0c9dee53cb0577370cfedd172` |

Both kernel clones used `--single-branch --depth=100`. The functional source
change is raphael commit
[`2ef87999dd6818b1fbc5fc2d2c3c7bb4c4ee68d8`](https://github.com/RenzVillegas24/kernel_xiaomi_raphael/commit/2ef87999dd6818b1fbc5fc2d2c3c7bb4c4ee68d8).
Its unrelated build fixes were excluded.

## Driver and firmware comparison

| Area | Finding and decision |
| --- | --- |
| Kernel | Target is Linux 4.14.336. Retain its architecture, device trees, Android features, and security configuration. |
| QCACLD | Nabu reports `5.2.022.3Y`; raphael reports `5.2.022.12B` in `core/mac/inc/qwlan_version.h`. Adapt to nabu's list/sync APIs. |
| Hardware path | `nabu_defconfig` selects built-in `QCA_CLD_WLAN`, default profile, and `CLD_LL_CORE`; CNSS2/QCA6290/QCA6390 remain disabled. Retain its ICNSS/legacy low-latency WCN3990-family path. |
| Management TX | Complete management TX `utils_api.c`, `tgt_api.c`, and core `main.c` files are byte-identical in the pinned trees. Reuse their lifecycle. |
| WMI ABI | `tx_send_params`, `wmi_mgmt_params`, parameter serialization, and management-command implementations match. No new firmware binary, command, or TLV definition. |
| Host common | CrossPair's four `qca-wifi-host-cmn` edits fix declarations/indentation, adding no injection behavior. No host-common files need modification. |
| Firmware capability | Require advertised `wmi_service_mgmt_tx_wmi`; reject HTT fallback for injection. This cannot prove raw AWDL data acceptance or correct channel behavior on nabu. |

Similar hardware and APIs justify the adaptation but do not establish that
nabu has raphael's tested firmware. Matching boot/DTBO metadata identifies
the target system; the [boot-only repack](FASTBOOT.md) retains its existing
Magisk ramdisk and device trees. A device owner has reported boot and
iPhone-to-tablet transfer working. Actual WLAN firmware/board-data binaries,
radio captures, and broader runtime coverage remain unavailable; see
[VALIDATION.md](VALIDATION.md).

The target selects `CONFIG_ICNSS`/`ICNSS_QMI`; the default WLAN profile selects
SNOC and `QCA_WIFI_3_0_ADRASTEA`. Its SNOC HIF hardcodes ADRASTEA and recognizes
WCN3990 revisions and WCN3998, so this is software-family evidence, not an
exact silicon identification. `CONFIG_MACH_XIAOMI_SM8150` selects the existing
`nabu-sm8150-overlay.dtbo` and four SM8150 base DTBs; the overlay identifies
NABU/board 48. None of these selections is changed.

The existing read-only `/sys/kernel/wifi/wlan/driver_version` and
`/sys/kernel/wifi/wlan/fw/*/version` interfaces can identify the actual driver,
HW, firmware, and board-data versions once initialized on a device. Debugfs
is disabled in the target defconfig, so debugfs diagnostics are not assumed.

## Monitor and hidden station

The existing `con_mode=4` flow and `wlan0` open create a registered but
administratively down `wlan_inj*` STA through `hdd_open_adapter()` and
`hdd_start_adapter()`. This supplies normal SME, object-manager, datapath,
self-peer, and firmware state. The STA never associates; its netdev rejects
opens and interface-role changes and exposes no WEXT handlers. No hidden AP,
raw hand-built WMI vdev lifecycle, or associated-STA concurrency is introduced.

The monitor gets live carrier/TX queues and enough MTU for radiotap plus raw
frames. Its packet-socket callback accepts management and data frames. The
monitor MAC remains the AWDL identity: injected addresses/payload are unchanged,
and the hidden MAC is only the firmware vdev identity.

## Packet validation and TX

The parser accepts CrossPair's current RATE9 and aligned NOACK12 headers and
legacy radiotap metadata fields 0 through 17. It validates length, version,
alignment, and presence bits; handles non-linear skbs; and strips supplied FCS.
It rejects encrypted, padded, fragmented, bad-FCS, unsupported TX flags,
MCS/VHT, extensions, namespaces, and reserved fields. The strict field guard
avoids an unsafe undefined-field/namespace path discovered in the target's
shared iterator without changing that shared code.

WMA accepts complete version-zero management/data headers, accounting for data
addr4/QoS/HTC, with a 1532-byte raw-frame cap matching the helper. Control
frames are rejected. Legacy CCK/OFDM rate selects the existing WMI rate mask;
omitted rate defaults to 54 Mbps. TX uses one stream and 20 MHz even with
80 MHz monitor RX, and classification follows the actual frame control.

Current CrossPair uses `OWLY_TX_NO_ACK=0`: normal TX requests four total
attempts. Radiotap NOACK requests one attempt. **This WMI command has no true
no-ACK-policy flag**; one attempt does not prove suppressed firmware ACK waiting.
Packet-socket write/WMI enqueue success does not confirm over-air delivery.

## Ownership, cleanup, and recovery

TX holds netdev and OSIF operation references for monitor and hidden station.
Lookup holds the adapter-list lock. There is no global cached vdev ID or
adapter creation from softirq context.

WMA obtains a vdev reference and a self-peer reference under its object lock.
`wlan_mgmt_txrx_mgmt_frame_tx()` allocates a real descriptor and holds a peer
reference until completion. WMI maps the nbuf; completion unmaps it and NULL
callbacks free it. Failed submission returns the descriptor/ref and unmaps
any mapping; the caller frees its buffer. Existing pdev drain handles pending
frames at shutdown. This prevents the direct-WMI descriptor-zero leak.

Monitor down removes the hidden adapter via sync unregister, operation drain,
MAC release, station stop, datapath deinit, adapter close, and sync destruction.
Failed starts unwind the same resources. Mode changes/unload retain normal
adapter-list cleanup. SSR explicitly restarts the down station and enables
monitor TX only after full success; partial failures are stopped/deinitialized.
Stale/null/out-of-range delete-BSS responses are checked before indexing the
WMA interface array. Hidden WEXT registration is skipped, including its error
cleanup, which would otherwise recursively lock RTNL during monitor open.

Mission-mode STA/P2P/AP code paths retain their existing behavior; new
restrictions/readiness state apply to the injection STA. Comprehensive
runtime coverage is recorded separately in the validation document.

## Scope and runtime limits

- Keep nabu's defconfig, DTB/DTBO, firmware paths, regulatory logic, WMI format,
  SELinux, binder/binderfs, power/thermal, audio, display, and accessory drivers.
- Exclude raphael battery/modem/filesystem/root/audio/camera/compiler changes
  and unrelated WLAN warning fixes.
- Omit the optional kernel owner-PID watchdog. Current CrossPair recognizes
  the global `wma_inject_frame_via_vdev` kallsyms symbol and tolerates absent
  `owly_owner_pid`; its existing root watchdog restores mission mode. This
  avoids a second asynchronous mode-change state machine.
- No app/helper/root changes. Plain `HyperOS1` supplies no root patch; the
  app still needs the user's existing root solution.

CrossPair disables Android Wi-Fi during an exclusive monitor session, creates
`awdl0` itself, and restores `con_mode=0` on exit. Simultaneous associated
Wi-Fi/AWDL is not promised. Channels 149/44/6 remain subject to stock firmware
and regulatory policy; no bypass is added. Its AF_PACKET backend, not
nl80211 management TX, supplies frames. The kernel does not implement AWDL
discovery/timing, IPv6, AirDrop authentication, or file transfer.

Relevant pinned app files: `android-app/app/src/main/assets/owly-mode.sh`,
`android-app/helper/src/main.rs`, and
`android-app/app/src/main/java/io/moonbase/crosspair/CrossPairController.kt`.
Boot and iPhone-to-tablet transfer have been reported working on the target
setup. Tablet-to-iPhone transfers, channel/ACK behavior, long sessions, and
broader compatibility still require device testing.
