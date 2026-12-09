# Monster offense abilities

In medit, open **Monster Abilities**, then **Offense and Combat Attacks**.
Select an ability by number, enter a field and value, and save the mob when
leaving medit. A zero chance disables Attach or Bleed; zero dice disables
Blood Drain. The list's `delete <number>` command clears an ability's settings.

* **Attach** (2): Set `chance 0-100`. A successful melee hit can latch the mob
  onto its target. Both can act, but neither can flee or walk away until the
  hold is broken or released. The target can use `struggle` or `grapple` to
  escape or reverse the hold. Forced separation also ends the attachment. This applies to all the
  mob's melee attacks; selecting an individual attack is not yet supported.
* **Bleed** (3): Set `chance 0-100` and `dice 1-100` (the die size). A hit
  causes recurring physical bleed damage once every six seconds. Monster
  bleeds do not stack; the strongest average damage remains. Magical healing
  or a DC 15 Heal check through `treatinjury` stops it.
* **Blood Drain** (4): Set `dice 0-100` (the die size). While the mob holds
  a living, non-ooze, non-elemental target in a grapple or attachment, it
  deals 1 die of the configured size in Constitution damage each six-second round.
  Constitution damage heals naturally using the ability damage recovery rules.
  Constitution cannot fall below 1. A mob needs a way to grapple or Attach
  separately; Blood Drain does not itself initiate a grapple.
