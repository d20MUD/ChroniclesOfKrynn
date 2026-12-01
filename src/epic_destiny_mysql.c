#define _GNU_SOURCE
#include "epic_destiny_mysql.h"
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include <errno.h>

static bool sql(MYSQL *db, const char *query) { return db && mysql_query(db,query) == 0; }
static bool schema_ready(MYSQL *db)
{
  MYSQL_RES *result; MYSQL_ROW row; bool ok=false;
  if (!sql(db,"SELECT COUNT(*) FROM information_schema.tables WHERE table_schema=DATABASE() AND table_name IN ('epic_destiny_players','epic_destiny_receipts','epic_destiny_deaths','epic_destiny_starts','epic_destiny_respecs') AND engine='InnoDB'") ||
      !(result=mysql_store_result(db))) return false;
  row=mysql_fetch_row(result); if (row && row[0] && !strcmp(row[0],"5")) ok=true;
  mysql_free_result(result); return ok;
}
static bool receipt_valid(const char *s)
{
  size_t i,n;
  if (!s || !(n = strlen(s)) || n >= EPIC_DESTINY_RECEIPT_SIZE) return false;
  for (i = 0; i < n; ++i)
    if (!((s[i]>='a'&&s[i]<='z') || (s[i]>='A'&&s[i]<='Z') ||
        (s[i]>='0'&&s[i]<='9') || s[i]==':' || s[i]=='-' || s[i]=='_' || s[i]=='.')) return false;
  return true;
}
/* Bounded canonical codecs are reused as SQL column encodings, in memory only. */
static bool encode(const struct epic_destiny_state *s,const struct epic_destiny_earnings *e,
    char state[EPIC_DESTINY_RECORD_SIZE],char **earnings)
{
  FILE *f; size_t used = 0, state_used = 0;
  if (!epic_destiny_encode(s,state,EPIC_DESTINY_RECORD_SIZE,&state_used) || !epic_destiny_earnings_valid(e)) return false;
  *earnings = NULL;
  f = open_memstream(earnings,&used); if (!f) return false;
  if (!epic_destiny_earnings_write(f,e)) { fclose(f); free(*earnings); *earnings=NULL; return false; }
  if (fclose(f)) { free(*earnings); *earnings=NULL; return false; }
  return true;
}
static bool decode(const char *state,const char *earnings,struct epic_destiny_state *s,
    struct epic_destiny_earnings *e)
{
  FILE *f; char line[128], error[160]; bool ok;
  if (!state || !earnings || strlen(state)>=EPIC_DESTINY_RECORD_SIZE || strlen(earnings)>=16384) return false;
  f=fmemopen((void *)state,strlen(state),"r"); if (!f) return false;
  ok=fgets(line,sizeof(line),f) && !strncmp(line,"Dest: ",6) && epic_destiny_read(f,line+6,s,error,sizeof(error)) && fgetc(f)==EOF;
  fclose(f); if (!ok) return false;
  f=fmemopen((void *)earnings,strlen(earnings),"r"); if (!f) return false;
  ok=fgets(line,sizeof(line),f) && !strncmp(line,"Earn: ",6) && epic_destiny_earnings_read(f,line+6,e) && fgetc(f)==EOF;
  fclose(f); return ok;
}
/* 0 missing, 1 valid, -1 unavailable/corrupt. */
static int load(MYSQL *db,int64_t id,struct epic_destiny_state *s,
    struct epic_destiny_earnings *e,uint64_t *revision,bool lock)
{
  char query[256],*end; MYSQL_RES *r; MYSQL_ROW row; int result=-1;
  snprintf(query,sizeof(query),"SELECT schema_version,revision,state,earnings FROM epic_destiny_players WHERE player_id=%" PRId64 "%s",id,lock?" FOR UPDATE":"");
  if (!sql(db,query) || !(r=mysql_store_result(db))) return -1;
  row=mysql_fetch_row(r);
  if (!row) result=0;
  else if (row[0] && !strcmp(row[0],"1") && row[1] && row[2] && row[3]) {
    uintmax_t n; errno=0; n=strtoumax(row[1],&end,10);
    if (!errno && !*end && n>0 && n<UINT64_MAX && decode(row[2],row[3],s,e)) { *revision=(uint64_t)n; result=1; }
  }
  mysql_free_result(r); return result;
}
bool epic_destiny_mysql_load(MYSQL *db,int64_t id,struct epic_destiny_state *s,
    struct epic_destiny_earnings *e,uint64_t *revision)
{
  struct epic_destiny_state state; struct epic_destiny_earnings earnings;
  uint64_t rev=0; int result;
  if (!db || id<=0 || !s || !e || !revision || !schema_ready(db)) return false;
  result=load(db,id,&state,&earnings,&rev,false);
  if (result<0) return false;
  if (!result) { epic_destiny_init(&state); memset(&earnings,0,sizeof(earnings)); }
  *s=state; *e=earnings; *revision=rev; return true;
}
static void hex(const char *data,char *out)
{
  static const char digits[]="0123456789abcdef";
  while (*data) { unsigned char c=(unsigned char)*data++; *out++=digits[c>>4]; *out++=digits[c&15]; }
  *out=0;
}
static bool write_row(MYSQL *db,int64_t id,const struct epic_destiny_state *s,
    const struct epic_destiny_earnings *e,uint64_t revision)
{
  char state[EPIC_DESTINY_RECORD_SIZE],*earnings=NULL,*a=NULL,*b=NULL,*query=NULL;
  size_t size; bool ok=false;
  if (revision==UINT64_MAX || !encode(s,e,state,&earnings)) return false;
  a=malloc(2*strlen(state)+1); b=malloc(2*strlen(earnings)+1);
  if (!a || !b) goto done;
  hex(state,a); hex(earnings,b);
  size=strlen(a)+strlen(b)+512; query=malloc(size); if (!query) goto done;
  if (!revision)
    snprintf(query,size,"INSERT INTO epic_destiny_players(player_id,schema_version,revision,state,earnings) VALUES(%" PRId64 ",1,1,_ascii X'%s',_ascii X'%s')",id,a,b);
  else snprintf(query,size,"UPDATE epic_destiny_players SET revision=revision+1,state=_ascii X'%s',earnings=_ascii X'%s' WHERE player_id=%" PRId64 " AND revision=%" PRIu64 " AND schema_version=1",a,b,id,revision);
  ok=sql(db,query) && mysql_affected_rows(db)==1;
done:
  free(a); free(b); free(query); free(earnings); return ok;
}
bool epic_destiny_mysql_checkpoint(MYSQL *db,int64_t id,const struct epic_destiny_state *s,
    const struct epic_destiny_earnings *e,uint64_t *revision)
{
  if (!db || id<=0 || !revision || !schema_ready(db) || !write_row(db,id,s,e,*revision)) return false;
  ++*revision; return true;
}
bool epic_destiny_mysql_seen(MYSQL *db,int64_t id,const char *receipt,bool *found)
{
  char query[256]; MYSQL_RES *r;
  if (!db || id<=0 || !found || !receipt_valid(receipt)) return false;
  snprintf(query,sizeof(query),"SELECT 1 FROM epic_destiny_receipts WHERE player_id=%" PRId64 " AND receipt='%s'",id,receipt);
  if (!sql(db,query) || !(r=mysql_store_result(db))) return false;
  *found=mysql_num_rows(r)!=0; mysql_free_result(r); return true;
}
bool epic_destiny_mysql_archmage_slot_pending(MYSQL *db,int64_t id,int64_t ack,
    bool *found,int64_t *sequence,int *casting_class)
{
  char query[256],*end;MYSQL_RES *result;MYSQL_ROW row;intmax_t seq;long cls;
  if(!db || id<=0 || ack<0 || !found || !sequence || !casting_class) return false;
  snprintf(query,sizeof(query),"SELECT award_sequence,casting_class FROM epic_destiny_archmage_slots WHERE player_id=%" PRId64 " AND award_sequence>%" PRId64 " ORDER BY award_sequence LIMIT 1",id,ack);
  if(!sql(db,query) || !(result=mysql_store_result(db))) return false;
  row=mysql_fetch_row(result);*found=false;
  if(row) {
    if(!row[0] || !row[1]) { mysql_free_result(result);return false; }
    errno=0;seq=strtoimax(row[0],&end,10);
    if(errno || *end || seq<=ack || seq>INT64_MAX) { mysql_free_result(result);return false; }
    errno=0;cls=strtol(row[1],&end,10);
    if(errno || *end || cls<0 || cls>=38) { mysql_free_result(result);return false; }
    *found=true;*sequence=(int64_t)seq;*casting_class=(int)cls;
  }
  mysql_free_result(result);return true;
}
static enum epic_destiny_store_result commit(MYSQL *db,int64_t id,
    struct epic_destiny_state *current,const struct epic_destiny_state *prepared,
    struct epic_destiny_earnings *earnings,uint64_t *revision,const char *receipt,const char *purchases)
{
  struct epic_destiny_state state; struct epic_destiny_earnings stored;
  uint64_t rev=0; bool found; unsigned int i;
  int category=0,requested=0,credited; int64_t occurred=0; char query[640];
  if (!db || id<=0 || !current || !prepared || !earnings || !revision ||
      !epic_destiny_valid(current,NULL,0) || !epic_destiny_valid(prepared,NULL,0) ||
      !receipt_valid(receipt) || !schema_ready(db) || !sql(db,"START TRANSACTION")) return DESTINY_STORE_ERROR;
  if (load(db,id,&state,&stored,&rev,true)!=1 || !epic_destiny_mysql_seen(db,id,receipt,&found)) goto fail;
  if (found) {
    if (!sql(db,"COMMIT")) return DESTINY_STORE_PENDING;
    *current=state; *earnings=stored; *revision=rev; return DESTINY_STORE_DUPLICATE;
  }
  if (current->award_sequence==INT64_MAX || prepared->award_sequence!=current->award_sequence+1 ||
      (purchases ? prepared->xp!=current->xp/2 : prepared->xp<current->xp) ||
      rev!=*revision || epic_destiny_state_hash(&state)!=epic_destiny_state_hash(current)) goto fail;
  credited=purchases ? 0:(int)(prepared->xp-current->xp);
  for (i=0;i<earnings->count;++i) if (!strcmp(earnings->pending[i].receipt,receipt)) {
    category=earnings->pending[i].category; requested=earnings->pending[i].amount;
    if (!requested) requested=epic_destiny_activity_weight(category,1,0);
    occurred=earnings->pending[i].occurred; break;
  }
  /* Enrollment/choices/migration have no activity category. */
  if (!category) requested=credited;
  if (!write_row(db,id,prepared,earnings,rev)) goto fail;
  snprintf(query,sizeof(query),"INSERT INTO epic_destiny_receipts(player_id,receipt,award_sequence,category,requested,credited,occurred_at) VALUES(%" PRId64 ",'%s',%" PRId64 ",%d,%d,%d,%" PRId64 ")",id,receipt,prepared->award_sequence,category,requested,credited,occurred);
  if (!sql(db,query)) goto fail;
  /* The intent and choice must be inseparable: a stale pfile can replay the
   * native slot changes only if the SQL transaction actually committed. */
  if (current->destiny==DESTINY_ARCHMAGE && prepared->destiny==DESTINY_ARCHMAGE &&
      !current->choices[4].branch && prepared->choices[4].branch==2) {
    snprintf(query,sizeof(query),"INSERT INTO epic_destiny_archmage_slots(player_id,award_sequence,casting_class) VALUES(%" PRId64 ",%" PRId64 ",%d)",
      id,prepared->award_sequence,prepared->choices[4].detail);
    if(!sql(db,query)) goto fail;
  }
  if(purchases) {
    char encoded[2049],intent[2560];size_t j;
    if(strlen(purchases)>1024 || credited) goto fail;
    for(j=0;purchases[j];++j) if((purchases[j]<'0' || purchases[j]>'9') && purchases[j]!=' ') goto fail;
    hex(purchases,encoded);
    snprintf(intent,sizeof(intent),"INSERT INTO epic_destiny_respecs(player_id,award_sequence,purchases) VALUES(%" PRId64 ",%" PRId64 ",_ascii X'%s')",id,prepared->award_sequence,encoded);
    if(!sql(db,intent)) goto fail;
  }
  if (!sql(db,"COMMIT")) { sql(db,"ROLLBACK"); return DESTINY_STORE_PENDING; }
  *current=*prepared; *revision=rev+1; return DESTINY_STORE_COMMITTED;
fail:
  sql(db,"ROLLBACK"); return DESTINY_STORE_ERROR;
}

enum epic_destiny_store_result epic_destiny_mysql_commit(MYSQL *db,int64_t id,
    struct epic_destiny_state *current,const struct epic_destiny_state *prepared,
    struct epic_destiny_earnings *earnings,uint64_t *revision,const char *receipt)
{ return commit(db,id,current,prepared,earnings,revision,receipt,NULL); }
enum epic_destiny_store_result epic_destiny_mysql_respec(MYSQL *db,int64_t id,
    struct epic_destiny_state *current,const struct epic_destiny_state *prepared,
    struct epic_destiny_earnings *earnings,uint64_t *revision,const char *receipt,const char *purchases)
{ if(!purchases) return DESTINY_STORE_ERROR; return commit(db,id,current,prepared,earnings,revision,receipt,purchases); }

static bool migration_state_equal(const struct epic_destiny_state *a,const struct epic_destiny_state *b)
{
  char left[EPIC_DESTINY_RECORD_SIZE],right[EPIC_DESTINY_RECORD_SIZE];
  size_t left_size,right_size;
  return epic_destiny_encode(a,left,sizeof(left),&left_size) &&
      epic_destiny_encode(b,right,sizeof(right),&right_size) &&
      left_size==right_size && !memcmp(left,right,left_size);
}

static bool migration_earnings_equal(const struct epic_destiny_earnings *a,
    const struct epic_destiny_earnings *b)
{
  char *left=NULL,*right=NULL; size_t left_size=0,right_size=0; FILE *f;
  bool ok=false;
  f=open_memstream(&left,&left_size);
  if (!f) return false;
  ok=epic_destiny_earnings_write(f,a);
  if (fclose(f)) ok=false;
  if (!ok) { free(left); return false; }
  f=open_memstream(&right,&right_size);
  if (!f) { free(left); return false; }
  ok=epic_destiny_earnings_write(f,b);
  if (fclose(f)) ok=false;
  if (ok) ok=left_size==right_size && !memcmp(left,right,left_size);
  free(left); free(right); return ok;
}

/* Journal and SQL state commit together; the pfile remains untouched. A retry
 * is accepted only for the exact same original bytes and migration state. */
enum epic_destiny_store_result epic_destiny_mysql_migration_begin(MYSQL *db,int64_t id,
    struct epic_destiny_state *current,const struct epic_destiny_state *prepared,
    struct epic_destiny_earnings *earnings,uint64_t *revision,int target_race,
    const void *pfile,size_t pfile_size)
{
  struct epic_destiny_state stored;
  struct epic_destiny_earnings saved;
  MYSQL_RES *result=NULL;
  MYSQL_ROW row;
  unsigned long *lengths;
  uint64_t rev=0;
  char query[512],*statement=NULL,*encoded=NULL;
  const unsigned char *bytes=pfile;
  static const char digits[]="0123456789abcdef";
  size_t i;
  int found;
  if (!db || id<=0 || !current || !prepared || !earnings || !revision ||
      !pfile || !pfile_size || pfile_size>4*1024*1024 ||
      (target_race!=0 && target_race!=29) ||
      !epic_destiny_valid(current,NULL,0) || current->destiny!=DESTINY_NONE ||
      !epic_destiny_valid(prepared,NULL,0) || prepared->migration_version!=1 ||
      prepared->migration_credit!=EPIC_DESTINY_LEGACY_XP ||
      prepared->xp!=EPIC_DESTINY_LEGACY_XP || prepared->award_sequence!=1 ||
      (prepared->migration_race==45 && prepared->destiny!=DESTINY_LICH) ||
      (prepared->migration_race==46 && prepared->destiny!=DESTINY_VAMPIRE) ||
      !schema_ready(db) || !sql(db,"START TRANSACTION")) return DESTINY_STORE_ERROR;
  found=load(db,id,&stored,&saved,&rev,true);
  if (found<0) goto fail;
  snprintf(query,sizeof(query),"SELECT source_race,target_race,original_pfile FROM epic_destiny_migrations WHERE player_id=%" PRId64 " FOR UPDATE",id);
  if (!sql(db,query) || !(result=mysql_store_result(db))) goto fail;
  row=mysql_fetch_row(result);
  if (row) {
    lengths=mysql_fetch_lengths(result);
    if (!lengths || !row[0] || !row[1] || !row[2] ||
        atoi(row[0])!=prepared->migration_race || atoi(row[1])!=target_race ||
        lengths[2]!=pfile_size || memcmp(row[2],pfile,pfile_size) || found!=1 ||
        !migration_state_equal(&stored,prepared)) goto fail;
    mysql_free_result(result); result=NULL;
    if (!sql(db,"COMMIT")) return DESTINY_STORE_PENDING;
    *current=stored; *earnings=saved; *revision=rev;
    return DESTINY_STORE_DUPLICATE;
  }
  mysql_free_result(result); result=NULL;
  /* Accept an existing unenrolled row only when both durable snapshots and
   * its revision match the loaded character exactly. */
  if ((found==0 && *revision!=0) || (found==1 &&
      (rev!=*revision || !migration_state_equal(&stored,current) ||
       !migration_earnings_equal(&saved,earnings)))) goto fail;
  if (!write_row(db,id,prepared,earnings,rev)) goto fail;
  encoded=malloc(pfile_size*2+1);
  statement=malloc(pfile_size*2+512);
  if (!encoded || !statement) goto fail;
  for (i=0;i<pfile_size;++i) { encoded[2*i]=digits[bytes[i]>>4]; encoded[2*i+1]=digits[bytes[i]&15]; }
  encoded[2*pfile_size]='\0';
  snprintf(statement,pfile_size*2+512,
      "INSERT INTO epic_destiny_migrations(player_id,source_race,target_race,original_pfile) VALUES(%" PRId64 ",%d,%d,X'%s')",
      id,prepared->migration_race,target_race,encoded);
  if (!sql(db,statement)) goto fail;
  snprintf(query,sizeof(query),"INSERT INTO epic_destiny_receipts(player_id,receipt,award_sequence,category,requested,credited,occurred_at) VALUES(%" PRId64 ",'migration:legacy:v1',1,0,42000,42000,%" PRId64 ")",id,prepared->enrolled_at);
  if (!sql(db,query)) goto fail;
  free(encoded); free(statement);
  if (!sql(db,"COMMIT")) return DESTINY_STORE_PENDING;
  *current=*prepared; *revision=rev+1;
  return DESTINY_STORE_COMMITTED;
fail:
  if (result) mysql_free_result(result);
  free(encoded); free(statement);
  sql(db,"ROLLBACK");
  return DESTINY_STORE_ERROR;
}

bool epic_destiny_mysql_migration_read(MYSQL *db,int64_t id,bool *found,int *source_race,
    int *target_race,bool *complete,void **pfile,size_t *pfile_size)
{
  char query[256]; MYSQL_RES *result; MYSQL_ROW row; unsigned long *lengths;
  void *copy;
  int source,target;
  bool done;
  if (!db || id<=0 || !found || !source_race || !target_race || !complete ||
      !pfile || !pfile_size) return false;
  snprintf(query,sizeof(query),"SELECT source_race,target_race,state,original_pfile FROM epic_destiny_migrations WHERE player_id=%" PRId64,id);
  if (!sql(db,query) || !(result=mysql_store_result(db))) return false;
  row=mysql_fetch_row(result);
  if (!row) {
    mysql_free_result(result);
    *found=false; *pfile=NULL; *pfile_size=0;
    return true;
  }
  lengths=mysql_fetch_lengths(result);
  if (!lengths || !row[0] || !row[1] || !row[2] || !row[3] ||
      !lengths[3] || lengths[3]>4*1024*1024 ||
      (strcmp(row[2],"pending") && strcmp(row[2],"complete"))) {
    mysql_free_result(result); return false;
  }
  source=atoi(row[0]); target=atoi(row[1]); done=!strcmp(row[2],"complete");
  if ((source!=45 && source!=46) || (target!=0 && target!=29) ||
      !(copy=malloc(lengths[3]))) { mysql_free_result(result); return false; }
  memcpy(copy,row[3],lengths[3]);
  *pfile_size=lengths[3]; *pfile=copy; *source_race=source; *target_race=target;
  *complete=done; *found=true;
  mysql_free_result(result);
  return true;
}

bool epic_destiny_mysql_migration_complete(MYSQL *db,int64_t id,int source_race,
    int target_race,uint64_t revision)
{
  char query[640]; MYSQL_RES *result; MYSQL_ROW row; bool ok;
  if (!db || id<=0 || (source_race!=45 && source_race!=46) ||
      (target_race!=0 && target_race!=29) || !revision) return false;
  snprintf(query,sizeof(query),
      "UPDATE epic_destiny_migrations m JOIN epic_destiny_players p ON p.player_id=m.player_id "
      "SET m.state='complete',m.completed_at=CURRENT_TIMESTAMP WHERE m.player_id=%" PRId64
      " AND m.source_race=%d AND m.target_race=%d AND m.state='pending' AND p.revision=%" PRIu64,
      id,source_race,target_race,revision);
  if (!sql(db,query)) return false;
  if (mysql_affected_rows(db)==1) return true;
  /* An acknowledged retry succeeds only for the same identity and revision. */
  snprintf(query,sizeof(query),
      "SELECT m.state FROM epic_destiny_migrations m JOIN epic_destiny_players p ON p.player_id=m.player_id "
      "WHERE m.player_id=%" PRId64 " AND m.source_race=%d AND m.target_race=%d AND p.revision=%" PRIu64,
      id,source_race,target_race,revision);
  if (!sql(db,query) || !(result=mysql_store_result(db))) return false;
  row=mysql_fetch_row(result); ok=row && row[0] && !strcmp(row[0],"complete");
  mysql_free_result(result); return ok;
}
