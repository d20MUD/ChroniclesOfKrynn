#!/usr/bin/env python3
"""Check autosplit uses only gold actually collected from a corpse."""
from pathlib import Path
import subprocess,tempfile
source=(Path(__file__).resolve().parents[1]/'src/fight.c').read_text()
a=source.index('static void autosplit_corpse_coins(')
b=source.index('\n}',a)+2
code=r'''
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MEDIUM_STRING 1024
#define MIN(a,b) ((a)<(b)?(a):(b))
struct char_data { long long gold; };
#define GET_GOLD(ch) ((ch)->gold)
static long long loot; static int splits; static char split_amount[1024];
void do_get(struct char_data *ch,const char *arg,int cmd,int subcmd) { assert(!strcmp(arg,"all.coin corpse")); ch->gold+=loot; }
void do_split(struct char_data *ch,const char *arg,int cmd,int subcmd) { ++splits; snprintf(split_amount,sizeof(split_amount),"%s",arg); }
'''+source[a:b]+r'''
int main(void) {
 struct char_data ch={500};
 loot=0;autosplit_corpse_coins(&ch);assert(!splits && ch.gold==500);
 loot=37;autosplit_corpse_coins(&ch);assert(splits==1 && !strcmp(split_amount,"37") && ch.gold==537);
 loot=5;autosplit_corpse_coins(&ch);assert(splits==2 && !strcmp(split_amount,"5"));
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='autosplit-test-') as d:
 p=Path(d);(p/'test.c').write_text(code)
 subprocess.run(['cc','-std=gnu99','-Wall','-Wextra','-Wno-unused-parameter',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
print('PASS: empty loot skips split; collected gold alone is split')
