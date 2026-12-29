"""Speed and garbage collections during an auto-player run, floor by floor."""
import ps5, re, sys
t = ps5.get('/data/homebrew/PPSA57202/log.txt').decode('utf8', 'replace').split('\n'); f = []; room = ''; 
for l in t:
    if (m := re.search(r'Entering (\w+) room \((.*?)\)', l)): room = m[2] + ' ' + m[1]
    if (m := re.search(r'ps5: ([\d.]+) fps, frame ([\d.]+) ms on average, ([\d.]+)', l)): f.append((m[1], m[3]))
    if (m := re.search(r'context=pre-room.*?GC0=(\d+)\S* GC1=(\d+)\S* GC2=(\d+)', l)): print('%-28s GCs %s %s %s | fps %s' % (room, m[1], m[2], m[3], ' '.join(x[0] for x in f))); f = []
print(room, 'fps', ' '.join(x[0] for x in f)); print('\n'.join(l[:150] for l in t[-2:]))
