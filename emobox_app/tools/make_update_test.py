"""Self-update test helpers for the GitHub build (not used in the real app).

  make_update_test.py <flutter project>   point the updater at http://10.0.2.2:8000 (the computer
                                          running the emulator) and allow plain http there
  make_update_test.py --releases <dir>    write releases.json describing <dir>/emobox-1001.apk
"""
import hashlib, json, os, sys

if sys.argv[1] == '--releases':
    d = sys.argv[2]
    apk = os.path.join(d, 'emobox-1001.apk')
    data = open(apk, 'rb').read()
    base = 'http://10.0.2.2:8000/'
    rel = [
        # firmware releases must be ignored by the app updater
        {'tag_name': 'fw-9.9.9-build-77', 'draft': False, 'prerelease': False,
         'assets': [{'name': 'EMOBOX-firmware-9.9.9.bin', 'size': 10, 'browser_download_url': base + 'nothing.bin'}]},
        # the new build: the updater must take the x86_64 file (the others don't exist -> test fails if picked)
        {'tag_name': 'app-9.9.1001-build-1001', 'draft': False, 'prerelease': False,
         'assets': [
             {'name': 'EMOBOX-9.9.1001-arm64.apk', 'size': 5, 'browser_download_url': base + 'missing-arm64.apk'},
             {'name': 'EMOBOX-9.9.1001-x86_64.apk', 'size': len(data), 'browser_download_url': base + 'emobox-1001.apk',
              'digest': 'sha256:' + hashlib.sha256(data).hexdigest()},
             {'name': 'EMOBOX-9.9.1001.apk', 'size': 5, 'browser_download_url': base + 'missing-universal.apk'},
         ]},
        # an older one and a draft: must be ignored
        {'tag_name': 'app-9.9.999-build-999', 'draft': False, 'prerelease': False, 'assets': []},
        {'tag_name': 'app-9.9.5000-build-5000', 'draft': True, 'prerelease': False, 'assets': []},
    ]
    json.dump(rel, open(os.path.join(d, 'releases.json'), 'w'), indent=1)
    print('releases.json written,', len(data), 'bytes')
    sys.exit(0)

proj = sys.argv[1]
up = os.path.join(proj, 'android/app/src/main/kotlin/com/emobox/emobox_app/Updater.kt')
s = open(up).read()
old = '"https://api.github.com/repos/$REPO/releases?per_page=30"'
assert old in s, 'release URL not found in Updater.kt'
s = s.replace(old, '"http://10.0.2.2:8000/releases.json"')
open(up, 'w').write(s)
man = os.path.join(proj, 'android/app/src/main/AndroidManifest.xml')
m = open(man).read()
m = m.replace('<application', '<application android:usesCleartextTraffic="true"', 1)
open(man, 'w').write(m)
print('test build: updater reads http://10.0.2.2:8000/releases.json')
