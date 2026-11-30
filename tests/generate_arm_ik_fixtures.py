"""Frozen reachable oracle from the existing contact planner, not native ME poses.
Run manually when intentionally updating fixtures; tests never regenerate their oracle.
Y-up planner -> Z-up ME: (x, y, z) -> (x, z, y), metres for both.
"""
import csv
from pathlib import Path
import sys

repo = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(repo / "toolkit/me-original-arms"))
from contact_pose import Contact, Planner, Profile

to_me = lambda v: (v[0], v[2], v[1])
rows = []
for x in (-.15, 0., .15):
    for z in (-.4, -.25, -.1):
        for side in (-1, 1):
            shoulder = (x, 1.35, z)
            pole = (side, -.8, -.2)
            planner = Planner(Profile(.2457, .2580))
            assert planner.capture(Contact(1, 1, (0., 1.2, 0.), (0., 0., -1.),
                                           initial_top=True, permission=True))
            result = planner.tick(1, shoulder, pole, .01)
            assert result["active"], result
            rows.append((.2457, .2580, *to_me(shoulder), *to_me(result["wrist"]),
                         *to_me(pole), *to_me(result["elbow"])))
target = Path(__file__).parent / "data/arm_ik_contact.csv"
with target.open("w", newline="", encoding="utf-8") as stream:
    writer = csv.writer(stream)
    writer.writerow(("upper", "fore", "sx", "sy", "sz", "tx", "ty", "tz",
                     "px", "py", "pz", "ex", "ey", "ez"))
    writer.writerows(rows)
print(f"{len(rows)} frozen reachable fixtures -> {target}")
