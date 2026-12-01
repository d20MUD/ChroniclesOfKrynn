#define _GNU_SOURCE
#include "epic_destiny_persistence.h"
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool fail(char *error, size_t size, const char *message)
{
  if (error && size) snprintf(error,size,"%s",message);
  return false;
}
static uint32_t hash_bytes(const char *data, size_t size)
{
  uint32_t hash = UINT32_C(2166136261);
  size_t i;
  for (i = 0; i < size; ++i) { hash ^= (unsigned char)data[i]; hash *= UINT32_C(16777619); }
  return hash;
}
static bool put(char *data, size_t capacity, size_t *used, const char *format, ...)
{
  int written;
  va_list args;
  if (*used >= capacity) return false;
  va_start(args,format);
  written = vsnprintf(data + *used,capacity - *used,format,args);
  va_end(args);
  if (written < 0 || (size_t)written >= capacity - *used) return false;
  *used += (size_t)written;
  return true;
}
bool epic_destiny_encode(const struct epic_destiny_state *s, char *data,
    size_t capacity, size_t *length)
{
  int i;
  size_t n = 0;
  uint32_t checksum;
  if (!data || !length || !epic_destiny_valid(s,NULL,0)) return false;
  if (!put(data,capacity,&n,"Dest: %d\nDcor: %d %" PRId64 " %" PRId64 " %" PRId64 " %d %d\n",
      s->schema,s->destiny,s->xp,s->enrolled_at,s->award_sequence,s->deity,s->divine_energy) ||
      !put(data,capacity,&n,"Dmig: %d %d %" PRId64 " %d %" PRId64 "\n",
      s->migration_version,s->migration_race,s->migration_credit,(int)s->legacy_below_30,s->feeding) ||
      !put(data,capacity,&n,"Dday: %" PRId64 " %d",s->day,s->daily_total)) return false;
  for (i = 1; i <= EPIC_DESTINY_CATEGORY_COUNT; ++i)
    if (!put(data,capacity,&n," %d",s->daily[i])) return false;
  if (!put(data,capacity,&n,"\nDpet: %s\n",*s->companion_id ? s->companion_id : "-")) return false;
  for (i = 1; i <= EPIC_DESTINY_LEVELS; ++i)
    if (!put(data,capacity,&n,"Dlev: %d %d %d %" PRId64 "\n",i,
        s->choices[i].branch,s->choices[i].detail,s->ready[i])) return false;
  /* Optional canonical extension: records without history retain their exact
   * old bytes/hash, so existing SQL receipts and pfiles remain valid. */
  for (i=1; i<EPIC_DESTINY_PATRON_COUNT; ++i)
    if (s->patron_energy[i] && !put(data,capacity,&n,"Dbnd: %d %d\n",i,(int)s->patron_energy[i])) return false;
  checksum = hash_bytes(data,n);
  if (!put(data,capacity,&n,"Dend: %" PRIu32 "\n",checksum)) return false;
  *length = n;
  return true;
}
uint32_t epic_destiny_state_hash(const struct epic_destiny_state *s)
{
  char data[EPIC_DESTINY_RECORD_SIZE];
  size_t n;
  if (!epic_destiny_encode(s,data,sizeof(data),&n)) return 0;
  return hash_bytes(data,n);
}
bool epic_destiny_write(FILE *stream, const struct epic_destiny_state *s)
{
  char data[EPIC_DESTINY_RECORD_SIZE];
  size_t n;
  return stream && epic_destiny_encode(s,data,sizeof(data),&n) && fwrite(data,1,n,stream) == n;
}
/* strtoimax detects overflow, unlike sscanf's integer conversions. */
static bool numbers(const char *line, const char *prefix, int64_t *out, int count)
{
  char *end;
  int i;
  intmax_t value;
  size_t n = strlen(prefix);
  if (strncmp(line,prefix,n)) return false;
  line += n;
  for (i = 0; i < count; ++i) {
    while (*line == ' ' || *line == '\t') ++line;
    if (!*line || *line == '\n' || *line == '\r') return false;
    errno = 0;
    value = strtoimax(line,&end,10);
    if (end == line || errno == ERANGE || value < INT64_MIN || value > INT64_MAX)
      return false;
    if (*end && *end != ' ' && *end != '\t' && *end != '\n' && *end != '\r') return false;
    out[i] = (int64_t)value;
    line = end;
  }
  while (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n') ++line;
  return *line == '\0';
}
static bool small(int64_t value) { return value >= INT_MIN && value <= INT_MAX; }
static bool read_line(FILE *stream, char *line, size_t size)
{
  char *end, *p;
  if (!fgets(line,(int)size,stream) || !(end = strchr(line,'\n')) || end[1]) return false;
  for (p = line; p < end; ++p)
    if (*p == '\r' && p != end - 1) return false;
  return true;
}
bool epic_destiny_read(FILE *stream, const char *header, struct epic_destiny_state *out,
    char *error, size_t size)
{
  struct epic_destiny_state s;
  char line[512], canonical[EPIC_DESTINY_RECORD_SIZE];
  int64_t v[EPIC_DESTINY_CATEGORY_COUNT + 2];
  size_t n;
  uint32_t checksum;
  int i;
  if (!stream || !header || !out || !numbers(header,"",v,1) || v[0] != EPIC_DESTINY_SCHEMA)
    return fail(error,size,"missing or unsupported destiny schema");
  epic_destiny_init(&s);
  if (!read_line(stream,line,sizeof(line)) || !numbers(line,"Dcor:",v,6) ||
      !small(v[0]) || !small(v[4]) || !small(v[5]))
    return fail(error,size,"malformed destiny core");
  s.destiny = (int)v[0]; s.xp = v[1]; s.enrolled_at = v[2]; s.award_sequence = v[3];
  s.deity = (int)v[4]; s.divine_energy = (int)v[5];
  if (!read_line(stream,line,sizeof(line)) || !numbers(line,"Dmig:",v,5) ||
      !small(v[0]) || !small(v[1]) || (v[3] != 0 && v[3] != 1))
    return fail(error,size,"malformed destiny migration");
  s.migration_version = (int)v[0]; s.migration_race = (int)v[1];
  s.migration_credit = v[2]; s.legacy_below_30 = v[3] != 0; s.feeding = v[4];
  if (!read_line(stream,line,sizeof(line)) ||
      !numbers(line,"Dday:",v,EPIC_DESTINY_CATEGORY_COUNT + 2))
    return fail(error,size,"malformed destiny daily ledger");
  s.day = v[0];
  for (i = 1; i < EPIC_DESTINY_CATEGORY_COUNT + 2; ++i)
    if (!small(v[i])) return fail(error,size,"overflowing destiny daily ledger");
  s.daily_total = (int)v[1];
  for (i = 1; i <= EPIC_DESTINY_CATEGORY_COUNT; ++i) s.daily[i] = (int)v[i + 1];
  if (!read_line(stream,line,sizeof(line)) || strncmp(line,"Dpet: ",6))
    return fail(error,size,"malformed destiny companion");
  n = strcspn(line + 6,"\r\n");
  if (n >= sizeof(s.companion_id)) return fail(error,size,"overflowing destiny companion");
  if (strcmp(line,"Dpet: -\n") && strcmp(line,"Dpet: -\r\n")) {
    memcpy(s.companion_id,line + 6,n); s.companion_id[n] = '\0';
  }
  for (i = 1; i <= EPIC_DESTINY_LEVELS; ++i) {
    if (!read_line(stream,line,sizeof(line)) || !numbers(line,"Dlev:",v,4) ||
        v[0] != i || !small(v[1]) || !small(v[2]))
      return fail(error,size,"missing, duplicate or malformed destiny milestone record");
    s.choices[i].branch = (int)v[1]; s.choices[i].detail = (int)v[2]; s.ready[i] = v[3];
  }
  if (!read_line(stream,line,sizeof(line))) return fail(error,size,"missing destiny record terminator");
  { int previous=0;
    while (!strncmp(line,"Dbnd:",5)) {
      if (!numbers(line,"Dbnd:",v,2) || v[0]<=previous || v[0]>=EPIC_DESTINY_PATRON_COUNT || v[1]<1 || v[1]>2)
        return fail(error,size,"malformed permanent patron energy");
      previous=(int)v[0]; s.patron_energy[previous]=(unsigned char)v[1];
      if (!read_line(stream,line,sizeof(line))) return fail(error,size,"missing destiny record terminator");
    }
  }
  if (!numbers(line,"Dend:",v,1) ||
      v[0] < 0 || (uint64_t)v[0] > UINT32_MAX)
    return fail(error,size,"missing destiny record terminator");
  if (!epic_destiny_valid(&s,error,size)) return false;
  if (!epic_destiny_encode(&s,canonical,sizeof(canonical),&n)) return false;
  checksum = hash_bytes(canonical,(size_t)(strstr(canonical,"Dend:") - canonical));
  if (checksum != (uint32_t)v[0]) return fail(error,size,"destiny record checksum mismatch");
  *out = s;
  if (error && size) *error = '\0';
  return true;
}

bool epic_destiny_write_progress(FILE *f,const struct epic_destiny_state *s)
{
  struct epic_destiny_state progress;
  if (!epic_destiny_valid(s,NULL,0)) return false;
  progress=*s;
  memset(progress.ready,0,sizeof(progress.ready));
  memset(progress.daily,0,sizeof(progress.daily));
  progress.day=-1; progress.daily_total=0; progress.feeding=0;
  return epic_destiny_write(f,&progress);
}
