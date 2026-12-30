# scene.blend -> Template.cpp, compressé. L'interface d'origine est gardée : sans elle, Blender affiche un avertissement.
import struct, sys, zlib

data = open(sys.argv[1], 'rb').read()
assert data[:12] == b'BLENDER-v400'
out, p, keep = bytearray(data[:12]), 12, False
while p < len(data):
    code, length = struct.unpack('<4si', data[p:p + 8])
    end = p + 24 + length
    if code != b'DATA':
        keep = code.rstrip(b'\0') in (b'GLOB', b'WM', b'WS', b'SN', b'SC', b'GR', b'OB', b'ME', b'MA', b'DNA1', b'ENDB')
    if keep:
        block = bytearray(data[p:end])
        if code == b'GLOB':
            block[-1024:] = bytes(1024)   # nom du fichier d'origine
        out += block
    p = end
    if code == b'ENDB':
        break
c = zlib.compressobj(9, zlib.DEFLATED, -15)
z = c.compress(bytes(out)) + c.flush()
rows = [','.join(map(str, z[i:i + 40])) for i in range(0, len(z), 40)]
open(sys.argv[2], 'w').write('// Produit par template/pack.py : ne pas modifier.\n#include "Template.h"\n\nnamespace blend {\n'
    'const size_t kTemplateSize = %d;\nconst size_t kTemplatePacked = %d;\nconst unsigned char kTemplate[] = {\n%s};\n}\n' % (len(out), len(z), ',\n'.join(rows)))
print(len(data), len(out), len(z))
