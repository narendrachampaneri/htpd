import json,sys
old=json.load(open(sys.argv[1]))['docs']; new=json.load(open(sys.argv[2]))['docs']
for s in ('articles','articles-test'):
    for name,D in (('before',old),('after',new)):
        R=[r for r in D.values() if r['set']==s]
        t=lambda k: sum((r.get('art_'+k) or 0) for r in R)
        print(f"{s:14}{name:7} headings {t('heads_ok')}/{t('heads')} {t('heads_ok')/t('heads'):.1%} false {t('heads_false')} | paragraphs {t('paras_ok')/t('paras'):.2%} | cells {t('cells_ok')/t('cells'):.2%} | tables {t('tables_ok')/t('tables'):.1%} | signs {t('signs_ok')/t('signs'):.1%}")
print('open set, what changed (headings right, wrong, paragraphs):')
for k,a in old.items():
    if a['set']!='articles': continue
    b=new[k]; d=[(b.get(x) or 0)-(a.get(x) or 0) for x in ('art_heads_ok','art_heads_false','art_paras_ok','art_cells_ok')]
    if any(d): print('  ',k[9:],d)
