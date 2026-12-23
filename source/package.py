"""Build and validate a Windows Max collective from the editable device."""
import hashlib
import json
import os
from pathlib import Path
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "dist"
SDK = Path(os.environ["TEMP"]) / "angel-sdk"
BE = struct.Struct(">I")
LE = struct.Struct("<I")


def chunk(key, data):
    return key + BE.pack(len(data) + 8) + data


def collective(files):
    # The outer device uses little endian sizes, the inner Max archive big endian.
    payload, directory = bytearray(), bytearray()
    for name, kind, content in files:
        filename = name.encode("utf-8") + bytes(1)
        filename += bytes(-len(filename) % 4)
        entry = chunk(b"type", kind) + chunk(b"fnam", filename)
        for key, number in [(b"sz32", len(content)), (b"of32", 16 + len(payload)),
                            (b"vers", 0), (b"flag", 17 if not payload else 0),
                            (b"mdat", 3850070400)]:
            entry += chunk(key, BE.pack(number))
        directory += chunk(b"dire", entry)
        payload += content
    return (b"mx@c" + struct.pack(">III", 16, 0, 16 + len(payload)) +
            payload + chunk(b"dlst", directory))


def chunks(data):
    pos = 0
    while pos < len(data):
        size = BE.unpack_from(data, pos + 4)[0]
        if size < 8 or pos + size > len(data):
            raise ValueError("Invalid archive chunk")
        yield data[pos:pos + 4], data[pos + 8:pos + size]
        pos += size


def verify(device, files):
    assert device[:12] == b"ampf\x04\x00\x00\x00iiii"
    assert device[12:28] == b"meta" + struct.pack("<II", 4, 7) + b"ptch"
    archive = device[32:]
    assert len(archive) == LE.unpack_from(device, 28)[0]
    assert archive[:4] == b"mx@c"
    start = BE.unpack_from(archive, 12)[0]
    [(kind, listing)] = list(chunks(archive[start:]))
    assert kind == b"dlst"
    entries = []
    for key, data in chunks(listing):
        assert key == b"dire"
        fields = dict(chunks(data))
        name = fields[b"fnam"].rstrip(bytes(1)).decode()
        offset = BE.unpack(fields[b"of32"])[0]
        size = BE.unpack(fields[b"sz32"])[0]
        assert 16 <= offset < offset + size <= start
        assert BE.unpack(fields[b"flag"])[0] == (0 if entries else 17)
        entries.append((name, fields[b"type"], archive[offset:offset+size]))
    assert entries == files
    print("Verified collective:", [name for name, _, _ in entries])


def main():
    OUT.mkdir(exist_ok=True)
    raw = (ROOT / "Angel.amxd").read_bytes()
    doc = json.loads(raw[32:].rstrip(bytes(1)))
    patch = doc["patcher"]
    contents = patch["project"]["contents"]
    dependencies = []
    for item in patch.pop("dependency_cache"):
        name, kind = item["name"], item["type"].encode()
        assert name == Path(name).name
        body = (ROOT / name).read_bytes()
        if kind == b"mx64":
            pe = LE.unpack_from(body, 60)[0]
            assert body[:2] == b"MZ" and body[pe:pe+6] == b"PE\0\0d\x86"
            category, role = "externals", "object"
        elif kind == b"TEXT":
            category, role = "code", "javascript"
        else:
            raise ValueError(name)
        contents.setdefault(category, {})[name] = {"kind": role, "local": 1}
        dependencies.append((name, kind, body))
    assert len(dependencies) == 4
    patch["dependency_cache"] = [{"name": n, "type": t.decode(), "implicit": 1}
                                 for n, t, _ in dependencies]
    main_patch = json.dumps(doc, ensure_ascii=False, indent=2).encode() + b"\n\0"
    files = [("Angel.amxd", b"JSON", main_patch)] + dependencies
    files.append(("Angel-Notices.txt", b"TEXT", (ROOT / "NOTICE.md").read_bytes()
                  + b"\n" + (SDK / "LICENSE.md").read_bytes()))
    bundle = collective(files)
    device = raw[:20] + LE.pack(7) + b"ptch" + LE.pack(len(bundle)) + bundle
    verify(device, files)
    (OUT / "Angel.amxd").write_bytes(device)
    fallback = OUT / "Angel-Windows-x64.zip"
    with zipfile.ZipFile(fallback, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("Angel/Angel.amxd", raw)
        for name, _, data in files[1:]:
            z.writestr("Angel/" + name, data)
        z.write(ROOT / "README.md", "Angel/README.md")
        launcher = (ROOT / "source" / "Install Modern.cmd").read_text(encoding="ascii")
        z.writestr("Angel/Install Modern.cmd", launcher.replace("\n","\r\n"))
        z.write(ROOT / "source" / "setup.ps1", "Angel/Modern/setup.ps1")
        for script in ("modern.py", "install-modern.py"):
            compile((ROOT / "source" / script).read_bytes(), script, "exec")
            z.write(ROOT / "source" / script, "Angel/Modern/" + script)
    with zipfile.ZipFile(fallback) as z:
        assert z.testzip() is None
        assert b"Modern\\setup.ps1" in z.read("Angel/Install Modern.cmd")
        assert b"install-modern.py" in z.read("Angel/Modern/setup.ps1")
    with (OUT / "SHA256SUMS.txt").open("w", encoding="ascii", newline="\n") as f:
        for path in [OUT / "Angel.amxd", fallback]:
            print(hashlib.sha256(path.read_bytes()).hexdigest(), path.name, sep="  ", file=f)


if __name__ == "__main__":
    main()
