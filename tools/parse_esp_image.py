import struct

def parse(path):
    f = open(path, 'rb').read()
    print('=' * 20, path.split(chr(92))[-1], f'({len(f)} B)')
    print(f'bytes[0:32]: ' + ' '.join(f'{x:02X}' for x in f[0:32]))
    print(f'bytes[12:44]: ' + ' '.join(f'{x:02X}' for x in f[12:44]))
    print(f'bytes[24:56]: ' + ' '.join(f'{x:02X}' for x in f[24:56]))
    print(f'bytes[28:60]: ' + ' '.join(f'{x:02X}' for x in f[28:60]))
    print(f'bytes[32:64]: ' + ' '.join(f'{x:02X}' for x in f[32:64]))

parse(r'D:\Downloads\MAKCM_Files-sdebzv\MAKCM_Files\MAKCU_LEFT.bin')


