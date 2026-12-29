"""Same auto-played run each time, then one line of numbers. usage: bench.py <name> <seconds> [ENV=value]..."""
import ps5, sys, re, subprocess, time, os, json
H=os.path.dirname(os.path.abspath(__file__)); n,secs,env=sys.argv[1],int(sys.argv[2]),sys.argv[3:]
r=lambda *a: subprocess.run([sys.executable,*a],capture_output=True,text=True,cwd=os.path.join(H,'..'))
def free():
    for _ in range(360):
        if "'home_screen': True" in r('build/play.py','state').stdout: return
        time.sleep(5)
    print('console never free'); sys.exit(1)
if 'PPSA57202' in r('build/play.py','state').stdout: r('build/play.py','close'); time.sleep(4)
free(); r('build/play.py','eboot','game'); o=r('build/probe.py','on','PS5TEST1',*env)
if o.returncode: print(o.stderr[-400:]); sys.exit(1)
st=r('build/play.py','state').stdout; 
for _ in range(20):
    l=r('build/play.py','launch','--while-converting')
    if '"ok":true' in l.stdout: break
    free()
time.sleep(secs)
if 'PPSA57202' not in r('build/play.py','state').stdout: print(n,'the game is no longer in front')
if any('PerfMap' in e for e in env):      # the storage can only be read while the game runs
    f=ps5.ftp(); D='/mnt/sandbox/PPSA57202_000/download0'
    for d in (D,D+'/test'):
        L=ps5.ls(f,d) or {}; M=sorted((x for x in L if x.startswith('perf-')),key=lambda x:int(x[5:-4]))
        if M and d.endswith('test'): open(os.path.join(H,'..','out','perf.map'),'wb').write(ps5.get(d+'/'+M[-1]))
        elif M:
            for x in M: f.delete(d+'/'+x)
        print(d,M)
    open(os.path.join(H,'..','out','prof.txt'),'wb').write(ps5.get('/data/homebrew/PPSA57202/user/prof.txt'))
t=ps5.get('/data/homebrew/PPSA57202/log.txt').decode('utf8','replace'); open(os.path.join(H,'..','out','bench-%s.log'%n),'w',encoding='utf8').write(t); r('build/play.py','close')
i=t.find('Entering'); s=[(int(a),int(b),int(c),int(d)) for a,b,c,d in re.findall(r'\[slow\] (\d+) ms: gc (\d+) \(full (\d+)\), jit (\d+)',t[i:])]; fl=re.findall(r'Entering \w+ room \((.*?)\)',t)
f=sum(int(x) for x in re.findall(r'\[frames\] (\d+)',t)[1:])
print('%-14s frames %d slow>25 %d >60 %d >150 %d | lost %d ms: gc %d jit %d | worst %d | %s%s%s'%(n,f,len(s),sum(x[0]>60 for x in s),sum(x[0]>150 for x in s),sum(x[0]-17 for x in s),sum(x[1] for x in s),sum(x[3] for x in s),max([x[0] for x in s] or [0]),fl[-1] if fl else 'no run',' CRASH' if 'fatal' in t else '',' (uploads running)' if 'sent: True' in st else ''))
