#!/usr/bin/env python3
"""Exercise supply recipe and variant selection with production functions."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/crafting_new.c').read_text()
a=s.index('static bool supply_recipe_eligible(')
b=s.index('int generate_contract_quantity(',a)
production=s[a:b]
prelude='''
#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "crafting_new.h"
#include "crafting_recipes.h"
#include <assert.h>
struct craft_recipe_data crafting_recipes[NUM_CRAFTING_RECIPES];
static int dice_calls, selected_type = ITEM_WEAPON, roll = 1;
int craft_recipe_by_type(int type) { (void)type; return selected_type; }
int dice(int num, int size) { assert(num == 1 && size > 0); dice_calls++; return roll > size ? size : roll; }
bool is_legacy_composite_bow(int type) { return type == 999; }
'''
main='''
int main(void) {
  int i, seed;
  /* Recipe 38 is an unallocated slot: this previously looped forever. */
  assert(!supply_recipe_eligible(38));
  assert(select_random_craft_variant(38) == -1 && dice_calls == 0);
  assert(select_stable_craft_variant(38, -1) == -1);
  assert(select_random_craft_recipe() == CRAFT_RECIPE_NONE);
  assert(select_stable_craft_recipe(38) == CRAFT_RECIPE_NONE);
  assert(select_random_craft_variant(-1) == -1);
  assert(select_random_craft_variant(NUM_CRAFTING_RECIPES) == -1);
  crafting_recipes[3].object_type = ITEM_WEAPON;
  crafting_recipes[3].variant_skill[2] = 1;
  crafting_recipes[3].variant_skill[8] = 1;
  crafting_recipes[4].object_type = ITEM_INSTRUMENT;
  crafting_recipes[4].variant_skill[0] = 1;
  crafting_recipes[5].object_type = ITEM_WEAPON;
  crafting_recipes[5].practical_type = 999;
  crafting_recipes[5].variant_skill[0] = 1;
  assert(select_random_craft_recipe() == 3);
  roll = 1; assert(select_random_craft_variant(3) == 2);
  roll = 2; assert(select_random_craft_variant(3) == 8);
  assert(select_random_craft_variant(4) == -1);
  assert(select_random_craft_variant(5) == -1);
  selected_type = ITEM_INSTRUMENT; assert(select_random_craft_recipe() == 3);
  selected_type = ITEM_WEAPON;
  for(seed=-1000;seed<1000;seed++) {
    int r=select_stable_craft_recipe(seed);
    int v=select_stable_craft_variant(3,seed);
    assert(r==CRAFT_RECIPE_NONE || r==3);
    assert(v==2 || v==8);
    assert(select_stable_craft_variant(3,seed)==v);
  }
  for(i=1;i<NUM_CRAFTING_RECIPES;i++)
    if(i!=3) assert(!supply_recipe_eligible(i));
  return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='supply-selection-') as td:
 c=Path(td)/'test.c';exe=Path(td)/'test';c.write_text(prelude+production+main)
 subprocess.run(['cc','-std=gnu11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'src'),str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True,timeout=5)
print('Supply selection: missing recipe 38, empty categories, valid variants and stable seeds passed.')
