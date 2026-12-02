import sys; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); from atkfit import *
import sys
la,lb,A,Bm=ev(dict(splash=float(ARG) if (ARG:=None) else 0.3) if False else {}, HERE+'/render')
print('aika  ref:',' '.join(f'{v:5.1f}' for v in ra)); print('aika  syn:',' '.join(f'{v:5.1f}' for v in A), ' loss %.2f / %.2f'%(la,lb))
for i,(lo,hi) in enumerate(BW):
    print(f'{lo:5}-{hi:5} ref',' '.join(f'{v:5.1f}' for v in rb[i*6:i*6+6]),' syn',' '.join(f'{v:5.1f}' for v in Bm[i*6:i*6+6]),' ero',' '.join(f'{v:5.1f}' for v in (rb-Bm)[i*6:i*6+6]))
