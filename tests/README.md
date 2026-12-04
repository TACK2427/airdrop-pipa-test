# Radiotap host regression tests

Run from the repository root:

```sh
tests/run-radiotap-tests.sh /path/to/patched/xiaomi_kernel_nabu
# If the kernel is in .work/nabu, the path can be omitted.
CC=clang tests/run-radiotap-tests.sh
```

Requires a C compiler with AddressSanitizer/UndefinedBehaviorSanitizer and
Python 3. The runner compiles the **actual target sources**
`core/hdd/src/wlan_hdd_frame_inject.c` and `net/wireless/radiotap.c`; it does
not carry a second implementation of either parser. It uses the target
`include/net/ieee80211_radiotap.h` directly and extracts the iterator structures
from its `include/net/cfg80211.h` into a temporary header. Temporary build files
are removed on exit.

The regression vectors cover CrossPair's 9-byte RATE header, its aligned
12-byte NOACK header, default headers, unaligned buffers, TSFT alignment,
rejected extended presence bitmaps, FCS removal, missing or truncated fields,
rejected MCS/VHT/TX_FLAGS/FLAGS options, and simulated allocation failures. All possible
linear/nonlinear split points are exercised for the production RATE header and
for FCS removal. Pull operations deliberately relocate the header buffer,
making stale pointers visible to ASan. An additional 50,000 deterministic
malformed inputs run under both sanitizers.

The small skb shim models only the operations called by this parser. It cannot
validate actual kernel skb internals, network concurrency, WMI ownership,
firmware transmission, receive behavior, or device boot. This harness also does
not check raw 802.11 validation performed by the monitor transmit function
after radiotap stripping. The port accepts the target iterator's known fields
0 through 17; it rejects undefined fields, MCS/VHT, extensions, and namespaces
before invoking that iterator. A regression vector checks field 18 combined
with a namespace marker, which exposed an uninitialized pointer path in the
existing shared iterator during host UBSan testing.

Shift instrumentation is disabled because the existing Linux 4.14 iterator
tests EXT using the signed expression `1 << 31`. ASan, leak detection, and
the other undefined-behavior checks remain enabled; production source is not
changed to accommodate the host tests.
