# Building the nabu kernel

Run these commands from a clone of `crosspair-nabu`. Kernel checkouts and
generated files stay under ignored local directories. No cloud build or
device command is part of this process.

## Get and patch the target

```bash
PORT_ROOT="$PWD"
mkdir -p .work
git clone --depth=100 --single-branch --branch HyperOS1 \
  https://github.com/Kuugo2002/xiaomi_kernel_nabu.git .work/nabu
git -C .work/nabu checkout --detach d785d7c112113aa24ca3cbff231db025e7f361ac
git -C .work/nabu apply --check "$PORT_ROOT/patches/0001-nabu-crosspair-wifi.patch"
git -C .work/nabu apply "$PORT_ROOT/patches/0001-nabu-crosspair-wifi.patch"
```

If the pinned commit is no longer inside the branch's shallow history, fetch
that revision with a bounded history before checkout:

```bash
git -C .work/nabu fetch --depth=100 origin d785d7c112113aa24ca3cbff231db025e7f361ac
```

Keep kernel clone/fetch depth at most 100. Review API changes before applying
to another base; the pinned target reports QCACLD `5.2.022.3Y`.

## Install host dependencies

The tested host was aarch64 Ubuntu 24.04 with Clang/LLD 18.1.3, GNU binutils
2.42, Make 4.3, and Python 2.7.18. Compiler executables must match the **host**
architecture; their target remains arm64.

```bash
sudo apt-get update
sudo apt-get install -y build-essential git curl make zip bc bison flex \
  libssl-dev libelf-dev zlib1g-dev clang llvm lld gcc-aarch64-linux-gnu \
  gcc-arm-linux-gnueabi python3
```

The target's `clang-A15.tar.xz` release contains Android Clang 18.0.1
`r522817` for x86_64. Native Ubuntu Clang 18.1.3 was used on the aarch64 test
host. No unrelated compiler compatibility patches were required.

The target DTBO packer requires Python 2; do not substitute Python 3. The
target provides `.github/install-python2.sh`, or build a local copy:

```bash
mkdir -p .work/host-tools
curl -fL https://www.python.org/ftp/python/2.7.18/Python-2.7.18.tgz \
  -o .work/host-tools/Python-2.7.18.tgz
echo 'da3080e3b488f648a3d7a4560ddee895284c3380b11d6de75edb986526b9a814  .work/host-tools/Python-2.7.18.tgz' \
  | sha256sum -c -
tar xf .work/host-tools/Python-2.7.18.tgz -C .work/host-tools
(
  cd .work/host-tools/Python-2.7.18
  ./configure --prefix="$PORT_ROOT/.work/host-tools/python2" --without-ensurepip
  make -j2
  make install
)
export PATH="$PORT_ROOT/.work/host-tools/python2/bin:$PATH"
python2 -c 'import argparse, array, struct, zlib'
```

## Use the target's build script

```bash
set -o pipefail
CLANG_PATH=/usr/bin bash .work/nabu/build-local.sh nabu -j 2 \
  2>&1 | tee .work/build.log
```

`build-local.sh` honors `CLANG_PATH`; the pinned `build.sh` uses PATH compilers.
If using a release toolchain, put its `bin` on PATH and set `CLANG_PATH` to
the same directory. The parser requires **`-j 2` with a space**; `-j2` is
ignored. Choose a suitable job count and add `--noclean` for an incremental
retry.

The script configures `nabu_defconfig`, applies its dated Kuugo
`LOCALVERSION`, builds the kernel/device trees, and creates a local AnyKernel
ZIP. Expected outputs are under `.work/Releases_nabu_Kuugo/`:

```text
arch/arm64/boot/Image
arch/arm64/boot/Image.gz
arch/arm64/boot/dtb
arch/arm64/boot/dtbo.img
vmlinux
System.map
.config
```

Wi-Fi is built into `Image`; there is no replacement `wlan.ko`. Keep the
target's existing defconfig and firmware paths. The tested build differed
from its effective defconfig only in the script's `LOCALVERSION` suffix.

The target's AnyKernel installer also writes device-tree/vendor boot data.
The [boot-only repack workflow](FASTBOOT.md) preserves an existing matching
Magisk ramdisk, vendor boot, and stock DTBO; use that documented path for the
first temporary boot test.

## Host regression checks

```bash
tests/run-radiotap-tests.sh "$PORT_ROOT/.work/nabu"
CC=clang tests/run-radiotap-tests.sh "$PORT_ROOT/.work/nabu"
git -C .work/nabu diff --check
```

See [tests/README.md](../tests/README.md) for coverage and simulation limits.
Boot and iPhone-to-tablet transfer have been reported working; sending from
the tablet and the broader test matrix remain unverified.
