#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Repack this nabu header-v3/Magisk image without accessing a device."""

import argparse
import gzip
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def parse_boot(data):
    require(data[:8] == b"ANDROID!", "Not an Android boot image")
    kernel_size, ramdisk_size, os_version, header_size = struct.unpack_from(
        "<4I", data, 8
    )
    version = struct.unpack_from("<I", data, 40)[0]
    require(version == 3 and header_size == 1580, "Expected boot header v3")
    align = lambda n: (n + 4095) & ~4095
    ramdisk_offset = 4096 + align(kernel_size)
    end = ramdisk_offset + align(ramdisk_size)
    require(end <= len(data), "Truncated boot image")
    return {
        "kernel_size": kernel_size,
        "ramdisk_size": ramdisk_size,
        "os_version_field": os_version,
        "header_version": version,
        "header_size": header_size,
        "page_size": 4096,
        "cmdline": data[44:1580].split(b"\0")[0].decode(),
        "ramdisk_offset": ramdisk_offset,
        "body_size": end,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for flag in ("boot", "dtbo", "kernel", "magiskboot", "avbtool", "out"):
        parser.add_argument("--" + flag, required=True, type=Path)
    args = parser.parse_args()
    for name in vars(args):
        setattr(args, name, getattr(args, name).resolve())

    original = args.boot.read_bytes()
    original_sha = sha256(original)
    dtbo = args.dtbo.read_bytes()
    kernel = args.kernel.read_bytes()
    old = parse_boot(original)
    require(original[-64:-60] == b"AVBf", "Input lacks its AVB footer")
    require(kernel[56:60] == b"ARMd" and kernel[:2] == b"MZ",
            "Expected the compiled raw ARM64 EFI Image, not Image.gz-dtb")
    require(dtbo[:4] == b"\xd7\xb7\xab\x1e", "Invalid DTBO table")

    spec = importlib.util.spec_from_file_location("nabu_avbtool", args.avbtool)
    avb = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = avb
    spec.loader.exec_module(avb)
    footer, header, descriptors, partition_size = avb.Avb()._parse_image(
        avb.ImageHandler(str(args.boot), read_only=True)
    )
    props = [d for d in descriptors if isinstance(d, avb.AvbPropertyDescriptor)]
    hashes = [d for d in descriptors if isinstance(d, avb.AvbHashDescriptor)]
    require(footer is not None and header.algorithm_type == 0,
            "Only the supplied NONE-algorithm embedded AVB layout is supported")
    require(len(hashes) == 1 and len(props) + 1 == len(descriptors),
            "Unexpected AVB descriptors; inspect instead of dropping them")
    hash_desc = hashes[0]
    require(hash_desc.partition_name == "boot" and hash_desc.flags == 0,
            "Expected the supplied A/B boot hash descriptor")
    require(any(d.key == "com.android.build.boot.fingerprint" and
                b"V816.0.6.0.TKXMIXM" in d.value for d in props),
            "Boot image does not identify the intended stock system")
    ramdisk = original[old["ramdisk_offset"]:
                       old["ramdisk_offset"] + old["ramdisk_size"]]
    require(ramdisk[:2] == b"\x1f\x8b", "Expected original gzip ramdisk")
    cpio = gzip.decompress(ramdisk)

    args.out.mkdir(parents=True, exist_ok=True)
    logs = args.out / "verification"
    logs.mkdir(exist_ok=True)
    compact_path = args.out / "boot-crosspair-magisk.img"
    flash_path = args.out / "boot-crosspair-magisk-flash.img"
    require(args.boot not in (compact_path, flash_path), "Output is the input")

    env = os.environ.copy()
    env["PATCHVBMETAFLAG"] = "false"
    with tempfile.TemporaryDirectory(prefix="nabu-repack-") as tmp:
        work = Path(tmp)
        with (logs / "magiskboot.log").open("w") as log:
            subprocess.run([str(args.magiskboot), "unpack", "-n", "-h",
                            str(args.boot)], cwd=work, env=env,
                           stdout=log, stderr=subprocess.STDOUT, check=True)
            require((work / "ramdisk.cpio").read_bytes() == ramdisk,
                    "Unpacked ramdisk bytes differ")
            require(not (work / "kernel_dtb").exists(),
                    "Unexpected appended DTB; inspect the changed input")
            (work / "inspect.cpio").write_bytes(cpio)
            state = subprocess.run(
                [str(args.magiskboot), "cpio", "inspect.cpio", "test"],
                cwd=work, stdout=log, stderr=subprocess.STDOUT
            ).returncode
            require(state == 1, "Input ramdisk is not identified as Magisk")
            (work / "inspect.cpio").unlink()
            (work / "kernel").write_bytes(kernel)
            intermediate = work / "repacked.img"
            subprocess.run([str(args.magiskboot), "repack", "-n",
                            str(args.boot), str(intermediate)], cwd=work,
                           env=env, stdout=log, stderr=subprocess.STDOUT,
                           check=True)
        repacked = intermediate.read_bytes()
        new = parse_boot(repacked)
        expected_header = bytearray(original[:4096])
        struct.pack_into("<I", expected_header, 8, len(kernel))
        require(repacked[:4096] == expected_header,
                "Header/padding changed beyond kernel size")
        require(new["kernel_size"] == len(kernel), "Kernel size mismatch")
        require(repacked[4096:4096 + len(kernel)] == kernel,
                "Kernel bytes changed")
        require(repacked[new["ramdisk_offset"]:
                         new["ramdisk_offset"] + new["ramdisk_size"]] == ramdisk,
                "Compressed Magisk ramdisk bytes changed")
        compact = repacked[:new["body_size"]]
        compact_path.write_bytes(compact)
        flash_path.write_bytes(compact)

    # Do not retain Magisk's copied stale descriptor. Recompute the embedded
    # unsigned hash, preserving properties, A/B flags, rollback and vbmeta flags.
    cmd = [sys.executable, str(args.avbtool), "add_hash_footer",
           "--image", str(flash_path), "--partition_size", str(partition_size),
           "--partition_name", "boot", "--algorithm", "NONE",
           "--hash_algorithm", hash_desc.hash_algorithm,
           "--salt", hash_desc.salt.hex(), "--flags", str(header.flags),
           "--rollback_index", str(header.rollback_index),
           "--rollback_index_location", str(header.rollback_index_location)]
    for prop in props:
        cmd += ["--prop", prop.key + ":" + prop.value.decode()]
    with (logs / "avb-output.txt").open("w") as log:
        subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, check=True)
        subprocess.run([sys.executable, str(args.avbtool), "info_image",
                        "--image", str(flash_path)], stdout=log,
                       stderr=subprocess.STDOUT, check=True)
        # avbtool resolves the descriptor's partition name as boot.img.
        with tempfile.TemporaryDirectory(prefix="nabu-avb-") as tmp:
            verify_path = Path(tmp) / "boot.img"
            shutil.copyfile(flash_path, verify_path)
            subprocess.run([sys.executable, str(args.avbtool), "verify_image",
                            "--image", str(verify_path)], stdout=log,
                           stderr=subprocess.STDOUT, check=True)

    flash = flash_path.read_bytes()
    require(len(flash) == len(original) and flash[:len(compact)] == compact,
            "Flash image payload/partition length mismatch")
    new_footer, new_header, new_desc, _ = avb.Avb()._parse_image(
        avb.ImageHandler(str(flash_path), read_only=True)
    )
    require(new_header.flags == header.flags and
            new_header.rollback_index == header.rollback_index and
            new_header.rollback_index_location == header.rollback_index_location,
            "AVB flags or rollback metadata changed")
    require([(d.key, d.value) for d in new_desc
             if isinstance(d, avb.AvbPropertyDescriptor)] ==
            [(d.key, d.value) for d in props], "AVB properties changed")
    require(new_footer.original_image_size == len(compact),
            "Incorrect AVB original image size")

    backup_boot = args.out / "boot-previous-magisk.img"
    backup_dtbo = args.out / "dtbo-stock-backup.img"
    shutil.copyfile(args.boot, backup_boot)
    shutil.copyfile(args.dtbo, backup_dtbo)
    require(sha256(args.boot.read_bytes()) == original_sha and
            args.dtbo.read_bytes() == dtbo, "An input was modified")
    output_files = (compact_path, flash_path, backup_boot, backup_dtbo)
    report = {
        "target_system": "V816.0.6.0.TKXMIXM Android 13",
        "kernel_sha256": sha256(kernel),
        "input_boot_sha256": original_sha,
        "input_dtbo_sha256": sha256(dtbo),
        "input_magisk_detected": True,
        "input_embedded_hash_matches_payload":
            hashlib.new(hash_desc.hash_algorithm,
                        hash_desc.salt + original[:hash_desc.image_size]).digest()
            == hash_desc.digest,
        "header": new,
        "header_identical_except_kernel_size": True,
        "compressed_ramdisk_identical": True,
        "compressed_ramdisk_sha256": sha256(ramdisk),
        "decompressed_ramdisk_sha256": sha256(cpio),
        "compact_has_avb_footer": False,
        "flash_embedded_avb_hash_verified": True,
        "flash_avb_algorithm": "NONE (unsigned, not OEM-signed)",
        "flash_avb_flags": new_header.flags,
        "flash_avb_properties_preserved": True,
        "magiskboot_sha256": sha256(args.magiskboot.read_bytes()),
        "avbtool_sha256": sha256(args.avbtool.read_bytes()),
        "existing_vendor_boot_required": True,
        "existing_stock_dtbo_required": True,
        "device_accessed": False,
        "boot_tested_on_tablet": False,
        "outputs": {p.name: {"size": p.stat().st_size,
                             "sha256": sha256(p.read_bytes())}
                    for p in output_files},
    }
    (args.out / "manifest.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({"outputs": report["outputs"],
                      "ramdisk_preserved": True,
                      "flash_hash_verified": True}, indent=2))


if __name__ == "__main__":
    main()
