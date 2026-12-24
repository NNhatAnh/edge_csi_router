#!/usr/bin/env python3
"""Convert 'model Fall 1.2.1.npz' into compact binary 'F121' format for C++ inference."""
import ast
import pathlib
import struct
import sys
import zipfile


def read_npy(raw: bytes):
    assert raw[:6] == b"\x93NUMPY", "invalid npy magic"
    major = raw[6]
    hlen = struct.unpack("<H" if major == 1 else "<I", raw[8 : 10 if major == 1 else 12])[0]
    off = (10 if major == 1 else 12) + hlen
    hdr = ast.literal_eval(raw[off - hlen : off].decode("latin1").strip())
    assert not hdr["fortran_order"], "fortran_order not supported"
    return hdr["shape"], hdr["descr"], raw[off:]


def main():
    src = pathlib.Path(
        sys.argv[1]
        if len(sys.argv) > 1
        else "/mnt/c/Users/anhnh/nanh/LongAnh/model Fall 1.2.1/model Fall 1.2.1.npz"
    )
    dst = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "models/fall_v121.bin")
    dst.parent.mkdir(parents=True, exist_ok=True)

    with zipfile.ZipFile(src, "r") as z:
        arrays = {}
        for name in z.namelist():
            if not name.endswith(".npy"):
                continue
            key = name[:-4]
            arrays[key] = read_npy(z.read(name))

    _, descr_s, raw_s = arrays["seeds"]
    n_seeds = struct.unpack("<q" if descr_s == "<i8" else "<i", raw_s)[0]
    _, descr_l, raw_l = arrays["limit"]
    limit = struct.unpack("<d" if descr_l == "<f8" else "<f", raw_l)[0]

    out = bytearray()
    out += b"F121"
    out += struct.pack("<IIf", 1, n_seeds, float(limit))

    for s in range(n_seeds):
        for layer, expected_ndim in [("0", 3), ("3", 3), ("8", 2)]:
            w_shape, w_descr, w_raw = arrays[f"{s}/{layer}.weight"]
            b_shape, b_descr, b_raw = arrays[f"{s}/{layer}.bias"]
            assert w_descr == "<f4" and b_descr == "<f4", f"unexpected dtype {w_descr}, {b_descr}"
            assert len(w_shape) == expected_ndim, f"{s}/{layer}.weight shape {w_shape}"
            assert len(b_shape) == 1 and b_shape[0] == w_shape[0], f"{s}/{layer}.bias shape {b_shape}"
            out += struct.pack("<" + "I" * expected_ndim, *w_shape)
            out += w_raw
            out += b_raw

    dst.write_bytes(out)
    print(f"Wrote {dst} ({len(out)} bytes, seeds={n_seeds}, limit={limit:.6f})")


if __name__ == "__main__":
    main()
