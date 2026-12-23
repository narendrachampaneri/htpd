import glob, pymupdf, sys
pymupdf.TOOLS.mupdf_display_errors(False)
for f in sorted(glob.glob(sys.argv[1])):
    try: d = pymupdf.open(f)
    except Exception: continue
    k, pages = set(), 0
    for i in range(min(len(d), 60)):
        try: fs = [x for x in d.get_page_fonts(i) if x[2] == 'Type3']
        except Exception: continue
        if fs: pages += 1; k |= {x[0] for x in fs}
    if k:
        m = d.xref_get_key(next(iter(k)), 'FontMatrix')[1]
        print(f, 'pages', pages, 'fonts', len(k), m, d.metadata.get('producer'))
