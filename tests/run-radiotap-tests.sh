#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
KERNEL=${1:-"$ROOT/.work/nabu"}
KERNEL=$(cd -- "$KERNEL" && pwd)
BUILD=$(mktemp -d)
trap 'rm -rf -- "$BUILD"' EXIT
mkdir -p "$BUILD/net"

# Use the exact target kernel's iterator declarations and radiotap definitions.
# This avoids vendoring a second parser or hand-maintaining its structures.
python3 - "$KERNEL/include/net/cfg80211.h" "$BUILD/net/cfg80211.h" <<'PY'
import pathlib
import re
import sys
source = pathlib.Path(sys.argv[1]).read_text()
names = ('radiotap_align_size', 'ieee80211_radiotap_namespace',
         'ieee80211_radiotap_vendor_namespaces', 'ieee80211_radiotap_iterator')
declarations = []
for name in names:
    match = re.search(r'^struct ' + name + r' \{.*?^\};', source, re.M | re.S)
    if not match:
        raise SystemExit('Missing target structure: ' + name)
    declarations.append(match.group())
pathlib.Path(sys.argv[2]).write_text(
    '#include <linux/kernel.h>\n' + '\n'.join(declarations) + '''
int ieee80211_radiotap_iterator_init(
    struct ieee80211_radiotap_iterator *, struct ieee80211_radiotap_header *,
    int, const struct ieee80211_radiotap_vendor_namespaces *);
int ieee80211_radiotap_iterator_next(struct ieee80211_radiotap_iterator *);
''')
PY

CC=${CC:-cc}
printf 'Host compiler: '
"$CC" --version | head -n 1
# The existing 4.14 iterator uses signed 1 << 31 for EXT. Disable that check
# while retaining ASan and all other undefined-behavior checks.
"$CC" -std=gnu11 -g -O1 -Wall -Wextra \
    -Wno-sign-compare -Wno-address-of-packed-member \
    -fsanitize=address,undefined -fno-sanitize=shift -fno-omit-frame-pointer \
    -I"$ROOT/tests/shim" -I"$BUILD" -I"$KERNEL/include" \
    -I"$KERNEL/drivers/staging/qcacld-3.0/core/hdd/inc" \
    "$ROOT/tests/radiotap_host_test.c" \
    "$KERNEL/drivers/staging/qcacld-3.0/core/hdd/src/wlan_hdd_frame_inject.c" \
    "$KERNEL/net/wireless/radiotap.c" -o "$BUILD/radiotap-test"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$BUILD/radiotap-test"
