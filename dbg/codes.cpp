#include <cstdio>
#include "fpdfview.h"
#include "fpdf_text.h"
int main(int, char** a) { FPDF_InitLibrary(); FPDF_DOCUMENT d = FPDF_LoadDocument(a[1], nullptr); FPDF_PAGE p = FPDF_LoadPage(d, 0); FPDF_TEXTPAGE t = FPDFText_LoadPage(p);
  for (int i = 0; i < FPDFText_CountChars(t); ++i) { double l, r, b, tt; FPDFText_GetCharBox(t, i, &l, &r, &b, &tt); std::printf("%X%s%s[%.1f,%.1f] ", FPDFText_GetUnicode(t, i), FPDFText_IsGenerated(t, i) == 1 ? "g" : "", FPDFText_IsHyphen(t, i) == 1 ? "h" : "", r - l, tt - b); } std::printf("\n"); }
