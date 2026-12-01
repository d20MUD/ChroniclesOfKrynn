#!/usr/bin/env python3
"""Verify identified vampire summons retain bounded, nonincreasing lifetimes."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
source=(root/'src/players.c').read_text()
def function(signature):
    start=source.index(signature)
    return source[start:source.index('\n}',start)+2]
code=r'''
#include <assert.h>
#define MOB_CHILDREN_OF_THE_NIGHT_WOLVES 40119
#define MOB_CHILDREN_OF_THE_NIGHT_RATS 40120
#define MOB_CHILDREN_OF_THE_NIGHT_BATS 40121
#define MOB_CREATE_VAMPIRE_SPAWN 40122
#define PASSES_PER_SEC 10
''' + function('static int legacy_vampire_summon_limit(') + '\n' + function('static long legacy_vampire_summon_pulses(') + r'''
int main(void) {
 assert(legacy_vampire_summon_pulses(40119,0)==1800);
 assert(legacy_vampire_summon_pulses(40120,500)==500);
 assert(legacy_vampire_summon_pulses(40121,6000)==1800);
 assert(legacy_vampire_summon_pulses(40122,0)==6000);
 assert(legacy_vampire_summon_pulses(40122,300)==300);
 assert(legacy_vampire_summon_pulses(40123,9000)==9000);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    source_file=Path(directory)/'pets.c';binary=Path(directory)/'pets';source_file.write_text(code)
    subprocess.run(['cc','-std=gnu99','-Wall','-Wextra','-Werror',str(source_file),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS: vampire summon identity and lifetime caps')
