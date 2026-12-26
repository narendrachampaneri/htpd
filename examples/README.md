# Examples

One PDF, [`tests/data/sample.pdf`](../tests/data/sample.pdf), in every form that HTPD writes:

| File | Made with | For |
|---|---|---|
| [`sample.md`](sample.md) | `htpd convert sample.pdf --md` | Any AI chat: one small file |
| [`single-file/sample.htpd`](single-file/sample.htpd) | `htpd convert sample.pdf --single` | Programs and AI apps: one file with everything, also the pictures |
| [`sample.htpd/`](sample.htpd/document.md) | `htpd convert sample.pdf` | Tools and agents: one file for every section |

[`docs/FORMAT.md`](../docs/FORMAT.md) describes all three.

```sh
htpd ask examples/single-file/sample.htpd "When is the charging current reduced?"
```
