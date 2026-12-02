import sys,time; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); from m import *
import m
R=[align(load(B+k+'.wav')) for k in ['oh03','oh04']]   # alkuperäinen (ei viritetty)
m._R=texture(R[1]); m._F=fine(R[1])
Rp=profile(R[1])
sp=30550/31570
def ev(name,binary,seeds=(909,1,2,3)):
    X=[render(dict(speed=round(sp,5),seed=s),binary=binary) for s in seeds]
    T=[texture(x) for x in X]; avg={k:np.mean([t[k] for t in T],0) for k in ['fl','st','fu','k','sl']}
    pl=np.mean([proloss(profile(x),Rp)[0] for x in X]); per=np.mean([proloss(profile(x),Rp)[1] for x in X],0)
    fp=np.mean([fprint(x) for x in X],0)
    print(f'{name:6} tekstuuri {np.mean([texloss(t) for t in T]):5.2f} | spektri {pl:.2f} dB (ikkunat '+' '.join(f'{v:.1f}' for v in per)+') | sormenjälki '+' '.join(f'{v:.2f}' for v in fp)); print('       ',fmt(avg))
print('REF     ',fmt(m._R)); print('oh03 vs oh04: spektri %.2f'%proloss(profile(R[0]),Rp)[0])
ev('VANHA',HERE+'/render_old'); ev('UUSI',HERE+'/render')
t=time.time(); render({}); print('renderöinti (sis. ROMin rakennus) %.0f ms'%((time.time()-t)*1000))
