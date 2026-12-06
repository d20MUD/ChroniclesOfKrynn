#!/usr/bin/env python3
"""Compare saved world files on the live and build instances."""
import argparse
import os
from pathlib import Path
import re
import sys

from zone_promote import KINDS, PromotionError, read_file

LABELS = {'wld': 'Rooms', 'mob': 'Mobs', 'obj': 'Objects', 'zon': 'Zone/resets',
          'trg': 'Triggers', 'shp': 'Shops', 'qst': 'Quests', 'hlq': 'Homeland quests'}


def compare(build, live, zone):
    differences = []
    exists = False
    for kind in KINDS:
        paths = [build / kind / f'{zone}.{kind}', live / kind / f'{zone}.{kind}']
        data = [read_file(path) for path in paths]
        exists |= any(item is not None for item in data)
        if (data[0][0] if data[0] is not None else None) == (data[1][0] if data[1] is not None else None):
            continue
        if data[0] is None:
            newer = 'live only'
        elif data[1] is None:
            newer = 'build only'
        else:
            times = [path.stat().st_mtime_ns for path in paths]
            newer = 'build newer' if times[0] > times[1] else 'live newer' if times[1] > times[0] else 'same modification time'
        differences.append((kind, newer))
    return exists, differences


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('zone', nargs='?', type=int)
    args = parser.parse_args()
    build = Path(os.environ.get('KRYNN_BUILD_WORLD', Path.home() / 'build/mud/lib/world'))
    live = Path(os.environ.get('KRYNN_LIVE_WORLD', Path.home() / 'live/mud/lib/world'))
    try:
        for root in (build, live):
            for kind in KINDS:
                if not (root / kind).is_dir():
                    raise PromotionError(f'World directory unavailable: {root / kind}')
        if args.zone is not None:
            if not 0 <= args.zone <= 2147483647:
                raise PromotionError('Invalid zone number.')
            exists, differences = compare(build, live, args.zone)
            if not exists:
                print(f'Zone {args.zone}: no saved files found on either port.')
            elif not differences:
                print(f'Zone {args.zone}: saved files match.')
            else:
                print(f'Zone {args.zone}: saved files differ:')
                for kind, newer in differences:
                    print(f'  {LABELS[kind]} ({kind}): {newer}')
        else:
            zones = set()
            for root in (build, live):
                for kind in KINDS:
                    for path in (root / kind).iterdir():
                        match = re.fullmatch(r'([0-9]+)\.' + kind, path.name)
                        if match and int(match.group(1)) <= 2147483647:
                            zones.add(int(match.group(1)))
            print('Zones with saved file differences:')
            count = 0
            for zone in sorted(zones):
                try:
                    _, differences = compare(build, live, zone)
                    if differences:
                        directions = {newer for _, newer in differences}
                        print(f"  Zone {zone}: differs ({', '.join(sorted(directions))})")
                        count += 1
                except (OSError, PromotionError) as error:
                    print(f'  Zone {zone}: comparison failed: {error}')
                    count += 1
            if not count:
                print('  None.')
            print(f'Checked {len(zones)} zones. Use zonediff <zone> for details.')
        return 0
    except (OSError, PromotionError) as error:
        print(f'Zone comparison failed: {error}')
        return 1


if __name__ == '__main__':
    sys.exit(main())
