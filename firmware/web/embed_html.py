# Erzeugt ../Volvo_XC70_Standheizung/web_page.h aus index.html (gzip). Aufruf: python3 embed_html.py
import gzip, os
here = os.path.dirname(os.path.abspath(__file__))
html = open(os.path.join(here, 'index.html'), 'rb').read()
gz = gzip.compress(html, 9, mtime=0)
rows = ['  ' + ','.join('0x%02x' % b for b in gz[i:i + 20]) + ',' for i in range(0, len(gz), 20)]
out = ('#pragma once\n// Weboberflaeche, gzip-komprimiert (Quelle: firmware/web/index.html). %d Byte statt %d.\n'
       '#include <Arduino.h>\nstatic const uint8_t INDEX_HTML_GZ[] PROGMEM = {\n%s\n};\n'
       'static const size_t INDEX_HTML_GZ_LEN = sizeof(INDEX_HTML_GZ);\n') % (len(gz), len(html), '\n'.join(rows))
open(os.path.join(here, '..', 'Volvo_XC70_Standheizung', 'web_page.h'), 'w').write(out)
print('ok', len(html), '->', len(gz))
