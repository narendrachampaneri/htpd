# The search network - model card

`htpd ask` finds the passages of a document that answer a question. A small neural network inside the program does it:
`model/htpd-search.bin`, 28 MB. This page says what it is, how it was trained, how good it is, and what it cannot do.
What the program does with it, step by step: [`docs/ASK.md`](../../docs/ASK.md#how-it-works).

## What it is

| Part | What it does | Made from |
|---|---|---|
| **Finder** | A table with 128 numbers for each of 29,528 word pieces. It says roughly what a text is about, and it is so fast that it looks at every passage of the document. | [potion-base-8M](https://huggingface.co/minishlab/potion-base-8M) (MIT), made smaller: the 128 directions in which its 256 numbers differ most |
| **Judge** | A BERT network with 6 layers, 384 numbers wide, 23 million weights. It reads the question together with one passage and gives a score. It reads only the 100 best passages of the word search and the finder. | [ms-marco-MiniLM-L6-v2](https://huggingface.co/cross-encoder/ms-marco-MiniLM-L6-v2) (Apache-2.0), then trained as below |

Large tables are stored in 8 bits. It runs on a normal processor, without a library, a graphics card or the internet.
The network does not write: it only chooses. Every word that comes out stands in the document.

## Training

A question of a person who has not read the document uses other words than the document: *"how hot may it get"*, not
*"maximum junction temperature"*. So the judge learned from such questions.

1. **Questions.** 7,950 questions about 446 documents: manuals of free programs (4,391), PDFs from the web (2,652),
   scientific articles and hardware manuals (907). 45 % are everyday questions, 30 % those of an expert, 14 % only key
   words, 11 % ask two things. 988 of them have no answer in their document. An AI model wrote them (Claude Haiku) after
   it read a piece of the document; a second run with other passages of the same document threw out what was not
   answered or not clear. No person checked them.
2. **Teacher.** A network six times as large,
   [gte-reranker-modernbert-base](https://huggingface.co/Alibaba-NLP/gte-reranker-modernbert-base) (Apache-2.0), read
   each question with about 17 candidate passages and gave 136,180 scores.
3. **Judge.** The small network learned to put the passages into the order of the teacher, and first those that the
   question was written for. Nearly three hours on 4 processors, no graphics card.
4. **Mixture.** The network in the program is the mean, weight by weight, of the trained one (70 %) and of the free one
   that the training started from (30 %). So it forgets less of what the free one knew: the right passage came first more
   often than with the trained one alone.

The finder was trained, too. It became no better: the right passage was among the best 80 as often as before. So its
table is the free one.

## How good it is

How often do the words that answer the question stand, word for word, in the text that the AI gets? This is a lower
limit, because another passage may answer as well.

**Hidden test**: 538 questions about 40 documents, and 91 questions that their document does not answer. The documents
were set aside before any question was written, and documents like them were taken out of the training. Another AI
model wrote the questions (Claude Sonnet), with other instructions. The test ran after every choice was made. Two things
changed after it: the limit of a note ([limits](#limits)), and the headings that the converter finds, corrected on other
documents. So all numbers were measured once more; none of them moved by more than 0.4 points. The tokens are words and
signs, as `--tokens` counts them.

<!-- numbers: hidden test, answer in the text -->
| What the AI gets, at most | 500 tokens | 1,000 tokens | 2,000 tokens | 3,000 tokens |
|---|---:|---:|---:|---:|
| **`htpd ask`** | **77.3 %** | **82.5 %** | **87.0 %** | **88.5 %** |
| Pieces of 100 words, found by a neural network (bge-small-en-v1.5) | 61.5 % | 71.4 % | 80.1 % | 84.4 % |
| Pieces of 500 words, found by a neural network (bge-small-en-v1.5) | 35.3 % | 49.8 % | 62.6 % | 69.7 % |
| Pieces of 100 words, found by their words (BM25) | 61.9 % | 68.8 % | 78.1 % | 81.6 % |
| Pieces of 500 words, found by their words (BM25) | 49.1 % | 60.8 % | 70.3 % | 75.3 % |
| Whole sections, found by the older reader in Python | 22.1 % | 25.1 % | 28.3 % | 29.7 % |
<!-- numbers: end -->

Only the everyday questions of it:

<!-- numbers: hidden test, answer in the text, everyday -->
| What the AI gets, at most | 500 tokens | 1,000 tokens | 2,000 tokens | 3,000 tokens |
|---|---:|---:|---:|---:|
| **`htpd ask`** | **58.4 %** | **65.7 %** | **72.1 %** | **75.5 %** |
| Pieces of 100 words, found by a neural network (bge-small-en-v1.5) | 46.4 % | 57.9 % | 66.1 % | 73.0 % |
| Pieces of 500 words, found by a neural network (bge-small-en-v1.5) | 27.0 % | 37.3 % | 50.2 % | 58.4 % |
| Pieces of 100 words, found by their words (BM25) | 33.9 % | 41.2 % | 53.6 % | 60.5 % |
| Pieces of 500 words, found by their words (BM25) | 20.2 % | 32.2 % | 43.3 % | 49.4 % |
| Whole sections, found by the older reader in Python | 1.7 % | 2.6 % | 4.7 % | 6.0 % |
<!-- numbers: end -->

**Natural questions**: 374 questions about 12 manuals of processors and boards ([`model/train_questions`](../train_questions)).
The manuals were not in the training of the judge. But the number of passages, their size and the limits of `htpd ask`
were chosen with them, so the hidden test is the fairer one.

<!-- numbers: natural questions, answer in the text -->
| What the AI gets, at most | 500 tokens | 1,000 tokens | 2,000 tokens | 3,000 tokens |
|---|---:|---:|---:|---:|
| **`htpd ask`** | **68.2 %** | **76.7 %** | **82.6 %** | **85.3 %** |
| Pieces of 100 words, found by a neural network (bge-small-en-v1.5) | 48.7 % | 60.2 % | 70.3 % | 79.1 % |
| Pieces of 500 words, found by a neural network (bge-small-en-v1.5) | 23.0 % | 34.8 % | 48.1 % | 55.3 % |
| Pieces of 100 words, found by their words (BM25) | 46.3 % | 57.5 % | 66.6 % | 71.7 % |
| Pieces of 500 words, found by their words (BM25) | 28.3 % | 42.5 % | 59.1 % | 66.0 % |
| Whole sections, found by the older reader in Python | 25.7 % | 32.6 % | 39.0 % | 42.5 % |
<!-- numbers: end -->

**Older test**: 111 questions about two manuals, in the words of the manual ([`eval/questions`](../../eval/questions)).
Such questions are easy for every search that compares words, and the older reader was made for them.

<!-- numbers: older test, answer in the text -->
| What the AI gets, at most | 500 tokens | 1,000 tokens | 2,000 tokens | 3,000 tokens |
|---|---:|---:|---:|---:|
| **`htpd ask`** | **87.4 %** | **92.8 %** | **96.4 %** | **97.3 %** |
| Pieces of 100 words, found by a neural network (bge-small-en-v1.5) | 69.4 % | 81.1 % | 85.6 % | 89.2 % |
| Pieces of 500 words, found by a neural network (bge-small-en-v1.5) | 32.4 % | 45.9 % | 57.7 % | 66.7 % |
| Pieces of 100 words, found by their words (BM25) | 73.0 % | 83.8 % | 89.2 % | 92.8 % |
| Pieces of 500 words, found by their words (BM25) | 55.0 % | 71.2 % | 80.2 % | 87.4 % |
| Whole sections, found by the older reader in Python | 64.9 % | 77.5 % | 83.8 % | 92.8 % |
<!-- numbers: end -->

All numbers, also for the other kinds of questions: [`results.json`](results.json).

## Limits

* It was trained on English. The word search works in most other languages, the network hardly.
* It learned from manuals, reports and articles. On contracts, novels or tables without words it was not tested.
* It does not know whether a passage answers, only how near it comes. The note `The document may not answer this` stands
  only where nothing comes near. With a higher limit it stood above every sixth question of the hidden test, and it was no
  better than chance there; so the limit was lowered after that test. The passages did not change.
* The questions of the training were written by an AI model. Real people ask in still other ways.
* It cannot see pictures.

## Do it again

```sh
pip install numpy torch transformers
export PYTHONPATH=reader:.
python -m model.search.get_models                                             # the free networks, checked by SHA-256
python -m model.search.label QUESTIONS.jsonl --docs DIR --out scores.jsonl    # the teacher
python -m model.search.train_judge scores.jsonl --out judge.pt                # the judge
python -m model.search.pack --judge judge.pt --start-share 0.3 --unsure-below 0 --out model/htpd-search.bin
make && python -m model.search.evaluate TEST.jsonl --docs DIR                 # does the text hold the answer?
```

`DIR` holds the documents: `htpd convert manual.pdf --single --figures off -o DIR/manual.htpd`. A line of the questions
is JSON: `{"doc": "manual", "q": "How hot may it get?", "a": "85 °C", "style": "everyday", "answerable": true}`, with
the exact words of the document in `a`.

[`questions.jsonl`](questions.jsonl) holds the questions about manuals and articles that are free to pass on,
[`documents.tsv`](documents.tsv) where these documents are. The questions about PDFs from the web are not published,
because nobody knows the licence of those PDFs.

## License

Apache-2.0, like everything here. The networks it was made from are free as well: [`NOTICE`](../../NOTICE).
