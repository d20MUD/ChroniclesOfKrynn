#!/usr/bin/env python3
"""Exercise Oracle's supplemental help loading and creation configuration."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
db = (root / 'src/db.c').read_text()
start = db.index('static int oracle_extra_help(')
end = db.index('\nvoid index_boot(', start)
helper = db[start:end]
classes = (root / 'src/class.c').read_text()
registration = classes.split('classo(CLASS_ORACLE,', 1)[1].split(');', 1)[0]
assert '-1, N, N, M, 8, 0, 1, 4, Y,' in registration
creation = (root / 'src/interpreter.c').read_text()
assert 'perform_help(d, "class-oracle")' in creation
assert 'premade Oracle follows the Life mystery and Haunted curse' in creation
assert 'Oracle: Use STUDY' in creation
preamble = r'''
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#define FALSE 0
#define TRUE 1
#define MAX_STRING_LENGTH 49152
#define MAX_FILEPATH 1024
#define HLP_PREFIX "HELP_PATH/"
#define log(...) ((void)0)
static int loaded;
static int count_alias_records(FILE *f) {
  char line[1024];
  return fgets(line, sizeof(line), f) ? 1 : -1;
}
static void load_help(FILE *f, char *path) { (void)f; (void)path; loaded++; }
'''.replace('HELP_PATH', str(root / 'lib/text/help'))
main = r'''
int main(void) {
  FILE *idx = tmpfile(); assert(idx);
  fputs("oracle.hlp\noracle_battle.hlp\n$\n",idx); fflush(idx);
  rewind(idx); assert(fgetc(idx)=='o');
  long pos = ftell(idx);
  assert(oracle_extra_help(idx, false) == 15);
  assert(ftell(idx) == pos);
  assert(oracle_extra_help(idx, true) == 0 && loaded == 15);
  assert(ftell(idx) == pos);
  fclose(idx);
  return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='oracle-creation-') as td:
    source = Path(td) / 'test.c'
    exe = Path(td) / 'test'
    source.write_text(preamble + helper + main)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', str(source), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('Oracle is enabled; creation explains its premade choices and unindexed help loads once.')
