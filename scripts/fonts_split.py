import pickle,re,random,collections
D='/tmp/htpd-work/data/'; E=pickle.load(open(D+'fonts.pkl','rb'))
fam=lambda s: re.split(r'_|(?<=[a-z])(?=[A-Z])|\d',s)[0].lower()[:7]
f=sorted({fam(s) for _,_,s in E}); random.Random(3).shuffle(f); keep=set(f[:len(f)//5]); print(len(f),'families; proof:',sorted(keep))
pickle.dump([(c,x) for c,x,s in E if fam(s) not in keep],open(D+'fonts-learn.pkl','wb')); pickle.dump([(c,x,s) for c,x,s in E if fam(s) in keep],open(D+'fonts-proof.pkl','wb'))
