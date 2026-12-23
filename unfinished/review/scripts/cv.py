# a CV with FontAwesome icons (right private-use codes), as LaTeX's fontawesome package or a browser writes it
import mkpdf, sys
fa = mkpdf.Font('../webfonts/icons/fontawesome-webfont.ttf', 'QWERTY+FontAwesome')
tx = mkpdf.Font('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 'QWERTZ+DejaVuSans')
rows = [('\uf02d', 'Education'), ('\uf091', 'Awards: first prize in the regional contest of 2019'), ('\uf001', 'Hobbies: piano, choir'),
        ('\uf059', 'Questions? Write to me'), ('\uf05d', 'Driving licence'), ('\uf0c9', 'Menu of the site'), ('\uf095', '+49 30 1234567')]
mkpdf.build(sys.argv[1], [tx, fa], [[x for k, (i, t) in enumerate(rows) for x in ((1, 11, 60, 760 - 24 * k, i), (0, 11, 80, 760 - 24 * k, t))]])
