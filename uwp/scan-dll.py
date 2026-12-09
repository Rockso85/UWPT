import sys
path = sys.argv[1]
data = open(path, 'rb').read()
for needle in ['Windows.Gaming.Input', 'RawGameController', 'Gamepad', 'XAudio2', 'xaudio2', 'WASAPI', 'MMDevAPI']:
    print(needle, 'utf8', data.count(needle.encode()), 'utf16', data.count(needle.encode('utf-16-le')))
