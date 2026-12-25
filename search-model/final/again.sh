# Only the numbers of the note change: the passages must be the same, to the last question.
cd /tmp/claude-0/s/757132536798/scratchpad/wt-clean; export PYTHONPATH=reader:.; L="--tokens 500 1000 2000 3000"
python3 -m model.search.evaluate model/train_questions/*.jsonl --docs ../nn/ndocs_new --name "natural questions" --system ask $L
python3 -m model.search.evaluate ../qa/blind.jsonl --docs ../qa/docs_new --name "hidden test" --system ask $L
echo finished
