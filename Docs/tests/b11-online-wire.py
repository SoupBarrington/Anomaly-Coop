"""Independent validation of the real host's protocol-10 identity table."""
import struct
from collections import Counter, defaultdict, deque


def validate_table(data):
    assert 8 <= len(data) <= 8 * 1024 * 1024 and data[:4] == b'COI2'
    count, = struct.unpack_from('<I', data, 4)
    assert 0 < count <= 65535
    records, lives, offset = {}, set(), 8
    for _ in range(count):
        assert offset + 10 <= len(data)
        local, life, parent, domain, length = struct.unpack_from('<HIHBB', data, offset)
        offset += 10
        assert local != 65535 and local not in records and life and life not in lives
        assert domain < 6 and 0 < length <= 63 and offset + length < len(data)
        section = data[offset:offset + length].decode('ascii')
        assert all(c.isascii() and (c.isalnum() or c in '_.-') for c in section)
        offset += length
        online = data[offset]
        assert online in (0, 1)
        offset += 1
        records[local] = (life, parent, domain, section, online)
        lives.add(life)
    assert offset == len(data)
    children, roots = defaultdict(list), deque()
    for local, (_, parent, domain, _, _) in records.items():
        if parent == 65535:
            assert domain != 1
            roots.append(local)
        else:
            assert parent in records and parent != local and domain != 0
            owner = records[parent][2]
            assert domain != 1 or owner in (0, 1)
            assert domain not in (2, 3, 4) or owner in (2, 3, 4)
            assert domain != 5 or owner == 5
            children[parent].append(local)
    visited = 0
    while roots:
        visited += 1
        roots.extend(children[roots.popleft()])
    assert visited == count, 'cycle in snapshot identities'
    domains = Counter(row[2] for row in records.values())
    assert domains[0] == 1, 'expected exactly one serialized actor'
    print(f'PASS identity table records={count} unique={len(lives)} domains={dict(sorted(domains.items()))}', flush=True)
    selected = {key for key, row in records.items() if row[2] in (2, 3, 4) and row[4]}
    for key in selected:
        parent = records[key][1]
        assert parent == 65535 or parent in selected, 'online child has no online common parent'
    print(f'PASS host online materialization candidates={len(selected)}', flush=True)
    return records
