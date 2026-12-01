#!/usr/bin/env python3
"""Exercise the production help-file validator with valid and truncated files."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]

def function(path, signature):
    source = (root / path).read_text()
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]

code = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <assert.h>
#define READ_SIZE 512
#define LOWER(c) (tolower((unsigned char)(c)))
static void skip_spaces(char **s) { while (isspace((unsigned char)**s)) ++*s; }
'''
code += '\n' + function('src/interpreter.c', 'char *one_word(char *argument, char *first_arg)')
code += '\n' + function('src/db.c', 'static int get_one_line(FILE *fl, char *buf)\n{')
code += '\n' + function('src/db.c', 'static int count_alias_records(FILE *fl)\n{')
code += r'''
static int count(const char *text) {
  FILE *f = tmpfile(); int result;
  assert(f); fputs(text, f); rewind(f);
  result = count_alias_records(f); fclose(f); return result;
}
int main(void) {
  assert(count("ONE TWO\ntext\n#0\nTHREE\ntext\n#0\n$\n") == 3);
  assert(count("ONE\ntext\n#0\n$") == 1);
  assert(count("ONE\ntext\n") == -1);
  assert(count("ONE\ntext\n#0\n") == -1);
  assert(count("") == -1);
  return 0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / 'help_reload.c'
    binary = Path(directory) / 'help_reload'
    source.write_text(code)
    subprocess.run(['gcc', '-std=gnu99', '-Wall', '-Wextra', '-Werror', str(source), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('Help reload validation passed')
