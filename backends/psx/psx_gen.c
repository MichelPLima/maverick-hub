/* Rotinas mudadas por um patch: ver psx_gen.h. */
#include "psx_gen.h"

#include "mods/patch.h"

int psx_gen_check(const Psx *p, const PsxGenCode *code, PsxBlockFn *table) {
  int changed = 0;
  for (int i = 0, end; i < code->count; i = end) {
    bool same = true;
    for (end = i; end < code->count; end++) {
      const PsxGenRange *r = &code->ranges[end];
      if (same && patch_crc32(p->ram + (r->start & (PSX_RAM_SIZE - 1)), r->words * 4u) != r->crc) same = false;
      if (!r->more) {
        end++;
        break;
      }
    }
    if (same) continue;
    changed++;
    for (int k = i; k < end; k++)
      memset(&table[(code->ranges[k].start & (PSX_RAM_SIZE - 1)) >> 2], 0, code->ranges[k].words * sizeof(*table));
  }
  return changed;
}
