import glob, json, os
from datetime import datetime
base = os.path.expanduser("~/.claude/projects/*/")
logs = glob.glob(base + os.environ.get("CLAUDE_CODE_SESSION_ID", "-") + ".jsonl") or sorted(glob.glob(base + "*.jsonl"), key=os.path.getmtime)
sec = lambda s: datetime.fromisoformat(s.replace("Z", "+00:00")).timestamp()
def read(path, start=None):
    calls, last = {}, None
    for line in open(path, encoding="utf-8", errors="replace"):
        try: d = json.loads(line)
        except ValueError: continue
        m = d.get("message") or {}; c = m.get("content") or ""
        if d.get("type") == "user" and start is None and "DOCUMENT TEST" in json.dumps(c): start = sec(d["timestamp"])
        if d.get("type") != "assistant" or start is None or not m.get("usage") or m["model"][0] == "<": continue
        k = calls.setdefault(m["id"], {"do": []}); k.update(u=m["usage"], end=sec(d["timestamp"]), model=m["model"])
        for b in c if isinstance(c, list) else []:
            if b.get("type") != "tool_use": continue
            i = b["input"]; f = os.path.basename(str(i.get("file_path", "")))
            k["do"].append(" ".join(str(x) for x in (b["name"], f, i.get("pages") or i.get("offset") or "", i.get("pattern") or str(i.get("command", ""))[:50]) if x))
            if b["name"] == "Write" and f == "answers.md": last = m["id"]
    return start, list(calls.items()), last
start, calls, last = read(logs[-1])
n = next((i for i, (k, _) in enumerate(calls) if k == last), len(calls) - 1) + 1
size = lambda u: u.get("input_tokens", 0) + u.get("cache_creation_input_tokens", 0) + u.get("cache_read_input_tokens", 0)
helpers = [read(p, 0)[1] for p in glob.glob(logs[-1][:-6] + "/subagents/*.jsonl")]
used = [v for _, v in calls[:n]] + [v for h in helpers for _, v in h]
add = lambda name: sum(v["u"].get(name, 0) for v in used)
new, again, out = add("input_tokens") + add("cache_creation_input_tokens"), add("cache_read_input_tokens"), add("output_tokens")
think = sum((v["u"].get("output_tokens_details") or {}).get("thinking_tokens", 0) for v in used)
price = {"opus-5-6": (4, .2, 20), "opus-5-5": (4, .2, 20), "sonnet-5-6": (2, .1, 10), "sonnet-5-5": (2, .1, 10), "fable-5-2": (8, .2, 40)}
cost = 0
for v in used:
    p = next((x for name, x in price.items() if name in v["model"]), None)
    if p is None: cost = None; break
    u = v["u"]; hour = (u.get("cache_creation") or {}).get("ephemeral_1h_input_tokens", 0)
    cost += (u.get("input_tokens", 0) * p[0] + hour * 2 * p[0] + (u.get("cache_creation_input_tokens", 0) - hour) * 1.25 * p[0] + u.get("cache_read_input_tokens", 0) * p[1] + u.get("output_tokens", 0) * p[2]) / 1e6
print("Model:", ", ".join(sorted({v["model"] for v in used})), "| helpers:", len(helpers))
print(f"Time: {calls[n - 1][1]['end'] - start:.0f} seconds")
print(f"Tokens read for the first time: {new:,}\nTokens read again from the cache: {again:,}\nTokens written: {out:,} (thinking: {think:,})")
print(f"Conversation size: {size(calls[0][1]['u']):,} tokens at the first step, {size(calls[n - 1][1]['u']):,} at the last step")
print("Price at API rates:", "unknown model" if cost is None else f"${cost:.2f}")
plus = [size(b["u"]) - size(a["u"]) for (_, a), (_, b) in zip(calls, calls[1:])] + [0]
doc = sum(plus[i] - v["u"]["output_tokens"] for i, (_, v) in enumerate(calls[:n]) if any(x.split()[0] in ("Read", "Grep", "Glob") for x in v["do"]))
print(f"Tokens for opening the document: {doc:,}" if doc else "The document came with the first message: compare the size at the first step")
if any("measure.py" in x for x in calls[n - 1][1]["do"]): print("Note: this script was written in the same step as the answers, so tokens written and time are a little too high")
print("Steps (seconds, tokens added, what was done):")
for i, (_, v) in enumerate(calls[:n]):
    print(f"{i + 1:3} {v['end'] - (calls[i - 1][1]['end'] if i else start):5.0f} s {plus[i]:+8,}  {'; '.join(v['do']) or 'text'}")
