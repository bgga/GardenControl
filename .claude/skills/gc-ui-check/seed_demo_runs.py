#!/usr/bin/env python3
"""Seeds 30 days of DEMO run history into the scratch server DB of demo_env.py (statistics screenshots only;
the README says the stats show demo data). Usage: seed_demo_runs.py <scratch-dir>/server/gcserver.sqlite"""
import random
import sqlite3
import sys
import time

db = sqlite3.connect(sys.argv[1] if len(sys.argv) > 1 else sys.exit(__doc__))
random.seed(7)
now, day, seq, rows = int(time.time()), 86400, 100000, 0
for d in range(1, 31):
    base = now - d * day
    if random.random() < 0.2:
        continue  # "rain" day
    weather = 0.6 + 0.8 * (d % 7) / 7
    for dev, hour, zones in (("gc-simdemo1", 5.5, 4), ("gc-simdemo2", 21, 3)):
        t = base - (base % day) + int(hour * 3600) - 3600
        for z in range(1, zones + 1):
            actual = int(600 * min(1.0, weather) * random.uniform(0.85, 1.0))
            seq += 1
            db.execute("INSERT INTO runs (device_id, epoch, stop_seq, zone_id, program_id, origin, started_utc, ended_utc,"
                       " planned_s, actual_s, reason) VALUES (?,?,?,?,?,?,?,?,?,?,?)",
                       (dev, 0, seq, z, 1, "program", t, t + actual, 600, actual, "completed"))
            t += actual + 5
            rows += 1
db.commit()
print("seeded", rows, "demo runs")
