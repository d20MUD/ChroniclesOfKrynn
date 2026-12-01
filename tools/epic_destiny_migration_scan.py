#!/usr/bin/env python3
"""Read-only inventory of indexed legacy undead player files.

This is an inventory, not a conversion or proof that a character is safe to
convert. Run against a consistent offline snapshot; SQL, online characters,
feat ownership and cooldowns require separate reconciliation.
"""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

RACES = {45: 'Lich', 46: 'Vampire'}
NAME = re.compile(r'^[A-Za-z]+$')


def player_path(root, name):
    first = name[0].lower()
    directory = ('A-E' if first <= 'e' else 'F-J' if first <= 'j' else
                 'K-O' if first <= 'o' else 'P-T' if first <= 't' else 'U-Z')
    return root / directory / (name.lower() + '.plr')


def scan(root, campaign):
    records, errors, seen_ids, seen_names = [], [], set(), set()
    lines = (root / 'index').read_text(encoding='utf-8').splitlines()
    for number, line in enumerate(lines, 1):
        if not line.strip() or line.startswith('~'):
            continue
        fields = line.split()
        if len(fields) < 5 or not fields[0].isdigit() or not NAME.fullmatch(fields[1]):
            errors.append({'line': number, 'error': 'invalid index entry'})
            continue
        player_id, name = int(fields[0]), fields[1]
        if player_id <= 0 or player_id in seen_ids or name.lower() in seen_names:
            errors.append({'line': number, 'name': name, 'error': 'invalid or duplicate identity'})
            continue
        seen_ids.add(player_id)
        seen_names.add(name.lower())
        path = player_path(root, name)
        try:
            raw = path.read_bytes()
            text = raw.decode('utf-8')
        except (OSError, UnicodeError) as exc:
            errors.append({'name': name, 'error': type(exc).__name__})
            continue
        tags = {}
        for match in re.finditer(r'^(Name|Race|Levl|Id  |Dcor|Dmig):[ \t]*(.*)$', text, re.M):
            tags.setdefault(match.group(1), []).append(match.group(2).strip())
        try:
            for tag in ('Name', 'Id  '):
                if len(tags.get(tag, [])) != 1:
                    raise ValueError('missing or duplicate ' + tag.strip())
            # The native pfile writer omits zero-valued defaults.
            for tag in ('Race', 'Levl'):
                if len(tags.get(tag, [])) > 1:
                    raise ValueError('duplicate ' + tag)
            race = int(tags.get('Race', ['0'])[0])
            level = int(tags.get('Levl', ['0'])[0])
            saved_id = int(tags['Id  '][0])
            if saved_id != player_id or tags['Name'][0].lower() != name.lower():
                raise ValueError('index and player-file identity disagree')
        except ValueError as exc:
            errors.append({'name': name, 'error': str(exc)})
            continue
        if race not in RACES:
            continue
        warnings = ['feat and racial grant ownership must be reconciled',
                    'legacy cooldowns, forms, equipment and followers require review',
                    'authoritative SQL state and online status not inspected']
        if len(tags.get('Dcor', [])) > 1 or len(tags.get('Dmig', [])) > 1:
            warnings.append('duplicate destiny metadata')
        elif tags.get('Dcor'):
            values = tags['Dcor'][0].split()
            if len(values) != 6 or any(not re.fullmatch(r'-?\d+', value) for value in values):
                warnings.append('malformed destiny metadata')
            elif any(int(value) != 0 for value in values):
                warnings.append('existing destiny progress conflicts; inspect SQL and pfile')
        if tags.get('Dmig') and tags['Dmig'][0] != '0 0 0 0 0':
            warnings.append('existing migration metadata requires reconciliation')
        records.append({'name': name, 'player_id': player_id, 'level': level,
                        'legacy_race': RACES[race], 'proposed_race': 'Dragonlance human' if campaign == 'dragonlance' else 'human',
                        'proposed_destiny': RACES[race], 'proposed_destiny_xp': 42000,
                        'legacy_below_30': level < 30, 'pfile_sha256': hashlib.sha256(raw).hexdigest(),
                        'status': 'review_required', 'warnings': warnings})
    return {'mode': 'read-only inventory', 'campaign': campaign,
            'source': str(root.resolve()), 'characters': records, 'errors': errors,
            'limitations': ['Use an offline snapshot; no locking or database inspection is performed.',
                            'This report does not authorize or implement conversion.']}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('plrfiles', type=Path, help='snapshot player-file directory containing index')
    parser.add_argument('--campaign', required=True, choices=('dragonlance', 'other'))
    args = parser.parse_args()
    try:
        report = scan(args.plrfiles, args.campaign)
    except (OSError, UnicodeError) as exc:
        print(f'Cannot read player index: {exc}', file=sys.stderr)
        return 1
    print(json.dumps(report, indent=2))
    return 1 if report['errors'] else 0


if __name__ == '__main__':
    sys.exit(main())
