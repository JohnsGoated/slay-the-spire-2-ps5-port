# What ShadowMount+ saw of this port's last runs. usage: crash.py [lines]
import ps5, sys; t = ps5.get('/data/shadowmount/debug.log').decode('utf8', 'replace').split('\n'); print('\n'.join([l[:200] for l in t if ('57202' in l and ('GAME' in l or 'MDBG' in l)) or 'signal' in l][-int(sys.argv[1] if len(sys.argv) > 1 else 6):]))
