"""The judge: a small BERT network in plain PyTorch. It reads a question together with a passage and gives a score.

src/search_network.cpp does the same sums in the program.
"""

from __future__ import annotations

import json
from pathlib import Path

import torch
import torch.nn.functional as F
from torch import nn

from .word_pieces import END, START, WordPieces

MOST_OF_QUESTION, MOST = 40, 160   # word pieces: of the question, and of "[CLS] question [SEP] passage [SEP]"


class Layer(nn.Module):
    def __init__(self, width: int, heads: int, inner: int) -> None:
        super().__init__()
        self.heads = heads
        self.q, self.k, self.v, self.o = (nn.Linear(width, width) for _ in range(4))
        self.f1, self.f2 = nn.Linear(width, inner), nn.Linear(inner, width)
        self.n1, self.n2 = nn.LayerNorm(width, eps=1e-12), nn.LayerNorm(width, eps=1e-12)

    def forward(self, x: torch.Tensor, mask: torch.Tensor, drop: float) -> torch.Tensor:
        n, places, width = x.shape
        q, k, v = (f(x).view(n, places, self.heads, -1).transpose(1, 2) for f in (self.q, self.k, self.v))
        y = F.scaled_dot_product_attention(q, k, v, attn_mask=mask, dropout_p=drop if self.training else 0.0)
        x = self.n1(x + F.dropout(self.o(y.transpose(1, 2).reshape(n, places, width)), drop, self.training))
        return self.n2(x + F.dropout(self.f2(F.gelu(self.f1(x))), drop, self.training))


class Judge(nn.Module):
    def __init__(self, layers: int, width: int, heads: int, inner: int, words: int = 30522, places: int = 512) -> None:
        super().__init__()
        self.sizes = dict(layers=layers, width=width, heads=heads, inner=inner, words=words, places=places)
        self.words, self.places, self.parts = nn.Embedding(words, width), nn.Embedding(places, width), nn.Embedding(2, width)
        self.norm = nn.LayerNorm(width, eps=1e-12)
        self.layers = nn.ModuleList(Layer(width, heads, inner) for _ in range(layers))
        self.pool, self.out = nn.Linear(width, width), nn.Linear(width, 1)
        self.drop = 0.0

    def forward(self, words: torch.Tensor, parts: torch.Tensor, mask: torch.Tensor) -> torch.Tensor:
        x = self.norm(self.words(words) + self.places(torch.arange(words.shape[1]))[None] + self.parts(parts))
        x = F.dropout(x, self.drop, self.training)
        for layer in self.layers:
            x = layer(x, mask[:, None, None, :].bool(), self.drop)
        return self.out(F.dropout(torch.tanh(self.pool(x[:, 0])), self.drop, self.training))[:, 0]

    def with_share_of(self, start: Judge, share: float) -> Judge:
        """A new judge: the mean of this one and the network that its training started from, weight by weight. A share of the
        old network makes the new one better, also on what it was trained for: it forgets less."""
        mixed = Judge(**self.sizes)
        old = start.state_dict()
        mixed.load_state_dict({name: w.lerp(old[name], share) for name, w in self.state_dict().items()})
        return mixed.eval()

    def save(self, file: Path) -> None:
        torch.save(dict(sizes=self.sizes, weights=self.state_dict()), file)

    @staticmethod
    def open(path: Path) -> Judge:
        """A file written by save(), or a folder with a BERT cross-encoder (config.json, pytorch_model.bin)."""
        if path.is_dir():
            return from_bert(path)
        kept = torch.load(path, weights_only=True)
        judge = Judge(**kept["sizes"])
        judge.load_state_dict(kept["weights"])
        return judge.eval()


NAMES = {"q": "attention.self.query", "k": "attention.self.key", "v": "attention.self.value", "o": "attention.output.dense",
         "n1": "attention.output.LayerNorm", "f1": "intermediate.dense", "f2": "output.dense", "n2": "output.LayerNorm"}


def from_bert(folder: Path) -> Judge:
    c = json.loads((folder / "config.json").read_text())
    d = torch.load(folder / "pytorch_model.bin", map_location="cpu", weights_only=True)
    judge = Judge(c["num_hidden_layers"], c["hidden_size"], c["num_attention_heads"], c["intermediate_size"], c["vocab_size"],
                  c["max_position_embeddings"])
    w = {"words.weight": d["bert.embeddings.word_embeddings.weight"], "places.weight": d["bert.embeddings.position_embeddings.weight"],
         "parts.weight": d["bert.embeddings.token_type_embeddings.weight"]}
    for kind in ("weight", "bias"):
        w[f"norm.{kind}"] = d[f"bert.embeddings.LayerNorm.{kind}"]
        w[f"pool.{kind}"] = d[f"bert.pooler.dense.{kind}"]
        w[f"out.{kind}"] = d[f"classifier.{kind}"]
        for i in range(c["num_hidden_layers"]):
            for ours, theirs in NAMES.items():
                w[f"layers.{i}.{ours}.{kind}"] = d[f"bert.encoder.layer.{i}.{theirs}.{kind}"]
    judge.load_state_dict(w)
    return judge.eval()


def batch(pairs: list[tuple[list[int], list[int]]]) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor]:
    """Word pieces of questions and passages as one table: the pieces, which part each belongs to, which places are used."""
    rows = []
    for question, passage in pairs:
        question = question[:MOST_OF_QUESTION]
        first = [START, *question, END]
        rows.append((first, [*passage[:MOST - 1 - len(first)], END]))
    longest = max(len(a) + len(b) for a, b in rows)
    words, parts, mask = (torch.zeros(len(rows), longest, dtype=torch.long) for _ in range(3))
    for i, (a, b) in enumerate(rows):
        n = len(a) + len(b)
        words[i, :n] = torch.tensor(a + b)
        parts[i, len(a):n] = 1
        mask[i, :n] = 1
    return words, parts, mask


@torch.no_grad()
def scores(judge: Judge, pieces: WordPieces, question: str, passages: list[str], at_once: int = 64) -> list[float]:
    asked = pieces.cut(question)
    cut = [pieces.cut(p) for p in passages]
    order = sorted(range(len(cut)), key=lambda i: len(cut[i]))   # those of one length together: less empty places
    out = [0.0] * len(cut)
    for i in range(0, len(order), at_once):
        part = order[i:i + at_once]
        for j, score in zip(part, judge(*batch([(asked, cut[j]) for j in part])).tolist()):
            out[j] = score
    return out
