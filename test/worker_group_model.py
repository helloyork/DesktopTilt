"""Differential MODEL of the previous repeated worker selection versus cached lists.
Not Win32/WGC execution. Proves ordering/group policy for generated snapshots."""
import random

def old(windows,pins,n,cur):
    PIN=16+1
    def of(q):return [w for w in windows if w[1]==q or w[1]<0][:40]
    def pinned():return [w for ident in pins for w in windows if w[0]==ident]
    budget_order=[of(cur),pinned()]+[of(q) for q in range(n) if q!=cur]
    foreground={w[0] for w in of(cur)+pinned()}
    each_order=[cur if k==0 else PIN if k==1 else k-2 if k-1<=cur else k-1 for k in range(n+1)]
    # Old synchronization loop uses k=0..n-1, current and pins first.
    sync_order=[cur,PIN]+[k-1 if k<=cur else k for k in range(1,n)]
    return budget_order,foreground,sync_order,each_order

def new(windows,pins,n,cur):
    PIN=17
    order=[cur,PIN]+[q for q in range(n) if q!=cur]
    groups={q:[] for q in order}
    for q in range(n):
        for w in windows:
            if (w[1]==q or w[1]<0) and len(groups[q])<40:groups[q].append(w)
    for ident in pins:
        for w in windows:
            if w[0]==ident:groups[PIN].append(w)
    foreground={w[0] for q in (cur,PIN) for w in groups[q]}
    return [groups[q] for q in order],foreground,order,order

def reserve(groups,budget,hdr):
    limited=bool(budget);seen=set();allowed=[]
    for group in groups:
        for ident,desk,minimized,width,height in group:
            if minimized or ident in seen:continue
            seen.add(ident)
            if not 0<width<=16384 or not 0<height<=16384:continue
            cost=width*height*(8 if hdr else 4)*5+2*1024*1024
            if limited and cost>budget:continue
            allowed.append(ident)
            if limited:budget-=cost
    return allowed

rng=random.Random(23048)
for i in range(5000):
    n=rng.randint(1,16);cur=rng.randrange(n)
    windows=[(j,rng.randrange(-1,n),rng.random()<.2,rng.choice([0,600,1920,3840,20000]),rng.choice([0,400,1080,2160,20000])) for j in range(rng.randrange(200))]
    rng.shuffle(windows)
    pins=rng.sample([w[0] for w in windows],rng.randrange(len(windows)+1))
    a,b=old(windows,pins,n,cur),new(windows,pins,n,cur)
    assert a==b,(i,n,cur)
    original_budget=rng.choice([0,128*1024*1024,512*1024*1024])
    hdr=bool(rng.getrandbits(1))
    assert reserve(a[0],original_budget,hdr)==reserve(b[0],original_budget,hdr)
print('PASS: 5,000 model snapshots match old group order, pin order, foreground set and budget order. Not a Windows runtime measurement.')
