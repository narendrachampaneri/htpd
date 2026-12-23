"""Downloads the documents of lists/ again: fetch_lists.py LIST...   (pmc, pmctrain, pmcmore, wild; WORK/data/LIST/<id>/)

Articles come from the open-access part of PubMed Central (a.pdf, a.xml, a.json), the web PDFs out of the zips of the
public corpus CC-MAIN-2021-31-PDF-UNTRUNCATED. What is there already stays. The documents are for measuring on this
computer only: they belong to their authors and are never committed.
"""
import collections, concurrent.futures as cf, io, os, sys, urllib.request, zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
WORK = Path(os.environ.get("WORK", HERE))
ARTICLES = "https://pmc-oa-opendata.s3.amazonaws.com/{id}/{id}.{kind}"
ZIPS = "https://digitalcorpora.s3.amazonaws.com/corpora/files/CC-MAIN-2021-31-PDF-UNTRUNCATED/zipfiles/{zip[0]}000-{zip[0]}999/{zip}.zip"


def get(url, headers={}):
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=60) as answer:
        return answer.read()


class Remote(io.RawIOBase):
    """A file on a server that is read in parts: of a zip of gigabytes only the list and one document."""

    def __init__(self, url):
        self.url, self.at = url, 0
        with urllib.request.urlopen(urllib.request.Request(url, method="HEAD"), timeout=30) as answer:
            self.size = int(answer.headers["Content-Length"])

    def readable(self): return True
    def seekable(self): return True
    def tell(self): return self.at

    def seek(self, offset, whence=0):
        self.at = offset + (0, self.at, self.size)[whence]
        return self.at

    def readinto(self, buffer):
        end = min(self.at + len(buffer), self.size)
        data = get(self.url, {"Range": f"bytes={self.at}-{end - 1}"}) if end > self.at else b""
        buffer[:len(data)] = data
        self.at += len(data)
        return len(data)


def article(folder, name):
    for kind in ("pdf", "xml", "json"):
        path = folder / name / f"a.{kind}"
        if not path.exists():
            data = get(ARTICLES.format(id=name, kind=kind))
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)


def web_pdfs(folder, zip_name, names):
    names = [n for n in names if not (folder / n / "a.pdf").exists()]
    if names:
        with zipfile.ZipFile(io.BufferedReader(Remote(ZIPS.format(zip=zip_name)), 1 << 18)) as z:
            inside = {Path(i.filename).stem: i for i in z.infolist()}
            for name in names:
                data = z.read(inside[name])
                (folder / name).mkdir(parents=True, exist_ok=True)
                (folder / name / "a.pdf").write_bytes(data)


def main(lists):
    failed = 0
    for which in lists:
        names, folder = (HERE / "lists" / f"{which}.txt").read_text().split(), WORK / "data" / which
        if which == "wild":
            by_zip = collections.defaultdict(list)
            for name in names:
                by_zip[name[:4]].append(name)
            jobs = [(web_pdfs, folder, z, n) for z, n in by_zip.items()]
        else:
            jobs = [(article, folder, n) for n in names]
        with cf.ThreadPoolExecutor(8) as pool:
            for job, future in [(j, pool.submit(*j)) for j in jobs]:
                if error := future.exception():
                    failed += 1
                    print("MISSING", which, job[2], repr(error)[:100], file=sys.stderr)
        print(which, sum((folder / n / "a.pdf").exists() for n in names), "of", len(names))
    return failed > 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]) if sys.argv[1:] else __doc__)
