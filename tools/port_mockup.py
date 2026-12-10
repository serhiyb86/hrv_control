"""Ports the approved mockup (mockup.html) to page.h.

mockup.html is page.h's page verbatim plus three mockup-only parts, which this script drops:
  - " (MOCKUP)" in the <title>
  - the purple badge  <div class="mock">...</div>  and its  .mock{...}  CSS rule
  - the  <script> // ===================== MOCK BACKEND ... </script>  block
The rest goes into the R"HTMLPAGE(...)HTMLPAGE" string of page.h; the lines around it stay.

  python tools/port_mockup.py          write page.h (then run tools/gzip_page.py)
  python tools/port_mockup.py --check  only compare, exit 1 and show a diff if page.h differs
"""
import difflib
import os
import re
import sys

here = os.path.dirname(os.path.abspath(__file__))
sketch = os.path.dirname(here)
mock_p = os.path.join(sketch, 'mockup.html')
page_p = os.path.join(sketch, 'page.h')


def strip_mock(html):
    out, n = re.subn(r'<title>(.*?) \(MOCKUP\)</title>', r'<title>\1</title>', html, count=1)
    if n != 1:
        sys.exit('port_mockup: no "(MOCKUP)" title')
    out, n = re.subn(r'\.mock\{[^}]*\}\n', '', out, count=1)
    if n != 1:
        sys.exit('port_mockup: no .mock CSS rule')
    out, n = re.subn(r'<div class="mock">[^<]*</div>\n', '', out, count=1)
    if n != 1:
        sys.exit('port_mockup: no mock badge')
    out, n = re.subn(r'<script>\n// =+ MOCK BACKEND.*?</script>\n\n', '', out, count=1, flags=re.S)
    if n != 1:
        sys.exit('port_mockup: no MOCK BACKEND script block')
    if ')HTMLPAGE"' in out:
        sys.exit('port_mockup: the page contains )HTMLPAGE" and would end the raw string')
    return out


def main():
    check = '--check' in sys.argv
    html = strip_mock(open(mock_p, encoding='utf-8', newline='').read())
    page = open(page_p, encoding='utf-8', newline='').read()
    m = re.search(r'(R"HTMLPAGE\(\n)(.*)(\)HTMLPAGE")', page, re.S)
    if not m:
        sys.exit('port_mockup: no R"HTMLPAGE(...)HTMLPAGE" string in page.h')
    if m.group(2) == html:
        print('page.h is up to date with mockup.html')
        return
    if check:
        d = difflib.unified_diff(m.group(2).splitlines(), html.splitlines(), 'page.h', 'mockup.html', lineterm='', n=1)
        print('\n'.join(list(d)[:200]))
        sys.exit(1)
    open(page_p, 'w', encoding='utf-8', newline='').write(page[:m.start(2)] + html + page[m.end(2):])
    print('page.h updated from mockup.html; now run: python tools/gzip_page.py')


main()
