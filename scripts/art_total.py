import json,sys
for v in sys.argv[1:]:
    r=json.load(open(f'/home/user/htpd/build/bench/art-{v}.json'))
    for part in ('articles','articles-test'):
        d=[x for x in r['docs'].values() if x.get('set')==part]; s=lambda k: sum(x[k] or 0 for x in d)
        if d: print(f"{v:8}{part:14}{len(d):4} time {s('time_s'):.1f} | headings {s('art_heads_ok')/s('art_heads'):.3f} of {s('art_heads')} false {s('art_heads_false')} | paragraphs {s('art_paras_ok')/s('art_paras'):.3f} of {s('art_paras')} | cells {s('art_cells_ok')/s('art_cells'):.3f} of {s('art_cells')} | tables {s('art_tables_ok')/s('art_tables'):.3f} of {s('art_tables')} | signs {s('art_signs_ok')/max(1,s('art_signs')):.3f} of {s('art_signs')} extra {s('art_signs_extra')} | lost {s('lost_words')} moved {s('moved_words')} invented {s('invented_words')} kept headers {s('furniture_kept')}")
    bad=[(k,x['error'][:80]) for k,x in r['docs'].items() if 'error' in x]
    if bad: print('   errors:',bad)
