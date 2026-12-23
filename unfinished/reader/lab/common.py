"""Shared by the experiments: documents, questions, never a test document."""
import json, sys
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
R = Path("/tmp/htpd-work/reader-work")
sys.path[:0] = [str(W / "reader"), str(W)]
TRAIN = ["riscv-isa", "riscv-sbi", "riscv-psabi", "riscv-plic", "devicetree", "openrisc", "pulpino", "pulpissimo",
         "neorv32", "zipcpu", "wishbone", "bbb-srm"]
TUNE = ["aaelf64", "riscv-priv"]
def bundle_path(n):
    assert n in TRAIN + TUNE, n  # a test document is never read here
    return W / "eval/bundles" / f"{n}.htpd" if n in TUNE or n == "riscv-isa" else R / "train" / f"{n}.htpd"
