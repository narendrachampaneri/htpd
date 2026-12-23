# changes one place of the code at a time in the copy ../fix, builds the tests, and says whether any test fails
import subprocess, sys, time
from pathlib import Path
R = Path('/tmp/htpd-work/review-work/fix')
P, S = 'src/pdf_reader_pdfium.cpp', 'src/signs.cpp'
M = [
 ('private-use codes count as a code', P, " || (cp >= 0xE000 && cp <= 0xF8FF)", ""),
 ('0x7F-0x9F count as a code', P, " || (cp >= 0x7F && cp < 0xA0)", ""),
 ('no limit of the size of a drawing', P, "if ((right - left) * d.scale * (top - bottom) * d.scale > kMaxPixels) return d;", ""),
 ('ink of the neighbours is seen', P, "if (u < u0 - kNextTo || u > u1 + kNextTo) continue;", ""),
 ('faint ink counts', P, "result.seen = most >= 9 * 40;", "result.seen = most > 0;"),
 ('a picture that does not fit is used', P, "result.whole = result.seen && fits;", "result.whole = result.seen;"),
 ('no 20 characters rule', P, "constexpr std::size_t kCharactersOfText = 20;", "constexpr std::size_t kCharactersOfText = 1000;"),
 ('10 characters are enough', P, "constexpr std::size_t kCharactersOfText = 20;", "constexpr std::size_t kCharactersOfText = 10;"),
 ('hidden characters are read', P, "|| hidden[static_cast<std::size_t>(i)] || is_space_like(cp) || is_invisible(cp) ||", "|| is_space_like(cp) || is_invisible(cp) ||"),
 ('invisible characters are read', P, "|| is_space_like(cp) || is_invisible(cp) ||\n            (cp >= 0xD800", "|| is_space_like(cp) ||\n            (cp >= 0xD800"),
 ('surrogates are read', P, "(cp >= 0xD800 && cp <= 0xDFFF) || FPDFText_IsGenerated", "FPDFText_IsGenerated"),
 ('generated characters are read', P, "|| FPDFText_IsGenerated(tp, i) == 1 || FPDFText_IsHyphen(tp, i) == 1) {\n            continue;", "|| FPDFText_IsHyphen(tp, i) == 1) {\n            continue;"),
 ('hyphens are read', P, " || FPDFText_IsHyphen(tp, i) == 1) {\n            continue;", ") {\n            continue;"),
 ('rotated text is read', P, "|| !FPDFText_GetMatrix(tp, c.i, &m) || is_rotated(m, to_display)) continue;", "|| !FPDFText_GetMatrix(tp, c.i, &m)) continue;"),
 ('the matrix of the page instead of the object', P, "!FPDFPageObj_GetMatrix(object, &place)", "!FPDFText_GetMatrix(tp_, i, &place)"),
 ('no minus for a negative font size', P, "std::fabs(size) * std::hypot", "size * std::hypot"),
 ('seen: key without the box', P, "try_emplace({c.code, look.box})", "try_emplace({c.code, {}})"),
 ('fonts by name without the tag of the subset', P, "used->font = &fonts[font_name(pdf_font)];", "{ std::string nm = font_name(pdf_font); if (nm.size() > 7 && nm[6] == '+') nm.erase(0, 7); used->font = &fonts[nm]; }"),
 ('all fonts are one', P, "used->font = &fonts[font_name(pdf_font)];", "used->font = &fonts[\"\"];"),
 ('codes counted by name, not by font', P, "used = &on_page[pdf_font];", "used = &on_page[nullptr];"),
 ('letters: S 5 not alike', S, 'U"S5s", ', ''),
 ('Z 2 not alike', S, 'U"Zz2", ', ''),
 ('C ( not alike', S, 'U"Cc(", ', ''),
 ('l I 1 [ not alike', S, 'U"lI|1ı', 'U"lI|'),
 ('O 0 degree not alike', S, 'U"O0oQ°", ', ''),
 ('K kappa not alike', S, 'U"Kk", U"Kκ", ', ''),
 ('X chi not alike', S, 'U"Xχ",', ''),
 ('< and angle brackets not alike', S, 'U"<‹", U"⟨<", U"⟩>", U">›", ', ''),
 ('upsilon v, w omega not alike', S, 'U"υv", U"wω", ', ''),
 ('y gamma not alike', S, 'U"Yyγ", ', ''),
 ('9 g, 6 b not alike', S, 'U"9g", U"6b",', ''),
 ('n eta, Phi, Theta, epsilon, beta not alike', S, 'U"nη", U"Φφ", U"Θθ", U"∈ε", U"βB",', ''),
 ('primes not alike', S, 'U"\'’‘′`´,", U"\\"”“″", ', ''),
 ('dots not alike', S, 'U"·•.", ', ''),
]
only = sys.argv[1:]
for name, f, a, b in M:
    if only and not any(o in name for o in only): continue
    p = R / f; text = p.read_text(encoding='utf-8')
    if a not in text: print('??? not found:', name); continue
    p.write_text(text.replace(a, b, 1), encoding='utf-8')
    r = subprocess.run(['make', '-j2', 'build/htpd_tests', 'build/htpd'], cwd=R, capture_output=True, text=True)
    if r.returncode: print('no build:', name, r.stderr[-300:]); p.write_text(text, encoding='utf-8'); continue
    r = subprocess.run(['build/htpd_tests'], cwd=R, capture_output=True, text=True)
    failed = [l for l in r.stdout.split('\n') + r.stderr.split('\n') if l.startswith('FAIL')]
    print(('caught  ' if r.returncode else 'SURVIVES'), name, '|', len(failed), (failed[:1] or [''])[0][:90], flush=True)
    p.write_text(text, encoding='utf-8')
