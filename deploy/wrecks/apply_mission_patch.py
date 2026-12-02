"""Apply the NexoTrain route patch to a DayZ mission folder (StaticTrain event + mapgrouppos exclusion).

- cfgeventspawns.xml: comments out the StaticTrain <pos> entries listed in cfgeventspawns.diff.txt.
- mapgrouppos.xml: removes the <group> entries of the train buildings hidden on the route.
Both files are backed up next to the original as <name>.bak-nexotrain before writing; run with --dry-run first.
usage: python apply_mission_patch.py <mission folder> [--dry-run]
"""
import json, re, shutil, sys
from pathlib import Path

mission = Path(sys.argv[1])
dry = "--dry-run" in sys.argv
here = Path(__file__).resolve().parent
diff = (here / "cfgeventspawns.diff.txt").read_text(encoding="utf-8")
targets = [l[1:].strip() for l in diff.splitlines() if l.startswith("-    \t<pos") or l.startswith("-\t<pos") or (l.startswith("-") and "<pos " in l and "StaticTrain" not in l)]
targets = [t for t in targets if t.startswith("<pos")]
ev = mission / "cfgeventspawns.xml"
text = ev.read_text(encoding="utf-8")
done = 0
for t in targets:
    if t in text and ("<!-- " + t + " -->") not in text:
        text = text.replace(t, "<!-- " + t + " -->", 1)
        done += 1
print("cfgeventspawns.xml: StaticTrain positions commented:", done, "of", len(targets))
if not dry:
    shutil.copyfile(ev, ev.with_suffix(".xml.bak-nexotrain"))
    ev.write_text(text, encoding="utf-8", newline="\n")
mg = mission / "mapgrouppos.xml"
mtext = mg.read_text(encoding="utf-8")
removed = 0
for g in json.load(open(here / "red_completa_mapgrouppos_exclude.json", encoding="utf-8"))["groups"]:
    x, y, z = g["pos"]
    pat = re.compile(r'[ \t]*<group name="%s" pos="%s [-\d.]+ %s"[^>]*/>\r?\n' % (re.escape(g["name"]), re.escape("%.6f" % x), re.escape("%.6f" % z)))
    mtext, n = pat.subn("", mtext, count=1)
    removed += n
print("mapgrouppos.xml: train building groups removed:", removed)
if not dry:
    shutil.copyfile(mg, mg.with_suffix(".xml.bak-nexotrain"))
    mg.write_text(mtext, encoding="utf-8", newline="\n")
print("dry run, nothing written" if dry else "written (backups *.bak-nexotrain)")
