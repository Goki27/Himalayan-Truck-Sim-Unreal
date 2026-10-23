"""Exact, EOL-keeping patches for the project's CRLF / LF files: sub(path, old, new) asserts that `old` (written with LF) is in the file exactly once and keeps the file's line endings."""
import io


def sub(path, old, new, count=1):
    with io.open(path, 'r', encoding='utf-8', newline='') as f:
        text = f.read()
    crlf = '\r\n' in text
    if crlf:
        old = old.replace('\r\n', '\n').replace('\n', '\r\n')
        new = new.replace('\r\n', '\n').replace('\n', '\r\n')
    n = text.count(old)
    assert n == count, '%s: anchor found %d times (wanted %d): %r' % (path, n, count, old[:80])
    text = text.replace(old, new)
    with io.open(path, 'w', encoding='utf-8', newline='') as f:
        f.write(text)
    print('patched', path, 'CRLF' if crlf else 'LF')
