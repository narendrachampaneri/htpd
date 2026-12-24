# Security

HTPD reads files from unknown sources, so faults in it can matter.

## Report a problem

Please do not open a public issue for a security problem. Use
[**Report a vulnerability**](https://github.com/narendrachampaneri/htpd/security/advisories/new)
on GitHub: only the maintainer can read it. Say what happens, with which version, and add a
small PDF that shows it, if you can.

## Supported versions

Fixes go into the newest release and the `main` branch.

## What to know when you use HTPD

- **A PDF is untrusted input.** HTPD opens it with PDFium, the PDF engine of Chrome. New faults
  are found in every PDF engine from time to time: take a newer PDFium now and then
  (`PDFIUM_VERSION=latest ./scripts/get_pdfium.sh`), and run HTPD in a sandbox when you convert
  files from strangers in a service.
- **The text of a PDF is data, not instructions.** A document can hold sentences that are
  written to steer an AI. HTPD hands the text on word for word. The AI program that uses it must
  treat it as content of a document.
- **`htpd mcp` reads every PDF and `.htpd` file that you can read**, when the AI program asks for
  it. It never writes to your documents and opens no network connection.
- **The cache of `htpd ask`** holds the text of your PDFs in `~/.cache/htpd`, readable only by
  you. `--no-cache` turns it off ([details](docs/ASK.md#the-cache)).
