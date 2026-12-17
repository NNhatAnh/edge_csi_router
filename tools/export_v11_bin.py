#!/usr/bin/env python3
"""Convert DeFallNet V1.1 PyTorch .pt checkpoint to DFN1 v2 C++ binary format (stdlib only)."""

import argparse
import collections
import hashlib
import pathlib
import pickle
import struct
import zipfile

EXPECTED_PT_SHA256 = "ec2498675fd95110dc53cd0bc0e7631f077c6810a58208597cae3e853c7d8656"


class PtSchemaUnpickler(pickle.Unpickler):
    def find_class(self, mod, name):
        if (mod, name) == ("collections", "OrderedDict"):
            return collections.OrderedDict
        if (mod, name) == ("torch._utils", "_rebuild_tensor_v2"):
            return lambda st, off, size, stride, rg, hooks: {
                "storage": st,
                "off": off,
                "size": tuple(size),
                "stride": tuple(stride),
            }
        return type(name, (), {})

    def persistent_load(self, saved_id):
        return saved_id


def prod(dims):
    p = 1
    for d in dims:
        p *= d
    return p


def read_tensor_bytes(z, entry):
    st_kind, st_id = entry["storage"][1], entry["storage"][2]
    kind_name = getattr(st_kind, "__name__", str(st_kind))
    if kind_name != "FloatStorage":
        raise RuntimeError(f"Unsupported storage {kind_name} for {st_id}")
    if entry["off"] != 0:
        raise RuntimeError(f"Non-zero storage offset {entry['off']}")
    raw = z.read(f"archive/data/{st_id}")
    want = prod(entry["size"]) * 4
    if len(raw) != want:
        raise RuntimeError(f"Size mismatch in archive/data/{st_id}: {len(raw)} != {want}")
    # Verify row-major contiguous layout
    expected_stride = []
    acc = 1
    for d in reversed(entry["size"]):
        expected_stride.append(acc)
        acc *= d
    expected_stride.reverse()
    if tuple(entry["stride"]) != tuple(expected_stride):
        raise RuntimeError(f"Non-contiguous stride {entry['stride']} != {tuple(expected_stride)}")
    return raw


def extract_aux1(v1_bin_path: pathlib.Path) -> bytes:
    data = v1_bin_path.read_bytes()
    idx = data.rfind(b"AUX1")
    if idx < 0 or (len(data) - idx) != 3412:
        raise RuntimeError(f"Invalid AUX1 section in {v1_bin_path}")
    return data[idx:]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--pt",
        default=r"C:\Users\anhnh\nanh\LongAnh\model DeFallNet V1.1\model DeFallNet V1.1\model_defallnet_v11.pt",
    )
    parser.add_argument("--v1-bin", default="models/defallnet_v1.bin")
    parser.add_argument("--out", default="models/defallnet_v11.bin")
    parser.add_argument("--rule-m", type=int, default=2)
    parser.add_argument("--rule-n", type=int, default=3)
    parser.add_argument("--skip-hash", action="store_true")
    args = parser.parse_args()

    pt_path = pathlib.Path(args.pt)
    pt_bytes = pt_path.read_bytes()
    sha = hashlib.sha256(pt_bytes).hexdigest()
    if not args.skip_hash and sha != EXPECTED_PT_SHA256:
        raise RuntimeError(f"SHA256 mismatch: {sha} != {EXPECTED_PT_SHA256}")

    aux1 = extract_aux1(pathlib.Path(args.v1_bin))

    with zipfile.ZipFile(pt_path, "r") as z:
        bundle = PtSchemaUnpickler(z.open("archive/data.pkl")).load()
        if str(bundle.get("version")) != "1.1":
            raise RuntimeError(f"Unexpected bundle version: {bundle.get('version')}")
        scalar_dim = int(bundle["scalar_dim"])
        if scalar_dim != 22:
            raise RuntimeError(f"Unexpected scalar_dim: {scalar_dim}")
        tau = float(bundle["threshold"])
        carrier_hz = float(bundle["carrier_hz"])
        tmpl = bundle["templates"]
        if tmpl["size"] != (3, 51):
            raise RuntimeError(f"Unexpected templates shape: {tmpl['size']}")
        tmpl_bytes = read_tensor_bytes(z, tmpl)

        tensors = []
        for name, entry in bundle["state_dict"].items():
            if name.endswith("num_batches_tracked"):
                continue
            raw = read_tensor_bytes(z, entry)
            tensors.append((name, entry["size"], raw))

    out_path = pathlib.Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("wb") as f:
        # Magic DFN1, version 2 (adds carrier_hz after rule_n)
        f.write(b"DFN1")
        f.write(struct.pack("<III", 2, 1, scalar_dim))
        f.write(struct.pack("<ffffIIf", tau, 10.0, 0.0, 1.5, args.rule_m, args.rule_n, carrier_hz))
        f.write(tmpl_bytes)
        f.write(struct.pack("<I", len(tensors)))
        for name, dims, raw in tensors:
            nb = name.encode("utf-8")
            f.write(struct.pack("<I", len(nb)))
            f.write(nb)
            f.write(struct.pack("<I", len(dims)))
            for d in dims:
                f.write(struct.pack("<I", d))
            f.write(raw)
        f.write(aux1)

    print(
        f"Exported {out_path} ({out_path.stat().st_size} bytes): version=2 n_models=1 "
        f"tensors={len(tensors)} tau={tau} gate_coh=0.0 rule={args.rule_m}/{args.rule_n} carrier_hz={carrier_hz:.0f}"
    )


if __name__ == "__main__":
    main()
