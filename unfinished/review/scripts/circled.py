# list numbers in circles: with the digit as their right code (a font feature), or with a private-use code (Wingdings)
import mkpdf, subprocess, sys, unicodedata
font = sys.argv[1]
for mode in ('digit', 'none'):
    for chars in ('①②③④⑤⑥⑦⑧⑨', '❶❷❸❹❺❻❼❽❾', 'ⒶⒷⒸⒹⒺⒻ', '⑴⑵⑶⑷⑸⑹⑺', '¹²³⁴⁵⁶⁷⁸⁹', '₁₂₃₄₅₆₇₈₉', '½⅓¼¾⅔', 'ªº', '▪▫■□●○◆◇', '✓✔✗✘', '☐☑☒', '←↑→↓↔↕⇐⇒⇔', '⟵⟶⟷', '∅∪∩⊂⊃⊆⊇∧∨¬∀∃', '⌈⌉⌊⌋', '♀♂', '′″‴', 'ħℏℓ℘ℜℑ', '⊙⊕⊗', '≪≫≲≳≃≅∼≉', '∮∬', '⋯⋮⋱', '‖∥⊥∠△▽□', 'ϑϕϖϱςϵ'):
        def code(g, u):
            if mode == 'none': return chr(0xF000 + g % 0x800)
            if unicodedata.name(u, '').startswith('DINGBAT'): return str(int(unicodedata.numeric(u))) if unicodedata.numeric(u, None) else u
            return unicodedata.normalize('NFKC', u)[:1] if chars[0] in '①❶ⒶⓐⒶ¹₁' else u
        f = mkpdf.Font(font, 'QWERTY+X', code)
        have = [c for c in chars if ord(c) in f.cmap]
        if not have: continue
        mkpdf.build('../t/c.pdf', [f], [[(0, 12, 60, 60, c)] for c in have], (200, 200))
        lines = subprocess.run(['../probe', '../t/c.pdf'], capture_output=True, text=True).stdout.split('\n')
        res = []
        for l in lines:
            if 'SIGN' in l: p = l.split(' '); res.append(f"{have[int(p[0])]}({p[3]})->{l.split('SIGN ')[1][0]}")
        if res: print(mode, chars, ':', ' '.join(res))
