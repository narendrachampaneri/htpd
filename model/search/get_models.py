"""The free networks that the training starts from. All may be used, changed and passed on (Apache-2.0, MIT).

    python -m model.search.get_models            downloads them into model/data/search/models (0.7 GB), checked by SHA-256

Only the training needs them. `htpd ask` has its own network inside.
"""

from __future__ import annotations

import hashlib
import json
import struct
import urllib.request
from pathlib import Path

import numpy as np

MODELS = Path(__file__).resolve().parents[1] / "data" / "search" / "models"
JUDGE, FINDER, TEACHER = MODELS / "judge", MODELS / "finder", MODELS / "teacher"

SOURCES = [   # folder, repository on huggingface.co, its version, file, SHA-256
    (JUDGE, "cross-encoder/ms-marco-MiniLM-L6-v2", "233902d25c440f23af6f7d6e94d2946bac0bee0a", {
        "config.json": "380e02c93f431831be65d99a4e7e5f67c133985bf2e77d9d4eba46847190bacc",
        "vocab.txt": "07eced375cec144d27c900241f3e339478dec958f92fddbc551f295c992038a3",
        "pytorch_model.bin": "3ae17b87eda3d184502a821fddff43d82feb7c206f665a851c491ec715b497ed"}),
    (FINDER, "minishlab/potion-base-8M", "bf8b056651a2c21b8d2565580b8569da283cab23", {
        "tokenizer.json": "e67e803f624fb4d67dea1c730d06e1067e1b14d830e2c2202569e3ef0f70bb50",
        "model.safetensors": "f65d0f325faadc1e121c319e2faa41170d3fa07d8c89abd48ca5358d9a223de2"}),
    (TEACHER, "Alibaba-NLP/gte-reranker-modernbert-base", "f7481e6055501a30fb19d090657df9ec1f79ab2c", {
        "config.json": "c9316ff715158502dad782f35454eee18de984160618dc30afe7508feb46b7ce",
        "tokenizer.json": "2aea6ff4701d063e7e029b6be695a1659f2caaa2ae4fb0e8b18285818271becd",
        "tokenizer_config.json": "626c86908d7c711f93b0feffd8657b782cc2727b391f9be190240e8cafb626d5",
        "special_tokens_map.json": "ea97ecdbcc73713039d8d64dbb05e3689495c96657fbd9a18f5bed381be81049",
        "model.safetensors": "13c533d902d6a48fa97375c6856c3e60854f9228ea760e3fc18ebde057e0cf31"}),
]


def download() -> None:
    for folder, repository, version, files in SOURCES:
        folder.mkdir(parents=True, exist_ok=True)
        for name, digest in files.items():
            file = folder / name
            if not file.exists():
                print(repository, name, flush=True)
                part = file.with_name(name + ".part")
                urllib.request.urlretrieve(f"https://huggingface.co/{repository}/resolve/{version}/{name}", part)
                part.rename(file)
            with open(file, "rb") as f:
                found = hashlib.file_digest(f, "sha256").hexdigest() if hasattr(hashlib, "file_digest") else hashlib.sha256(f.read()).hexdigest()
            if found != digest:
                raise SystemExit(f"{file} is not the file that was expected ({found}). Delete it and try again.")


def word_vectors(file: Path = FINDER / "model.safetensors") -> np.ndarray:
    """The table of the finder it starts from: 256 numbers for each word piece."""
    data = file.read_bytes()
    length = struct.unpack("<Q", data[:8])[0]
    table = json.loads(data[8:8 + length])["embeddings"]
    start, end = (8 + length + x for x in table["data_offsets"])
    kind = {"F32": np.float32, "F16": np.float16}[table["dtype"]]
    return np.frombuffer(data[start:end], kind).reshape(table["shape"]).astype(np.float32)


def first_directions(vectors: np.ndarray, width: int) -> np.ndarray:
    """The directions in which the vectors differ most: a smaller table keeps these."""
    return np.linalg.svd(vectors, full_matrices=False)[2][:width].T.copy()


def first_table(width: int) -> np.ndarray:
    vectors = word_vectors()
    return vectors @ first_directions(vectors, width)


if __name__ == "__main__":
    download()
