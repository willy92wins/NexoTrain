"""Apply the NexoTrain crate loot (crateLoot mode "depot") to a DayZ mission folder.

Reads the `crateLoot` entry of the server's NexoTrain config.json and, for mode "depot":
  - db/types.xml: every listed class gets usage NexoTrain only (exclusive to the train depot),
    and its nominal/min when the config gives them; classes not in types.xml are an error;
  - cfglimitsdefinition.xml: adds <usage name="NexoTrain"/> to <usageflags>;
  - mapgroupproto.xml: the NT_LootDepot group (20 floor points; categories of the listed classes);
  - mapgrouppos.xml: one NT_LootDepot group at crateLoot.depotPos (x y z; y = ground height).
Modes "list" and "lbcore" need no mission change: the script says so and writes nothing.
Every file is backed up once as <name>.bak-nexotrain-crate before the first write. Re-running is
safe: earlier NT_LootDepot entries are replaced, not duplicated. Run with --dry-run first.
usage: python apply_crate_kit.py <mission folder> <config.json> [--dry-run]
"""
import json, re, shutil, sys
from pathlib import Path

mission, cfg_path = Path(sys.argv[1]), Path(sys.argv[2])
dry = "--dry-run" in sys.argv
cfg = json.load(open(cfg_path, encoding="utf-8"))
loot = cfg.get("crateLoot") or {}
mode = loot.get("mode", "depot")
if mode != "depot":
    print('crateLoot.mode is "%s": no mission change is needed. Nothing written.' % mode)
    sys.exit(0)
classes = loot.get("depot", {}).get("classes", [])
if not classes:
    sys.exit("crateLoot.depot.classes is empty")
pos = loot.get("depot", {}).get("pos") or cfg.get("depotPos", "")
parts = pos.split()
if len(parts) != 3:
    sys.exit('crateLoot.depot.pos must be "x y z" (y = ground height; the server logs DEPOT_CREATED pos=...)')
x, y, z = (float(v) for v in parts)
if y == 0.0:
    print("WARNING: depot y is 0. Use the height from the server log line DEPOT_CREATED pos=<x, y, z>.")

changes, writes = [], {}

def load(rel):
    if rel not in writes:
        writes[rel] = (mission / rel).read_text(encoding="utf-8")
    return writes[rel]

# types.xml
text = load("db/types.xml")
categories = []
for entry in classes:
    name = entry["class"]
    m = re.search(r'(<type name="%s">)(.*?)(</type>)' % re.escape(name), text, re.S)
    if not m:
        sys.exit("class %s is not in db/types.xml" % name)
    body = m.group(2)
    cat = re.search(r'<category name="([^"]+)"', body)
    if cat and cat.group(1) not in categories:
        categories.append(cat.group(1))
    body = re.sub(r'\s*<usage name="[^"]*"\s*/>', "", body)
    body = re.sub(r'\s*<value name="[^"]*"\s*/>', "", body)
    if "nominal" in entry:
        body = re.sub(r"<nominal>\d+</nominal>", "<nominal>%d</nominal>" % entry["nominal"], body)
    if "min" in entry:
        body = re.sub(r"<min>\d+</min>", "<min>%d</min>" % entry["min"], body)
    body = body.rstrip() + '\n        <usage name="NexoTrain"/>\n    '
    text = text[:m.start(2)] + body + text[m.end(2):]
    changes.append("types.xml: %s -> usage NexoTrain%s" % (name, (" nominal %s" % entry["nominal"]) if "nominal" in entry else ""))
writes["db/types.xml"] = text

# cfglimitsdefinition.xml
lim = load("cfglimitsdefinition.xml")
if '<usage name="NexoTrain"/>' not in lim:
    lim = lim.replace("    </usageflags>", '        <usage name="NexoTrain"/>\n    </usageflags>', 1)
    changes.append("cfglimitsdefinition.xml: usage NexoTrain added")
writes["cfglimitsdefinition.xml"] = lim

# mapgroupproto.xml
proto = load("mapgroupproto.xml")
proto = re.sub(r'[ \t]*<group name="NT_LootDepot".*?</group>\r?\n', "", proto, flags=re.S)
pts = "\n".join('\t\t\t\t<point pos="%.1f 0.0 %.1f" range="0.4" height="1.0" flags="32" />' % (px, pz)
                for pz in (-2.0, -1.0, 0.0, 1.0) for px in (-2.0, -1.0, 0.0, 1.0, 2.0))
cats = "".join('\t\t\t\t<category name="%s" />\n' % c for c in categories)
group = ('\t\t<group name="NT_LootDepot" lootmax="20">\n\t\t\t<usage name="NexoTrain" />\n'
         '\t\t\t<container name="lootFloor" lootmax="20">\n' + cats + pts + '\n\t\t\t</container>\n\t\t</group>\n')
proto = proto[:proto.rindex("</prototype>")] + group + "</prototype>\n"
writes["mapgroupproto.xml"] = proto
changes.append("mapgroupproto.xml: NT_LootDepot group, categories %s" % ",".join(categories))

# mapgrouppos.xml
gpos = load("mapgrouppos.xml")
gpos = re.sub(r'[ \t]*<group name="NT_LootDepot"[^>]*/>\r?\n', "", gpos)
line = '    <group name="NT_LootDepot" pos="%.6f %.6f %.6f" rpy="0.000000 0.000000 0.000000" a="0.000000" />\n' % (x, y, z)
gpos = gpos[:gpos.rindex("</map>")] + line + "</map>\n"
writes["mapgrouppos.xml"] = gpos
changes.append("mapgrouppos.xml: NT_LootDepot at %.1f %.1f %.1f" % (x, y, z))

for c in changes:
    print(c)
if dry:
    print("dry run, nothing written")
    sys.exit(0)
for rel, content in writes.items():
    p = mission / rel
    bak = p.with_name(p.name + ".bak-nexotrain-crate")
    if not bak.exists():
        shutil.copyfile(p, bak)
    p.write_text(content, encoding="utf-8", newline="\n")
print("written (backups *.bak-nexotrain-crate, kept from the first run)")
