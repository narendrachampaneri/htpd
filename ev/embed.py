"""Embed the sections of the evaluation documents of one split (chunks of about 180 words, with the title path in front). usage: embed.py SPLIT"""
import sys, time, pickle, numpy as np
sys.path[:0] = ["/home/user/htpd/reader", "/home/user/htpd"]
from pathlib import Path
from eval import harness
from eval.questions import load
from htpd_reader import open_bundle
import onnxruntime as ort
sys.path.insert(0, "/tmp/htpd-work/minilm/tok")
from tokenizers import Tokenizer
M = "/tmp/htpd-work/minilm/onnx/"; O = "/tmp/htpd-work/ev/"
tok = Tokenizer.from_file(M + "tokenizer.json"); tok.enable_truncation(256); tok.enable_padding()  # pads to the longest of the batch
so = ort.SessionOptions(); so.intra_op_num_threads = 2; S = ort.InferenceSession(M + "model.onnx", so, providers=["CPUExecutionProvider"])
def embed(texts):
    order = sorted(range(len(texts)), key=lambda i: len(texts[i])); out = np.zeros((len(texts), 384), np.float32)
    for k in range(0, len(order), 48):
        ix = order[k:k+48]; e = tok.encode_batch([texts[i] for i in ix]); a = np.array([x.ids for x in e], np.int64); m = np.array([x.attention_mask for x in e], np.int64)
        h = S.run(None, {"input_ids": a, "attention_mask": m, "token_type_ids": np.zeros_like(a)})[0]; v = (h * m[..., None]).sum(1) / m.sum(1, keepdims=True); out[ix] = v / np.linalg.norm(v, axis=1, keepdims=True)
    return out
if __name__ == "__main__":
    split = sys.argv[1]; E = Path("/home/user/htpd/eval"); docs = harness.doc_splits(); t = time.time()
    qs = [q for q in load(sorted((E/"questions").glob("*.jsonl"))) if harness.split_of(q, docs) == split]; res = {}
    for b in sorted({q.bundle for q in qs}):
        bn = open_bundle(E/"bundles"/f"{b}.htpd"); T = []; own = []; by = {n.id: n for n in bn.sections}
        for i, n in enumerate(bn.sections):
            w = n.text.split() if hasattr(n, "text") else " ".join(k.text for k in n.blocks).split(); head = n.title
            for s in range(0, max(1, len(w)), 150): T.append(head + ". " + " ".join(w[s:s+180])); own.append(i)
        res[b] = (embed(T), np.array(own), [n.id for n in bn.sections], [n.page_start for n in bn.sections]); print(b, len(bn.sections), "sections", len(T), "chunks", f"{time.time()-t:.0f}s", flush=True)
    res["_q"] = {q.id: v for q, v in zip(qs, embed([q.question for q in qs]))}; pickle.dump(res, open(O + f"emb-{split}.pkl", "wb"))
