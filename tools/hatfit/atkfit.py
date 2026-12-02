import sys,itertools; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); from m import *
R=align(load(B+'oh04.wav')); sp=round(30550/31570,5)
TS=[0,0.5,1,1.5,2,3,4,6,8,12,16,24,32,48]
BW=[(300,1500),(1500,4000),(4000,8000),(8000,14000),(14000,21000)]; BT=[(0,2),(2,5),(5,10),(10,20),(20,35),(35,50)]
def feat(x):
    body=np.sqrt(np.mean(x[int(0.05*fs):int(0.1*fs)]**2))
    a=[20*np.log10(np.sqrt(np.mean(x[int(TS[i]*fs/1000):int(TS[i+1]*fs/1000)]**2))/body+1e-9) for i in range(len(TS)-1)]
    b=[]
    for lo,hi in BW:
        s=bandsig(x[:int(0.2*fs)],lo,hi); bb=np.sqrt(np.mean(s[int(0.05*fs):int(0.1*fs)]**2))
        b+=[20*np.log10(np.sqrt(np.mean(s[int(p*fs/1000):int(q*fs/1000)]**2))/bb+1e-9) for p,q in BT]
    return np.array(a),np.array(b)
ra,rb=feat(R)
def ev(args,binary,seeds=(909,1,2,3)):
    F=[feat(render(dict(args,speed=sp,seed=s),binary=binary)) for s in seeds]
    A=np.mean([f[0] for f in F],0); Bm=np.mean([f[1] for f in F],0)
    return np.sqrt(np.mean((A-ra)**2)), np.sqrt(np.mean((Bm-rb)**2)), A, Bm
if __name__=='__main__':
    res=[]
    for T,atk,cl,spl in itertools.product(['0.045','0.06'],[2.6,3.2,3.8],[0.0,0.05],[0.3,0.5,0.8]):
        la,lb,A,Bm=ev(dict(attack=atk,click=cl,splash=spl),HERE+f'/rT_{T}')
        res.append((la+lb,la,lb,T,atk,cl,spl,A)); 
    res.sort(key=lambda r:r[0])
    print('ref aika:',' '.join(f'{v:5.1f}' for v in ra))
    for r in res[:6]: print('%.2f (aika %.2f kaista %.2f) T %s attack %.1f click %.2f splash %.1f |'%r[:7],' '.join(f'{v:5.1f}' for v in r[7]))
