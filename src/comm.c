/**************************************************************************
 *  File: comm.c                                       Part of LuminariMUD *
 *  Usage: Communication, socket handling, main(), central game loop.      *
 *                                                                         *
 *  All rights reserved.  See license for complete information.            *
 *                                                                         *
 *  Copyright (C) 1993, 94 by the Trustees of the Johns Hopkins University *
 *  Circle/tbaMUD is based on DikuMUD, Copyright (C) 1990, 1991.           *
 **************************************************************************/

#define __COMM_C__

#include "conf.h"
#include "epic_destiny_effects.h"
#include "epic_destiny_runtime.h"
#include "sysdep.h"
#include "clan_buff_runtime.h"
#include "clan_expedition_enrollment.h"
#include "clan_web.h"
#include "legendary_effects.h"
#include "legendary_techniques.h"
#include "legendary_earnings.h"
#include <json-c/json.h>
#include <stdarg.h>
#include <time.h>

/* Begin conf.h dependent includes */

#if CIRCLE_GNU_LIBC_MEMORY_TRACK
#include <mcheck.h>
#endif

#ifdef CIRCLE_MACINTOSH /* Includes for the Macintosh */
#define SIGPIPE 13
#define SIGALRM 14
/* GUSI headers */
#include <sys/ioctl.h>
/* Codewarrior dependant */
#include <SIOUX.h>
#include <console.h>
#endif

#ifdef CIRCLE_WINDOWS /* Includes for Win32 */
#ifdef __BORLANDC__
#include <dir.h>
#else /* MSVC */
#include <direct.h>
#endif
#include <mmsystem.h>
#endif /* CIRCLE_WINDOWS */

#ifdef CIRCLE_AMIGA /* Includes for the Amiga */
#include <sys/ioctl.h>
#include <clib/socket_protos.h>
#endif /* CIRCLE_AMIGA */

#ifdef CIRCLE_ACORN /* Includes for the Acorn (RiscOS) */
#include <socklib.h>
#include <inetlib.h>
#include <sys/ioctl.h>
#endif

#ifdef HAVE_ARPA_TELNET_H
#include <arpa/telnet.h>
#else
#include "telnet.h"
#endif

/* end conf.h dependent includes */

/* Note, most includes for all platforms are in sysdep.h.  The list of
 * files that is included is controlled by conf.h for that platform. */

#include "structs.h"
#include "clan_sources.h"
#include "mob_utils.h"
#include "utils.h"
#include "epic_feats3.h"
#include "epic_feats2.h"
#include "comm.h"
#include "interpreter.h"
#include "handler.h"
#include "db.h"
#include "house.h"
#include "oasis.h"
#include "genolc.h"
#include "dg_scripts.h"
#include "dg_event.h"
#include "screen.h"    /* to support the gemote act type command */
#include "constants.h" /* For mud versions */
#include "boards.h"
#include "act.h"
#include "ban.h"
#include "msgedit.h"
#include "fight.h"
#include "spells.h" /* for affect_update */
#include "modify.h"
#include "quest.h"
#include "ibt.h" /* for free_ibt_lists */
#include "mud_event.h"
#include "clan.h"
#include "clan_economy.h"
#include "class.h"    /* needed for level_exp for prompt */
#include "mail.h"     /* has_mail() */
#include "new_mail.h" /* new mail system on prompt */
#include "screen.h"
#include "mudlim.h"
#include "actions.h"
#include "actionqueues.h"
#include "assign_wpn_armor.h"
#include "wilderness.h"
#include "spell_prep.h"
#include "perfmon.h"
#include "help.h"
#include "transport.h"
#include "hunts.h"
#include "bardic_performance.h" /* for the bard performance pulse */
#include "crafting_new.h"
#include "asciimap.h"
#include "ai_service.h"                  /* for shutdown_ai_service() */
#include "pubsub.h"                      /* for automatic queue processing */
#include "discord_bridge.h"              /* Discord bridge integration */
#include "terrain_bridge.h"              /* Terrain bridge API server */
#include "systems/intermud3/i3_client.h" /* Intermud3 client */
#include "vessels.h"                     /* Vessel persistence */

#ifndef INVALID_SOCKET
#define INVALID_SOCKET (-1)
#endif

#define LINKDEAD_TIMEOUT (5 * SECS_PER_REAL_MIN)

extern time_t motdmod;
extern time_t newsmod;

/* locally defined globals, used externally */
struct descriptor_data *descriptor_list = NULL; /* master desc list */
int buf_largecount = 0;                         /* # of large buffers which exist */

/* Copyover debug toggle - set to 0 to disable debug messages */
int copyover_debug_enabled = 0;
int buf_overflows = 0;                               /* # of overflows of output */
int buf_switches = 0;                                /* # of switches from small to large buf */
int circle_shutdown = 0;                             /* clean shutdown */
int circle_reboot = 0;                               /* reboot the game after a shutdown */
static volatile sig_atomic_t shutdown_requested = 0; /* flag for signal-triggered shutdown */
int communication_output_depth = 0;
int no_specials = 0;                                 /* Suppress ass. of special routines */
int scheck = 0;                                      /* for syntax checking mode */
FILE *logfile = NULL;                                /* Where to send the log messages. */
unsigned long pulse = 0;                             /* number of pulses since game start */
ush_int port;
socket_t mother_desc;
int next_tick = SECS_PER_MUD_HOUR; /* Tick countdown */
/* used with do_tell and handle_webster_file utility */
long last_webster_teller = -1L;
const unsigned PERF_pulse_per_second = PASSES_PER_SEC;

/* static local global variable declarations (current file scope only) */
static struct txt_block *bufpool = NULL; /* pool of large output buffers */
static int max_players = 0;              /* max descriptors available */
static int tics_passed = 0;              /* for extern checkpointing */
static struct timeval null_time;         /* zero-valued time structure */
static byte reread_wizlist;              /* signal: SIGUSR1 */
/* normally signal SIGUSR2, currently orphaned in favor of Webster dictionary
 * lookup
static byte emergency_unban;
 */
static int dg_act_check; /* toggle for act_trigger */
static bool fCopyOver;   /* Are we booting in copyover mode? */

struct copyover_group_restore
{
  struct char_data *character;
  char leader_name[MAX_INPUT_LENGTH];
  int group_flags;
  int formation_row;
  struct copyover_group_restore *next;
};

static struct copyover_group_restore *copyover_group_restores;

static void remember_copyover_group(struct char_data *ch, const char *leader_name,
                                    int group_flags, int formation_row)
{
  struct copyover_group_restore *entry;
  CREATE(entry, struct copyover_group_restore, 1);
  entry->character = ch;
  strlcpy(entry->leader_name, leader_name, sizeof(entry->leader_name));
  entry->group_flags = group_flags;
  entry->formation_row = LIMIT(formation_row, FORMATION_FRONT, FORMATION_BACK);
  entry->next = copyover_group_restores;
  copyover_group_restores = entry;
}

/* If the original leader's connection did not survive copyover, keep the
 * connected members together under the first surviving member. */
static struct copyover_group_restore *find_copyover_group_leader(const char *leader_name)
{
  struct copyover_group_restore *entry, *fallback = NULL;
  for (entry = copyover_group_restores; entry; entry = entry->next)
  {
    if (!entry->character || !GROUP(entry->character) ||
        str_cmp(entry->leader_name, leader_name))
      continue;
    if (!fallback)
      fallback = entry;
    if (!str_cmp(GET_NAME(entry->character), leader_name))
      return entry;
  }
  return fallback;
}

static void merge_copyover_group(struct group_data *source, struct group_data *destination)
{
  struct char_data *member;
  struct obj_data *obj;
  if (!source || !destination || source == destination)
    return;
  while (source->members && source->members->pFirstItem)
  {
    member = (struct char_data *)source->members->pFirstItem->pContent;
    remove_from_list(member, source->members);
    add_to_list(member, destination->members);
    GROUP(member) = destination;
  }
  if (source->gitems)
  {
    for (obj = source->gitems; obj->next_gitem; obj = obj->next_gitem)
      ;
    obj->next_gitem = destination->gitems;
    destination->gitems = source->gitems;
    source->gitems = NULL;
  }
  free_group(source);
}

static void restore_copyover_groups(void)
{
  struct copyover_group_restore *entry, *leader_entry, *next;
  struct group_data *group;
  for (entry = copyover_group_restores; entry; entry = entry->next)
  {
    if (!entry->character ||
        !(leader_entry = find_copyover_group_leader(entry->leader_name)) ||
        leader_entry != entry || !(group = GROUP(entry->character)))
      continue;
    GROUP_FLAGS(group) = entry->group_flags;
    if (str_cmp(GET_NAME(entry->character), entry->leader_name))
      log("Copyover: Original group leader %s did not reconnect; %s is leading the restored group.",
          entry->leader_name, GET_NAME(entry->character));
  }
  for (entry = copyover_group_restores; entry; entry = entry->next)
  {
    if (!entry->character)
      continue;
    entry->character->formation_row = entry->formation_row;
    leader_entry = find_copyover_group_leader(entry->leader_name);
    if (!leader_entry || leader_entry == entry || !GROUP(leader_entry->character) ||
        !GROUP(entry->character))
      continue;
    merge_copyover_group(GROUP(entry->character), GROUP(leader_entry->character));
    entry->character->formation_row = entry->formation_row;
  }
  for (entry = copyover_group_restores; entry; entry = next)
  {
    next = entry->next;
    if (entry->character && entry->character->desc)
    {
      update_msdp_group(entry->character);
      MSDPFlush(entry->character->desc, eMSDP_GROUP);
    }
    free(entry);
  }
  copyover_group_restores = NULL;
}
static char *last_act_message = NULL;
static byte webster_file_ready = FALSE; /* signal: SIGUSR2 */

/* static local function prototypes (current file scope only) */
static RETSIGTYPE reread_wizlists(int sig);
/* Appears to be orphaned right now...
static RETSIGTYPE unrestrict_game(int sig);
 */
static RETSIGTYPE reap(int sig);
static RETSIGTYPE checkpointing(int sig);
static RETSIGTYPE hupsig(int sig);
static ssize_t perform_socket_read(socket_t desc, char *read_point, size_t space_left);
static ssize_t perform_socket_write(socket_t desc, const char *txt, size_t length);
static void circle_sleep(struct timeval *timeout);
static int get_from_q(struct txt_q *queue, char *dest, int *aliased);
static void init_game(ush_int port);
static void signal_setup(void);
static socket_t init_socket(ush_int port);
static int new_descriptor(socket_t s);
static int get_max_players(void);
static int process_output(struct descriptor_data *t);
static int process_input(struct descriptor_data *t);
static void timediff(struct timeval *diff, struct timeval *a, struct timeval *b);
static void timeadd(struct timeval *sum, struct timeval *a, struct timeval *b);
static void flush_queues(struct descriptor_data *d);
static void nonblock(socket_t s);
static int perform_subst(struct descriptor_data *t, char *orig, char *subst);
static void record_usage(void);
static char *make_prompt(struct descriptor_data *point);
static void check_idle_passwords(void);
static void check_linkdead_players(void);
static void extract_linkdead_player(struct char_data *ch);
static void init_descriptor(struct descriptor_data *newd, int desc);

static struct in_addr *get_bind_addr(void);
static int parse_ip(const char *addr, struct in_addr *inaddr);
static int set_sendbuf(socket_t s);
static void free_bufpool(void);
static void setup_log(const char *filename, int fd);
static int open_logfile(const char *filename, FILE *stderr_fp);
#if defined(POSIX)
static sigfunc *my_signal(int signo, sigfunc *func);
#endif
/* Webster Dictionary Lookup functions */
static RETSIGTYPE websterlink(int sig);
static void handle_webster_file();

static void msdp_update(void); /* KaVir plugin*/
static void update_msdp_quest_info(struct descriptor_data *d, struct char_data *ch);
void update_msdp_affects(struct char_data *ch);
void update_damage_and_effects_over_time(void);
void update_player_last_on(void);
void check_auto_shutdown(void);
void update_player_misc(void);
void check_auto_happy_hour(void);
void regen_psp(void);
void process_walkto_actions(void);
void self_buffing(void);
void moving_rooms_update(void);
void recharge_activated_items(void);
void check_thirty_seconds(void);
void craft_update(void);
void save_char_pets(struct char_data *ch);

/* externally defined functions, used locally */
#ifdef __CXREF__
#undef FD_ZERO
#undef FD_SET
#undef FD_ISSET
#undef FD_CLR
#define FD_ZERO(x)
#define FD_SET(x, y) 0
#define FD_ISSET(x, y) 0
#define FD_CLR(x, y)
#endif

/*  main game loop and related stuff */

#if defined(CIRCLE_WINDOWS) || defined(CIRCLE_MACINTOSH)

/* Windows and Mac do not have gettimeofday, so we'll simulate it. Borland C++
 * warns: "Undefined structure 'timezone'" */
void gettimeofday(struct timeval *t, struct timezone *dummy)
{
#if defined(CIRCLE_WINDOWS)
  DWORD millisec = GetTickCount();
#elif defined(CIRCLE_MACINTOSH)
  unsigned long int millisec;
  millisec = (int)((float)TickCount() * 1000.0 / 60.0);
#endif

  t->tv_sec = (int)(millisec / 1000);
  t->tv_usec = (millisec % 1000) * 1000;
}

#endif /* CIRCLE_WINDOWS || CIRCLE_MACINTOSH */

#if defined(LUMINARI_CUTEST)
int luminari_main(int argc, char **argv)
#else
int main(int argc, char **argv)
#endif
{
  /* Copy to stack memory to ensure the version is embedded in core dumps */
  char embed_version[256];
  int pos = 1;
  const char *dir = NULL;

#if defined(CIRCLE_UNIX) && !defined(CIRCLE_MACINTOSH)
  /* Copyover from an older binary can inherit an armed virtual timer. */
  const struct itimerval stopped = {0};
  if (setitimer(ITIMER_VIRTUAL, &stopped, NULL) < 0)
  {
    perror("Unable to clear inherited checkpoint timer");
    return EXIT_FAILURE;
  }
#endif

  snprintf(embed_version, sizeof(embed_version), "%s", luminari_version);

#ifdef MEMORY_DEBUG
  zmalloc_init();
#endif

#if CIRCLE_GNU_LIBC_MEMORY_TRACK
  mtrace(); /* This must come before any use of malloc(). */
#endif

#ifdef CIRCLE_MACINTOSH
  /* ccommand() calls the command line/io redirection dialog box from
   * Codewarriors's SIOUX library. */
  argc = ccommand(&argv);
  /* Initialize the GUSI library calls.  */
  GUSIDefaultSetup();
#endif

  /* Load the game configuration. We must load BEFORE we use any of the
   * constants stored in constants.c.  Otherwise, there will be no variables
   * set to set the rest of the vars to, which will mean trouble --> Mythran */
  CONFIG_CONFFILE = NULL;
  while ((pos < argc) && (*(argv[pos]) == '-'))
  {
    if (*(argv[pos] + 1) == 'f')
    {
      if (*(argv[pos] + 2))
        CONFIG_CONFFILE = argv[pos] + 2;
      else if (++pos < argc)
        CONFIG_CONFFILE = argv[pos];
      else
      {
        puts("SYSERR: File name to read from expected after option -f.");
        exit(1);
      }
    }
    pos++;
  }
  pos = 1;

  if (!CONFIG_CONFFILE)
    CONFIG_CONFFILE = strdup(CONFIG_FILE);

  load_config();

  port = CONFIG_DFLT_PORT;
  dir = CONFIG_DFLT_DIR;

  while ((pos < argc) && (*(argv[pos]) == '-'))
  {
    switch (*(argv[pos] + 1))
    {
    case 'f':
      if (!*(argv[pos] + 2))
        ++pos;
      break;
    case 'o':
      if (*(argv[pos] + 2))
        CONFIG_LOGNAME = argv[pos] + 2;
      else if (++pos < argc)
        CONFIG_LOGNAME = argv[pos];
      else
      {
        puts("SYSERR: File name to log to expected after option -o.");
        exit(1);
      }
      break;
    case 'C': /* -C<socket number> - recover from copyover, this is the control socket */
      fCopyOver = TRUE;
      mother_desc = atoi(argv[pos] + 2);
      break;
    case 'd':
      if (*(argv[pos] + 2))
        dir = argv[pos] + 2;
      else if (++pos < argc)
        dir = argv[pos];
      else
      {
        puts("SYSERR: Directory arg expected after option -d.");
        exit(1);
      }
      break;
    case 'm':
      mini_mud = 1;
      no_rent_check = 1;
      puts("Running in minimized mode & with no rent check.");
      break;
    case 'c':
      scheck = 1;
      puts("Syntax check mode enabled.");
      break;
    case 'q':
      no_rent_check = 1;
      puts("Quick boot mode -- rent check supressed.");
      break;
    case 'r':
      circle_restrict = 1;
      puts("Restricting game -- no new players allowed.");
      break;
    case 's':
      no_specials = 1;
      puts("Suppressing assignment of special routines.");
      break;
    case 'h':
      /* From: Anil Mahajan. Do NOT use -C, this is the copyover mode and
       * without the proper copyover.dat file, the game will go nuts! */
      printf("Usage: %s [-c] [-m] [-q] [-r] [-s] [-d pathname] [port #]\n"
             "  -c             Enable syntax check mode.\n"
             "  -d <directory> Specify library directory (defaults to 'lib').\n"
             "  -h             Print this command line argument help.\n"
             "  -m             Start in mini-MUD mode.\n"
             "  -f<file>       Use <file> for configuration.\n"
             "  -o <file>      Write log to <file> instead of stderr.\n"
             "  -q             Quick boot (doesn't scan rent for object limits)\n"
             "  -r             Restrict MUD -- no new players allowed.\n"
             "  -s             Suppress special procedure assignments.\n"
             " Note:		These arguments are 'CaSe SeNsItIvE!!!'\n",
             argv[0]);
      exit(0);
    default:
      printf("SYSERR: Unknown option -%c in argument string.\n", *(argv[pos] + 1));
      break;
    }
    pos++;
  }

  if (pos < argc)
  {
    if (!isdigit(*argv[pos]))
    {
      printf("Usage: %s [-c] [-m] [-q] [-r] [-s] [-d pathname] [port #]\n", argv[0]);
      exit(1);
    }
    else if ((port = atoi(argv[pos])) <= 1024)
    {
      printf("SYSERR: Illegal port number %d.\n", port);
      exit(1);
    }
  }

  /* All arguments have been parsed, try to open log file. */
  setup_log(CONFIG_LOGNAME, STDERR_FILENO);

  /* Moved here to distinguish command line options and to show up
   * in the log if stderr is redirected to a file. */
  log("Loading configuration.");
  log("%s", luminari_version);

  if (chdir(dir) < 0)
  {
    perror("SYSERR: Fatal error changing to data directory");
    exit(1);
  }
  log("Using %s as data directory.", dir);

  if (fCopyOver)
    log("Info: Copyover mode detected, mother_desc=%d", mother_desc);

  if (scheck)
    boot_world();
  else
  {
    log("Running game on port %d.", port);
    init_game(port);
    log("Dev port set in utils.h to: %d.", CONFIG_DFLT_DEV_PORT);
  }

  log("Clearing game world.");
  destroy_db();

  if (!scheck)
  {
    log("Clearing other memory.");
    free_bufpool();                        /* comm.c */
    free_player_index();                   /* players.c */
    free_messages();                       /* fight.c */
    free_text_files();                     /* db.c */
    board_clear_all();                     /* boards.c */
    free(cmd_sort_info);                   /* act.informative.c */
    free_command_list();                   /* act.informative.c */
    free_social_messages();                /* act.social.c */
    free_help_table();                     /* db.c */
    cleanup_help_handlers();               /* help.c - cleanup handler chain */
    free_invalid_list();                   /* ban.c */
    free_save_list();                      /* genolc.c */
    free_strings(&config_info, OASIS_CFG); /* oasis_delete.c */
    free_ibt_lists();                      /* ibt.c */
    free_recent_players();                 /* act.informative.c */
    shutdown_ai_service();                 /* ai_service.c */
    cleanup_lookup_table();                /* dg_scripts.c */
    free_list(world_events);               /* free up our global lists */
    free_list(global_lists);
  }

  if (last_act_message)
    free(last_act_message);

  /* probably should free the entire config here.. */
  free(CONFIG_CONFFILE);

  log("Done.");

#ifdef MEMORY_DEBUG
  zmalloc_check();
#endif

  return (0);
}

/* Reload players after a copyover */
void copyover_recover()
{
  struct descriptor_data *d;
  FILE *fp;
  char host[1024], guiopt[1024], line[MAX_STRING_LENGTH];
  char saved_group_leader[MAX_INPUT_LENGTH];
  int desc, i, player_i, fields, saved_group_flags, saved_formation;
  bool fOld;
  char name[MAX_INPUT_LENGTH] = {'\0'};
  long pref;

  COPYOVER_DEBUG("copyover_recover: Starting copyover recovery process");

  fp = fopen(COPYOVER_FILE, "r");
  /* there are some descriptors open which will hang forever then ? */
  if (!fp)
  {
    log("SYSERR: copyover_recover: fopen(%s) failed - %s (errno %d)", COPYOVER_FILE,
        strerror(errno), errno);
    log("SYSERR: Copyover file not found. Exiting.");
    exit(1);
  }

  /* read boot_time - first line in file */
  COPYOVER_DEBUG("copyover_recover: Reading boot time from copyover file");
  i = fscanf(fp, "%ld\n", (long *)&boot_time);

  if (i != 1)
  {
    log("SYSERR: copyover_recover: Error reading boot time from copyover file (read %d values, "
        "expected 1)",
        i);
    fclose(fp);
    exit(1);
  }

  COPYOVER_DEBUG("copyover_recover: Boot time read successfully: %ld", (long)boot_time);

  COPYOVER_DEBUG("copyover_recover: Beginning descriptor recovery loop");
  for (;;)
  {
    fOld = TRUE;
    if (!fgets(line, sizeof(line), fp))
      break;
    desc = 0;
    saved_group_flags = 0;
    saved_formation = FORMATION_FRONT;
    strlcpy(saved_group_leader, "-", sizeof(saved_group_leader));
    fields = sscanf(line, "%d %ld %255s %1023s %1023s %255s %d %d", &desc, &pref, name, host,
                    guiopt, saved_group_leader, &saved_group_flags, &saved_formation);
    if (fields >= 1 && desc == -1)
    {
      COPYOVER_DEBUG("copyover_recover: Found end marker (-1), finishing recovery");
      break;
    }

    if (fields < 5)
    {
      log("SYSERR: copyover_recover: Invalid line format in copyover file (read %d values, expected at least 5)",
          fields);
      continue;
    }

    /* Write something, and check if it goes error-free */
    if (write_to_descriptor(desc, "\n\rRestoring from copyover...\n\r") < 0)
    {
      log("SYSERR: copyover_recover: Failed to write to descriptor %d for player %s", desc, name);
      close(desc); /* nope */
      continue;
    }

    /* create a new descriptor */
    CREATE(d, struct descriptor_data, 1);
    memset((char *)d, 0, sizeof(struct descriptor_data));
    init_descriptor(d, desc); /* set up various stuff */

    strcpy(d->host, host);
    d->next = descriptor_list;
    descriptor_list = d;

    d->connected = CON_CLOSE;

    CopyoverSet(d, guiopt);

    /* Now, find the pfile */
    CREATE(d->character, struct char_data, 1);
    clear_char(d->character);
    CREATE(d->character->player_specials, struct player_special_data, 1);

    new_mobile_data(d->character);
    /* Allocate mobile event list */
    // d->character->events = create_list();

    d->character->desc = d;

    if ((player_i = load_char(name, d->character)) >= 0)
    {
      GET_PFILEPOS(d->character) = player_i;
      if (!PLR_FLAGGED(d->character, PLR_DELETED))
      {
        REMOVE_BIT_AR(PLR_FLAGS(d->character), PLR_WRITING);
        REMOVE_BIT_AR(PLR_FLAGS(d->character), PLR_MAILING);
        REMOVE_BIT_AR(PLR_FLAGS(d->character), PLR_CRYO);
      }
      else
        fOld = FALSE;
    }
    else
      fOld = FALSE;

    /* Player file not found?! */
    if (!fOld)
    {
      log("SYSERR: copyover_recover: Character '%s' could not be loaded (player_i=%d, deleted=%d)",
          name, player_i, (player_i >= 0 && PLR_FLAGGED(d->character, PLR_DELETED)) ? 1 : 0);
      write_to_descriptor(desc, "\n\rSomehow, your character was lost in the copyover. Sorry.\n\r");
      close_socket(d);
    }
    else
    {
      GET_PREF(d->character) = pref;

      if (enter_player_game(d) == 3)
        continue;
      if (fields >= 8 && str_cmp(saved_group_leader, "-"))
        remember_copyover_group(d->character, saved_group_leader, saved_group_flags, saved_formation);
      write_to_descriptor(desc, "\n\rCopyover recovery complete.\n\r");

      /* Clear their load room if it's not persistant. */
      if (!PLR_FLAGGED(d->character, PLR_LOADROOM))
        GET_LOADROOM(d->character) = NOWHERE;

      d->connected = CON_PLAYING;
      look_at_room(d->character, 0);

      /* Add to the list of 'recent' players (since last reboot) with copyover flag */
      if (AddRecentPlayer(GET_NAME(d->character), d->host, FALSE, TRUE) == FALSE)
      {
        mudlog(BRF, MAX(LVL_IMMORT, GET_INVIS_LEV(d->character)), TRUE,
               "Failure to AddRecentPlayer (returned FALSE).");
      }

      COPYOVER_DEBUG("copyover_recover: Successfully restored player %s on descriptor %d",
                     GET_NAME(d->character), desc);
    }
  }
  restore_copyover_groups();
  fclose(fp);

  /* Delete the copyover file after successfully reading all data */
  if (unlink(COPYOVER_FILE) != 0)
  {
    log("SYSERR: copyover_recover: Failed to delete copyover file: %s", strerror(errno));
  }
  else
  {
    COPYOVER_DEBUG("copyover_recover: Successfully deleted copyover file");
  }

  COPYOVER_DEBUG("copyover_recover: Copyover recovery complete");
}

/* Init sockets, run game, and cleanup sockets */
static void init_game(ush_int local_port)
{
  /* We don't want to restart if we crash before we get up. */
  touch(KILLSCRIPT_FILE);

  circle_srandom(time(0));

  log("Finding player limit.");
  max_players = get_max_players();

  /* If copyover mother_desc is already set up */
  if (!fCopyOver)
  {
    log("Opening mother connection.");
    mother_desc = init_socket(local_port);
  }
  else
  {
    /* During copyover, mother_desc was passed as a parameter and should be valid.
     * However, we need to ensure it's set to non-blocking mode again. */
    log("Copyover: Using existing mother descriptor %d", mother_desc);
    nonblock(mother_desc);
  }

  event_init();

  /* set up hash table for find_char() */
  init_lookup_table();

  boot_db();

#if defined(CIRCLE_UNIX) || defined(CIRCLE_MACINTOSH)
  log("Signal trapping.");
  signal_setup();
#endif

  /* If we made it this far, we will be able to restart without problem. */
  remove(KILLSCRIPT_FILE);

  if (fCopyOver) /* reload players */
  {
    COPYOVER_DEBUG("init_game: fCopyOver is true, calling copyover_recover()");
    copyover_recover();
  }

  /* Initialize Discord bridge */
  log("Initializing Discord bridge.");
  init_discord_bridge();

  /* Initialize Intermud3 client */
  log("Initializing Intermud3 client.");
  if (i3_initialize() < 0)
  {
    log("WARNING: Failed to initialize I3 client");
  }

  /* Initialize Terrain Bridge API */
  log("Initializing terrain bridge API.");
  terrain_api_start();

  log("Entering game loop.");

  game_loop(mother_desc);

  Crash_save_all();

  /* Save all vessel states to database */
  log("Saving vessel states to database.");
  save_all_vessels();

  /* Save all vehicle states to database */
  log("Saving vehicle states to database.");
  vehicle_save_all();

  /* Shutdown Discord bridge */
  log("Shutting down Discord bridge.");
  shutdown_discord_bridge();

  /* Shutdown Intermud3 client */
  log("Shutting down Intermud3 client.");
  i3_shutdown();

  /* Shutdown Terrain Bridge API */
  log("Shutting down Terrain Bridge API.");
  terrain_api_stop();

  log("Closing all sockets.");
  while (descriptor_list)
    close_socket(descriptor_list);

  CLOSE_SOCKET(mother_desc);

  if (circle_reboot != 2)
    save_all();

  log("Saving current MUD time.");
  save_mud_time(&time_info);

  if (circle_reboot)
  {
    log("Rebooting.");
    exit(52); /* what's so great about HHGTTG, anyhow? */
  }
  /* Beginner's Note: If we got here from a signal (Ctrl+C, kill, etc.),
   * convert the flag to the normal shutdown flag so the rest of the
   * cleanup code works properly. */
  if (shutdown_requested)
  {
    circle_shutdown = 1;
    log("Shutdown initiated by signal - performing cleanup...");
  }

  log("Normal termination of game.");
}

/* init_socket sets up the mother descriptor - creates the socket, sets
 * its options up, binds it, and listens. */
static socket_t init_socket(ush_int local_port)
{
  socket_t s;
  struct sockaddr_in sa;
  int opt;

#ifdef CIRCLE_WINDOWS
  {
    WORD wVersionRequested;
    WSADATA wsaData;

    wVersionRequested = MAKEWORD(1, 1);

    if (WSAStartup(wVersionRequested, &wsaData) != 0)
    {
      log("SYSERR: WinSock not available!");
      exit(1);
    }

    /* 4 = stdin, stdout, stderr, mother_desc.  Windows might keep sockets and
     * files separate, in which case this isn't necessary, but we will err on
     * the side of caution. */
    if ((wsaData.iMaxSockets - 4) < max_players)
    {
      max_players = wsaData.iMaxSockets - 4;
    }
    log("Max players set to %d", max_players);

    if ((s = socket(PF_INET, SOCK_STREAM, 0)) == INVALID_SOCKET)
    {
      log("SYSERR: Error opening network connection: Winsock error #%d", WSAGetLastError());
      exit(1);
    }
  }
#else
  /* Should the first argument to socket() be AF_INET or PF_INET?  I don't
   * know, take your pick.  PF_INET seems to be more widely adopted, and
   * Comer (_Internetworking with TCP/IP_) even makes a point to say that
   * people erroneously use AF_INET with socket() when they should be using
   * PF_INET.  However, the man pages of some systems indicate that AF_INET
   * is correct; some such as ConvexOS even say that you can use either one.
   * All implementations I've seen define AF_INET and PF_INET to be the same
   * number anyway, so the point is (hopefully) moot. */

  if ((s = socket(PF_INET, SOCK_STREAM, 0)) < 0)
  {
    perror("SYSERR: Error creating socket");
    exit(1);
  }
#endif /* CIRCLE_WINDOWS */

#if defined(SO_REUSEADDR) && !defined(CIRCLE_MACINTOSH)
  opt = 1;
  if (setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char *)&opt, sizeof(opt)) < 0)
  {
    perror("SYSERR: setsockopt REUSEADDR");
    exit(1);
  }
#endif

  set_sendbuf(s);

  /* The GUSI sockets library is derived from BSD, so it defines SO_LINGER, even
   * though setsockopt() is unimplimented. (from Dean Takemori) */
#if defined(SO_LINGER) && !defined(CIRCLE_MACINTOSH)
  {
    struct linger ld;

    ld.l_onoff = 0;
    ld.l_linger = 0;
    if (setsockopt(s, SOL_SOCKET, SO_LINGER, (char *)&ld, sizeof(ld)) < 0)
      perror("SYSERR: setsockopt SO_LINGER"); /* Not fatal I suppose. */
  }
#endif

  /* Clear the structure */
  memset((char *)&sa, 0, sizeof(sa));

  sa.sin_family = AF_INET;
  sa.sin_port = htons(local_port);
  sa.sin_addr = *(get_bind_addr());

  if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) < 0)
  {
    perror("SYSERR: bind");
    CLOSE_SOCKET(s);
    exit(1);
  }
  nonblock(s);
  listen(s, 5);
  return (s);
}

static int get_max_players(void)
{
#ifndef CIRCLE_UNIX
  return (CONFIG_MAX_PLAYING);
#else

  int max_descs = 0;
  const char *method;

  /* First, we'll try using getrlimit/setrlimit.  This will probably work
   * on most systems.  HAS_RLIMIT is defined in sysdep.h. */
#ifdef HAS_RLIMIT
  {
    struct rlimit limit;

    /* find the limit of file descs */
    method = "rlimit";
    if (getrlimit(RLIMIT_NOFILE, &limit) < 0)
    {
      perror("SYSERR: calling getrlimit");
      exit(1);
    }

    /* set the current to the maximum */
    limit.rlim_cur = limit.rlim_max;
    if (setrlimit(RLIMIT_NOFILE, &limit) < 0)
    {
      perror("SYSERR: calling setrlimit");
      exit(1);
    }
#ifdef RLIM_INFINITY
    if (limit.rlim_max == RLIM_INFINITY)
      max_descs = CONFIG_MAX_PLAYING + NUM_RESERVED_DESCS;
    else
      max_descs = MIN(CONFIG_MAX_PLAYING + NUM_RESERVED_DESCS, limit.rlim_max);
#else
    max_descs = MIN(CONFIG_MAX_PLAYING + NUM_RESERVED_DESCS, limit.rlim_max);
#endif
  }

#elif defined(OPEN_MAX) || defined(FOPEN_MAX)
#if !defined(OPEN_MAX)
#define OPEN_MAX FOPEN_MAX
#endif
  method = "OPEN_MAX";
  max_descs = OPEN_MAX; /* Uh oh.. rlimit didn't work, but we have
                         * OPEN_MAX */
#elif defined(_SC_OPEN_MAX)
  /* Okay, you don't have getrlimit() and you don't have OPEN_MAX.  Time to
   * try the POSIX sysconf() function.  (See Stevens' _Advanced Programming
   * in the UNIX Environment_). */
  method = "POSIX sysconf";
  errno = 0;
  if ((max_descs = sysconf(_SC_OPEN_MAX)) < 0)
  {
    if (errno == 0)
      max_descs = CONFIG_MAX_PLAYING + NUM_RESERVED_DESCS;
    else
    {
      perror("SYSERR: Error calling sysconf");
      exit(1);
    }
  }
#else
  /* if everything has failed, we'll just take a guess */
  method = "random guess";
  max_descs = CONFIG_MAX_PLAYING + NUM_RESERVED_DESCS;
#endif

  /* now calculate max _players_ based on max descs */
  max_descs = MIN(CONFIG_MAX_PLAYING, max_descs - NUM_RESERVED_DESCS);

  if (max_descs <= 0)
  {
    log("SYSERR: Non-positive max player limit!  (Set at %d using %s).", max_descs, method);
    exit(1);
  }
  log("   Setting player limit to %d using %s.", max_descs, method);
  return (max_descs);
#endif /* CIRCLE_UNIX */
}

/* game_loop contains the main loop which drives the entire MUD.  It
 * cycles once every 0.10 seconds and is responsible for accepting new
 * new connections, polling existing connections for input, dequeueing
 * output and sending it out to players, and calling "heartbeat" functions
 * such as mobile_activity(). */
void game_loop(socket_t local_mother_desc)
{
  fd_set input_set, output_set, exc_set, null_set;
  struct timeval last_time, opt_time, process_time, temp_time;
  struct timeval before_sleep, now, timeout;
  char comm[MAX_INPUT_LENGTH] = {'\0'};
  struct descriptor_data *d = NULL, *next_d = NULL;
  int missed_pulses = 0, maxdesc = 0, aliased = 0;
  long int perf_high_water_mark = 0;
  static time_t last_moderate_log_time = 0;
  static time_t last_severe_log_time = 0;
  static time_t last_critical_log_time = 0;
  static int perf_log_suppressed = 0;

  /* initialize various time values */
  null_time.tv_sec = 0;
  null_time.tv_usec = 0;
  opt_time.tv_usec = OPT_USEC;
  opt_time.tv_sec = 0;
  FD_ZERO(&null_set);

  gettimeofday(&last_time, (struct timezone *)0);

  /* The Main Loop.  The Big Cheese.  The Top Dog.  The Head Honcho.  The.. */
  /* Beginner's Note: Main game loop runs until shutdown is requested.
   * Shutdown can be triggered by:
   * 1. In-game 'shutdown' command (sets circle_shutdown)
   * 2. Signal from OS like Ctrl+C (sets shutdown_requested)
   * Checking both ensures clean exit in all cases. */
  while (!circle_shutdown && !shutdown_requested)
  {
    /* Sleep if we don't have any connections */
    if (descriptor_list == NULL)
    {
      log("No connections.  Going to sleep.");
      FD_ZERO(&input_set);
      FD_SET(local_mother_desc, &input_set);

      int max_sleep_desc = local_mother_desc;

      /* Add terrain bridge server socket to wake up on API connections */
      if (terrain_api_is_running())
      {
        struct terrain_api_server *terrain_server = get_terrain_api_server();
        if (terrain_server && terrain_server->server_socket != INVALID_SOCKET)
        {
          FD_SET(terrain_server->server_socket, &input_set);
          if (terrain_server->server_socket > max_sleep_desc)
            max_sleep_desc = terrain_server->server_socket;
        }
      }

      if (select(max_sleep_desc + 1, &input_set, (fd_set *)0, (fd_set *)0, NULL) < 0)
      {
        if (errno == EINTR)
          log("Waking up to process signal.");
        else
          perror("SYSERR: Select coma");
      }
      else
        log("New connection.  Waking up.");
      gettimeofday(&last_time, (struct timezone *)0);
    }
    /* Set up the input, output, and exception sets for select(). */
    FD_ZERO(&input_set);
    FD_ZERO(&output_set);
    FD_ZERO(&exc_set);
    FD_SET(local_mother_desc, &input_set);

    maxdesc = local_mother_desc;

    /* Add Discord bridge sockets to select sets */
    if (discord_bridge)
    {
      if (discord_bridge->server_socket != INVALID_SOCKET)
      {
        FD_SET(discord_bridge->server_socket, &input_set);
        if (discord_bridge->server_socket > maxdesc)
          maxdesc = discord_bridge->server_socket;
      }
      if (discord_bridge->client_socket != INVALID_SOCKET)
      {
        FD_SET(discord_bridge->client_socket, &input_set);
        if (discord_bridge->outbuf_len > 0)
          FD_SET(discord_bridge->client_socket, &output_set);
        if (discord_bridge->client_socket > maxdesc)
          maxdesc = discord_bridge->client_socket;
      }
    }

    for (d = descriptor_list; d; d = d->next)
    {
#ifndef CIRCLE_WINDOWS
      if (d->descriptor > maxdesc)
        maxdesc = d->descriptor;
#endif
      FD_SET(d->descriptor, &input_set);
      FD_SET(d->descriptor, &output_set);
      FD_SET(d->descriptor, &exc_set);
    }

    /* At this point, we have completed all input, output and heartbeat
     * activity from the previous iteration, so we have to put ourselves
     * to sleep until the next 0.1 second tick.  The first step is to
     * calculate how long we took processing the previous iteration. */

    gettimeofday(&before_sleep, (struct timezone *)0); /* current time */
    timediff(&process_time, &before_sleep, &last_time);

    {
      long int total_usec = 1000000 * process_time.tv_sec + process_time.tv_usec;
      double usage_pcnt = 100 * ((double)total_usec / OPT_USEC);
      PERF_log_pulse(usage_pcnt);

      /* Tiered logging system for different severity levels */
      if (total_usec > perf_high_water_mark)
      {
        perf_high_water_mark = total_usec;
        time_t current_time = time(NULL);
        int should_log = 0;
        const char *severity = "";

        /* Determine severity and rate limit based on usage percentage */
        if (usage_pcnt > 1000.0)
        {
          /* CRITICAL: Over 1000% - log at most once per minute */
          if (current_time - last_critical_log_time >= 60)
          {
            should_log = 1;
            severity = "CRITICAL";
            last_critical_log_time = current_time;
          }
        }
        else if (usage_pcnt > 500.0)
        {
          /* SEVERE: 500-1000% - log at most once per 10 minutes */
          if (current_time - last_severe_log_time >= 600)
          {
            should_log = 1;
            severity = "SEVERE";
            last_severe_log_time = current_time;
          }
        }
        else if (usage_pcnt > 200.0)
        {
          /* MODERATE: 200-500% - log at most once per hour */
          if (current_time - last_moderate_log_time >= 3600)
          {
            should_log = 1;
            severity = "MODERATE";
            last_moderate_log_time = current_time;
          }
        }

        if (should_log)
        {
          char buf[MAX_STRING_LENGTH] = {'\0'};
          PERF_prof_repr_pulse(buf, sizeof(buf));

          if (perf_log_suppressed > 0)
          {
            log("PERFMON [%s]: Pulse usage new high water mark [%.2f%%, %ld usec]. (%d similar "
                "messages suppressed). Trace info: \n%s",
                severity, usage_pcnt, total_usec, perf_log_suppressed, buf);
          }
          else
          {
            log("PERFMON [%s]: Pulse usage new high water mark [%.2f%%, %ld usec]. Trace info: "
                "\n%s",
                severity, usage_pcnt, total_usec, buf);
          }

          perf_log_suppressed = 0;
        }
        else
        {
          perf_log_suppressed++;
        }
      }
    }

    /* just in case, re-calculate after PERF logging */
    gettimeofday(&before_sleep, (struct timezone *)0);
    timediff(&process_time, &before_sleep, &last_time);

    /* If we were asleep for more than one pass, count missed pulses and sleep
     * until we're resynchronized with the next upcoming pulse. */
    if (process_time.tv_sec == 0 && process_time.tv_usec < OPT_USEC)
    {
      missed_pulses = 0;
    }
    else
    {
      missed_pulses = process_time.tv_sec * PASSES_PER_SEC;
      missed_pulses += process_time.tv_usec / OPT_USEC;
      process_time.tv_sec = 0;
      process_time.tv_usec = process_time.tv_usec % OPT_USEC;
    }

    /* Calculate the time we should wake up */
    timediff(&temp_time, &opt_time, &process_time);
    timeadd(&last_time, &before_sleep, &temp_time);

    /* Now keep sleeping until that time has come */
    gettimeofday(&now, (struct timezone *)0);
    timediff(&timeout, &last_time, &now);

    /* Go to sleep */
    do
    {
      circle_sleep(&timeout);
      gettimeofday(&now, (struct timezone *)0);
      timediff(&timeout, &last_time, &now);
    } while (timeout.tv_usec || timeout.tv_sec);

    PERF_prof_reset();
    PERF_PROF_ENTER(pr_main_loop_, "Main Loop");

    /* Poll (without blocking) for new input, output, and exceptions */
    if (select(maxdesc + 1, &input_set, &output_set, &exc_set, &null_time) < 0)
    {
      perror("SYSERR: Select poll");
      return;
    }
    /* If there are new connections waiting, accept them. */
    if (FD_ISSET(local_mother_desc, &input_set))
      new_descriptor(local_mother_desc);

    /* Process Discord bridge */
    if (discord_bridge)
    {
      /* Check for new Discord bridge connections */
      if (discord_bridge->server_socket != INVALID_SOCKET &&
          FD_ISSET(discord_bridge->server_socket, &input_set))
      {
        accept_discord_connection();
      }

      /* Process Discord bridge input */
      if (discord_bridge->client_socket != INVALID_SOCKET &&
          FD_ISSET(discord_bridge->client_socket, &input_set))
      {
        process_discord_input();
      }

      /* Process Discord bridge output */
      if (discord_bridge->client_socket != INVALID_SOCKET &&
          FD_ISSET(discord_bridge->client_socket, &output_set))
      {
        process_discord_output();
      }

      /* Discord timeout check disabled - maintains persistent connection */
      /* check_discord_timeout(); */
    }

    /* Kick out the freaky folks in the exception set and marked for close */
    for (d = descriptor_list; d; d = next_d)
    {
      next_d = d->next;
      if (FD_ISSET(d->descriptor, &exc_set))
      {
        FD_CLR(d->descriptor, &input_set);
        FD_CLR(d->descriptor, &output_set);
        close_socket(d);
      }
    }

    PERF_PROF_ENTER(pr_process_input_, "Process Input");
    /* Process descriptors with input pending */
    for (d = descriptor_list; d; d = next_d)
    {
      next_d = d->next;
      if (FD_ISSET(d->descriptor, &input_set))
      {
        if (d->pProtocol != NULL)     /* KaVir's plugin */
          d->pProtocol->WriteOOB = 0; /* KaVir's plugin */
        if (process_input(d) < 0)
          close_socket(d);
      }
    }
    PERF_PROF_EXIT(pr_process_input_);

    PERF_PROF_ENTER(pr_process_commands_, "Process Commands");
    /* Process commands we just read from process_input */
    for (d = descriptor_list; d; d = next_d)
    {
      next_d = d->next;

      /* Not combined to retain --(d->wait) behavior. -gg 2/20/98 If no wait
       * state, no subtraction.  If there is a wait state then 1 is subtracted.
       * Therefore we don't go less than 0 ever and don't require an 'if'
       * bracket. -gg 2/27/99 */
      if (d->character)
      {
        GET_WAIT_STATE(d->character) -= (GET_WAIT_STATE(d->character) > 0);

        if (GET_WAIT_STATE(d->character))
          continue;
      }

      if (get_from_q(&d->input, comm, &aliased))
      {
        if (d->character)
        {
          /* Reset the idle timer & pull char back from void if necessary */
          d->character->char_specials.timer = 0;
          if (STATE(d) == CON_PLAYING && GET_WAS_IN(d->character) != NOWHERE)
          {
            if (IN_ROOM(d->character) != NOWHERE)
              char_from_room(d->character);

            if (ZONE_FLAGGED(GET_ROOM_ZONE(GET_WAS_IN(d->character)), ZONE_WILDERNESS))
            {
              X_LOC(d->character) = world[GET_WAS_IN(d->character)].coords[0];
              Y_LOC(d->character) = world[GET_WAS_IN(d->character)].coords[1];
            }

            char_to_room(d->character, GET_WAS_IN(d->character));

            GET_WAS_IN(d->character) = NOWHERE;
            act("$n has returned.", TRUE, d->character, 0, 0, TO_ROOM);
          }
          GET_WAIT_STATE(d->character) = 1;
        }
        d->has_prompt = FALSE;

        {
          struct output_capture creation_capture = {0};
          bool web_creating = web_creation_begin(d, comm, &creation_capture);
          if (web_creating && (web_creation_editor(d, comm) || web_creation_back(d, comm)))
            ; /* Back navigation was handled without applying a nanny choice. */
          else if (d->showstr_count) /* Reading something w/ pager */
            show_string(d, comm);
          else if (d->str) /* Writing boards, mail, etc. */
            string_add(d, comm);
          else if (STATE(d) != CON_PLAYING) /* In menus, etc. */
            nanny(d, comm);
          else
          {                         /* else: we're playing normally. */
            if (aliased)            /* To prevent recursive aliases. */
              d->has_prompt = TRUE; /* To get newline before next cmd output. */
            else if (perform_alias(d, comm, sizeof(comm))) /* Run it through aliasing system */
              get_from_q(&d->input, comm, &aliased);
            command_interpreter(d->character, comm); /* Send it to interpreter */
          }
          if (web_creating) web_creation_finish(d, &creation_capture);
        }
      }
      else if (d->character && STATE(d) == CON_PLAYING && pending_actions(d->character) &&
               !d->showstr_count && !d->str)
      {
        d->has_prompt = TRUE;
        execute_next_action(d->character);
      }
    }
    PERF_PROF_EXIT(pr_process_commands_);

    PERF_PROF_ENTER(pr_process_output_, "Process Output");
    /* Send queued output out to the operating system (ultimately to user). */
    for (d = descriptor_list; d; d = next_d)
    {
      next_d = d->next;
      if (*(d->output) && FD_ISSET(d->descriptor, &output_set))
      {
        /* Output for this player is ready */
        if (process_output(d) < 0)
          close_socket(d);
        else
          d->has_prompt = 1;
      }
    }
    PERF_PROF_EXIT(pr_process_output_);

    /* Print prompts for other descriptors who had no other output */
    for (d = descriptor_list; d; d = d->next)
    {
      /* Ornir's attempt to remove blank lines */
      if (!d->has_prompt && !d->pProtocol->WriteOOB)
      {
        // if (!d->has_prompt) {
        write_to_descriptor(d->descriptor, make_prompt(d));
        d->has_prompt = TRUE;
      }
    }

    /* Kick out folks in the CON_CLOSE or CON_DISCONNECT state */
    for (d = descriptor_list; d; d = next_d)
    {
      next_d = d->next;
      if (STATE(d) == CON_CLOSE || STATE(d) == CON_DISCONNECT)
        close_socket(d);
    }

    /* Now, we execute as many pulses as necessary--just one if we haven't
     * missed any pulses, or make up for lost time if we missed a few
     * pulses by sleeping for too long. */
    missed_pulses++;

    if (missed_pulses <= 0)
    {
      log("SYSERR: **BAD** MISSED_PULSES NONPOSITIVE (%d), TIME GOING BACKWARDS!!", missed_pulses);
      missed_pulses = 1;
    }

    /* If we missed more than 30 seconds worth of pulses, just do 30 secs */
    if (missed_pulses > 30 RL_SEC)
    {
      log("SYSERR: Missed %d seconds worth of pulses.", missed_pulses / PASSES_PER_SEC);
      missed_pulses = 30 RL_SEC;
    }

    /* Now execute the heartbeat functions */
    while (missed_pulses--)
    {
      PERF_PROF_ENTER(pr_heartbeat, "heartbeat");
      heartbeat(++pulse);
      PERF_PROF_EXIT(pr_heartbeat);
    }

    /* Process terrain bridge API requests */
    terrain_api_process();

    if (reread_wizlist)
    {
      PERF_PROF_ENTER(pr_rwiz_, "reboot_wizlists");
      reread_wizlist = FALSE;
      mudlog(CMP, LVL_IMMORT, TRUE, "Signal received - rereading wizlists.");
      reboot_wizlists();
      PERF_PROF_EXIT(pr_rwiz_);
    }

    /* Orphaned right now as signal trapping is used for Webster lookup
        if (emergency_unban) {
          emergency_unban = FALSE;
          mudlog(BRF, LVL_IMMORT, TRUE, "Received SIGUSR2 - completely unrestricting game (emergent)");
          ban_list = NULL;
          circle_restrict = 0;
          num_invalid = 0;
        }
     */
    if (webster_file_ready)
    {
      PERF_PROF_ENTER(pr_webs_, "handle_webster_file");
      webster_file_ready = FALSE;
      handle_webster_file();
      PERF_PROF_EXIT(pr_webs_);
    }

#ifdef CIRCLE_UNIX
    /* Update tics_passed for deadlock protection (UNIX only) */
    tics_passed++;
#endif
    PERF_PROF_EXIT(pr_main_loop_);
  }
}

/*  This was ported to accomodate the HL objects that were imported */
void proc_update()
{
  struct obj_data *obj = NULL;

  for (obj = object_list; obj; obj = obj->next)
  {
    // start_fall_object_event(obj);
    if (!OBJ_FLAGGED(obj, ITEM_AUTOPROC) ||
        (GET_OBJ_TYPE(obj) == ITEM_WEAPON && GET_OBJ_VAL(obj, 0) == 0))
      continue;

    if (obj_index[GET_OBJ_RNUM(obj)].func != NULL)
      if (!(obj_index[GET_OBJ_RNUM(obj)].func)(obj->worn_by, obj, 0, ""))
        (obj_index[GET_OBJ_RNUM(obj)].func)(obj->carried_by, obj, 0, "");
  }
}

/* here she is, heartbeat function - called every 1/10th of a second */
void heartbeat(int heart_pulse)
{
  static int mins_since_crashsave = 0;
  legendary_affect_schedule(PULSE_VIOLENCE-heart_pulse%PULSE_VIOLENCE);

  if (!(heart_pulse % PASSES_PER_SEC)) {
    epic_second_update();
    epic_third_update();
    struct char_data *legendary_ch,*legendary_next;
    for(legendary_ch=character_list;legendary_ch;legendary_ch=legendary_next){
      legendary_next=legendary_ch->next;legendary_condition_expire(legendary_ch);
    }
    clan_buff_runtime_tick((int64_t)time(NULL));
    clan_source_tick((int64_t)time(NULL));
    epic_destiny_earnings_tick();
    clan_expedition_restore((int64_t)time(NULL));
    legendary_earnings_maintenance();
    legendary_effects_pulse();
    epic_destiny_undead_pulse();
    epic_destiny_effects_pulse();
  }

  PERF_PROF_ENTER(pr_event_process_, "event_process");
  event_process();
  PERF_PROF_EXIT(pr_event_process_);

  if (!(heart_pulse % PULSE_DG_SCRIPT))
  {
    PERF_PROF_ENTER(pr_script_trigger_, "script_trigger_check");
    script_trigger_check();
    PERF_PROF_EXIT(pr_script_trigger_);
  }

  // Every 10 Seconds
  if (!(heart_pulse % (PASSES_PER_SEC * 10)))
  {
    moving_rooms_update();
  }

  if (!(heart_pulse % MAX(1, (PASSES_PER_SEC / 2))))
  { /* EVERY half-second */
    PERF_PROF_ENTER(pr_msdp_update_, "msdp_update");
    msdp_update();
    PERF_PROF_EXIT(pr_msdp_update_);
  }

  if (!(heart_pulse % PASSES_PER_SEC))
  { /* EVERY second */
    next_tick--;
    dementia_dust_sleep_update();
    check_linkdead_players();
    travel_tickdown();
    self_buffing();
    craft_update();
    /* Process PubSub message queue automatically */
    pubsub_process_message_queue();
    /* Process Intermud3 events from the I3 thread */
    i3_process_events();
    /* Update supply order slots for all online players */
    update_supply_slots_for_all_players();
  }

  if (!(heart_pulse % (PASSES_PER_SEC * 5)))
  {
    regen_psp();
  }

  /* Autopilot vessel movement tick - every AUTOPILOT_TICK_INTERVAL pulses (0.5 sec) */
  if (!(heart_pulse % AUTOPILOT_TICK_INTERVAL))
  {
    autopilot_tick();
  }

  if (!(heart_pulse % (int)(PASSES_PER_SEC * 0.75)))
    process_walkto_actions();

  if (!(heart_pulse % (PASSES_PER_SEC * 60)))
  { // every minute
    check_auto_shutdown();
    check_auto_happy_hour();
    recharge_activated_items();
  }

  if (!(heart_pulse % PULSE_ZONE))
  {
    PERF_PROF_ENTER(pr_zone_update_, "zone_update");
    zone_update();
    PERF_PROF_EXIT(pr_zone_update_);
  }

  if (!(heart_pulse % PULSE_IDLEPWD)) /* 15 seconds */
    check_idle_passwords();

  /* this controls the rate mobiles "act" */
  if (!(heart_pulse % PULSE_MOBILE))
  {
    legendary_activity_expire();
    PERF_PROF_ENTER(pr_mob_activity_, "mobile_activity");
    mobile_activity();
    PERF_PROF_EXIT(pr_mob_activity_);
    PERF_PROF_ENTER(pr_proc_update_, "proc_update");
    proc_update();
    PERF_PROF_EXIT(pr_proc_update_);
  }

  /* this is the rate of a combat round before event-driven combat */
  if (!(heart_pulse % PULSE_VIOLENCE))
  {
    /* Next line removed as part of conversion from pulse to event-based combat */
    //    perform_violence();
    PERF_PROF_ENTER(pr_aff_update_, "affect_update");
    affect_update(); // affect updates transformed into "rounds"
    PERF_PROF_EXIT(pr_aff_update_);
    proc_d20_round(); /* for encounter code */
  }

  /*  Pulse_Luminari was built to throw in customized Luminari
   *  procedures that we want called in a similar manner as the
   *  other pulses.  The whole concept was created before I had
   *  a full grasp on the event system, otherwise it would have
   *  been implemented differently.  -Zusuk
   */
  if (!(pulse % PULSE_LUMINARI))
  { /* 5 sec */
    PERF_PROF_ENTER(pr_lum_, "pulse_luminari");
    pulse_luminari(); // limits.c
    PERF_PROF_EXIT(pr_lum_);
  }

  /* last time I checked this was every 11 seconds */
  if (!(pulse % PULSE_VERSE_INTERVAL))
  {
    pulse_bardic_performance();
  }

  /* every 300 sec show a random hint if they have it toggled */
  if (!(pulse % PULSE_HINTS))
  {
    show_hints();
  }

  /* every 6 seconds, update damage and effects over time AND update player misc()*/
  if (!(heart_pulse % (6 * PASSES_PER_SEC)))
  {
    PERF_PROF_ENTER(pr_upd_, "update_damage_and_effects_over_time");
    update_damage_and_effects_over_time();
    PERF_PROF_EXIT(pr_upd_);
    update_player_misc();
  }

  /* auction check every 30 seconds */
  if (!(heart_pulse % (30 * PASSES_PER_SEC)))
  {
    check_thirty_seconds();
  }

  /* save characters once per minute */
  if (!(heart_pulse % (60 * PASSES_PER_SEC)))
  {
    save_chars();
  }

  /* Periodic cleanup; personal hunts refresh independently on access. */
  if (!(heart_pulse % ((60 * PASSES_PER_SEC) * 60 * 2)))
  {
    create_hunts();
  }

  /* the old skool tick system! */
  if (!(heart_pulse % (SECS_PER_MUD_HOUR * PASSES_PER_SEC)))
  { /* Tick ! */
    PERF_PROF_ENTER(pr_ost_, "old skool tick");
    next_tick = SECS_PER_MUD_HOUR; /* Reset tick coundown */
    weather_and_time(1);
    check_time_triggers();
    point_update();
    check_timed_quests();
    check_diplomacy(); /* Reduce the diplomacy pause for online players */
    update_clans();    /* Update clan war timers and other periodic clan tasks */
    schedule_tick();   /* Check vessel scheduled departures */

#if !defined(CAMPAIGN_DL) && !defined(CAMPAIGN_FR)
    /* Clean up old trails once per mud hour */
    cleanup_all_trails();
#endif

    PERF_PROF_EXIT(pr_ost_);
  }

  /* Process clan investments once per mud day (24 mud hours) */
  if (!(heart_pulse % (SECS_PER_MUD_HOUR * 24 * PASSES_PER_SEC)))
  {
    process_clan_investments();
    save_clan_investments();
  }

  if (CONFIG_AUTO_SAVE && !(heart_pulse % PULSE_AUTOSAVE))
  { /* 1 minute */
    if (++mins_since_crashsave >= CONFIG_AUTOSAVE_TIME)
    {
      mins_since_crashsave = 0;

      PERF_PROF_ENTER(pr_csa_, "Crash_save_all");
      Crash_save_all();
      PERF_PROF_EXIT(pr_csa_);

      PERF_PROF_ENTER(pr_hsa_, "House_save_all");
      House_save_all();
      PERF_PROF_EXIT(pr_hsa_);
    }
    update_player_last_on();
  }

  /* 3 minute pulse for record usage */
  if (!(heart_pulse % PULSE_USAGE))
    record_usage();

  /* every 30 minutes */
  if (!(heart_pulse % PULSE_TIMESAVE))
    save_mud_time(&time_info);

#if defined(CAMPAIGN_DL)
  // assigning new crafting system harvesting nodes.
  if (!(heart_pulse % PULSE_RESET_HARVEST_MATS))
    assign_harvest_materials_to_word();
#endif

  /* Every pulse! Don't want them to stink the place up... */
  extract_pending_chars();
}

/* new code to calculate time differences, which works on systems for which
 * tv_usec is unsigned (and thus comparisons for something being < 0 fail).
 * Based on code submitted by ss@sirocco.cup.hp.com. Code to return the time
 * difference between a and b (a-b). Always returns a nonnegative value
 * (floors at 0). */
static void timediff(struct timeval *rslt, struct timeval *a, struct timeval *b)
{
  if (a->tv_sec < b->tv_sec)
    *rslt = null_time;
  else if (a->tv_sec == b->tv_sec)
  {
    if (a->tv_usec < b->tv_usec)
      *rslt = null_time;
    else
    {
      rslt->tv_sec = 0;
      rslt->tv_usec = a->tv_usec - b->tv_usec;
    }
  }
  else
  { /* a->tv_sec > b->tv_sec */
    rslt->tv_sec = a->tv_sec - b->tv_sec;
    if (a->tv_usec < b->tv_usec)
    {
      rslt->tv_usec = a->tv_usec + 1000000 - b->tv_usec;
      rslt->tv_sec--;
    }
    else
      rslt->tv_usec = a->tv_usec - b->tv_usec;
  }
}

/* Add 2 time values.  Patch sent by "d. hall" to fix 'static' usage. */
static void timeadd(struct timeval *rslt, struct timeval *a, struct timeval *b)
{
  rslt->tv_sec = a->tv_sec + b->tv_sec;
  rslt->tv_usec = a->tv_usec + b->tv_usec;

  while (rslt->tv_usec >= 1000000)
  {
    rslt->tv_usec -= 1000000;
    rslt->tv_sec++;
  }
}

static void record_usage(void)
{
  int sockets_connected = 0, sockets_playing = 0;
  struct descriptor_data *d;

  for (d = descriptor_list; d; d = d->next)
  {
    sockets_connected++;
    if (IS_PLAYING(d))
      sockets_playing++;
  }

  log("nusage: %-3d sockets connected, %-3d sockets playing", sockets_connected, sockets_playing);

#ifdef RUSAGE /* Not RUSAGE_SELF because it doesn't guarantee prototype. */
  {
    struct rusage ru;

    getrusage(RUSAGE_SELF, &ru);
    log("rusage: user time: %ld sec, system time: %ld sec, max res size: %ld", ru.ru_utime.tv_sec,
        ru.ru_stime.tv_sec, ru.ru_maxrss);
  }
#endif
}

/* Turn off echoing (specific to telnet client) */
void echo_off(struct descriptor_data *d)
{
  char off_string[] = {
      (char)IAC,
      (char)WILL,
      (char)TELOPT_ECHO,
      (char)0,
  };

  write_to_output(d, "%s", off_string);
}

/* Turn on echoing (specific to telnet client) */
void echo_on(struct descriptor_data *d)
{
  char on_string[] = {(char)IAC, (char)WONT, (char)TELOPT_ECHO, (char)0};

  write_to_output(d, "%s", on_string);
}

/* the mighty prompt string! */

/* if you want to add strings that have color codes to it, you
   have to use protocolOutput function to parse it
 * note - i just parse the whole string now, add all the color you want */
/* Read-only MUD prompt count; independent of MSDP/web HUD state. */
static bool prompt_ranged_weapon(struct obj_data *obj)
{
  int type;
  if (!obj || GET_OBJ_TYPE(obj) != ITEM_WEAPON) return false;
  type = GET_OBJ_VAL(obj, 0);
  return type >= 0 && type < NUM_WEAPON_TYPES &&
    (IS_SET(weapon_list[type].weaponFlags, WEAPON_FLAG_RANGED) ||
     IS_SET(weapon_list[type].weaponFlags, WEAPON_FLAG_THROWN) || type == WEAPON_TYPE_HOOPAK);
}
static void prompt_ammo_indicator(struct char_data *ch, char *buffer, size_t size)
{
  struct obj_data *pouch, *obj, *selected = NULL, *weapon = NULL;
  bool ranged = false, thrown = false, unlimited = false, fallback = false;
  long long quantity = 0;
  int slot, preference;
  if (!buffer || !size) return;
  *buffer = 0;
  if (!ch || IS_NPC(ch) || !(pouch = GET_EQ(ch, WEAR_AMMO_POUCH))) return;
  for (slot = 0; slot < NUM_WEARS; slot++)
    if (prompt_ranged_weapon(GET_EQ(ch, slot)))
    { ranged = true; if (!weapon) weapon = GET_EQ(ch, slot); }
  for (obj = ch->carrying; obj; obj = obj->next_content)
    if (prompt_ranged_weapon(obj))
    { ranged = true; if (!weapon) weapon = obj; }
  preference = GET_PREFERRED_AMMO(ch);
  if (THROWING(ch))
    selected = get_throwing_source(ch);
  else if (weapon && !IS_SET(weapon_list[GET_OBJ_VAL(weapon, 0)].weaponFlags, WEAPON_FLAG_THROWN))
    selected = select_ammo_in_pouch(ch, weapon);
  else
    for (obj = pouch->contains; obj; obj = obj->next_content)
    {
      if (GET_OBJ_TYPE(obj) != ITEM_MISSILE && !thrown_weapon_type(obj)) continue;
      if (GET_OBJ_TYPE(obj) == ITEM_MISSILE && !ammunition_is_unlimited(obj, weapon) &&
          ammunition_remaining(obj) <= 0) continue;
      if (thrown_weapon_type(obj)) ranged = true;
      if (!selected) selected = obj;
      if (preference > 0 && GET_OBJ_VNUM(obj) == (obj_vnum)(preference - 1))
      { selected = obj; break; }
    }
  if (!ranged) return;
  if (selected)
  {
    thrown = thrown_weapon_type(selected) != 0;
    fallback = preference > 0 && GET_OBJ_VNUM(selected) != (obj_vnum)(preference - 1);
    for (obj = pouch->contains; obj; obj = obj->next_content)
      if (GET_OBJ_TYPE(obj) == GET_OBJ_TYPE(selected) &&
          GET_OBJ_VNUM(obj) == GET_OBJ_VNUM(selected) &&
          (GET_OBJ_VNUM(selected) != NOTHING ||
           (GET_OBJ_VAL(obj, 0) == GET_OBJ_VAL(selected, 0) &&
            GET_OBJ_VAL(obj, AMMO_VAL_WEAPON_TYPE) == GET_OBJ_VAL(selected, AMMO_VAL_WEAPON_TYPE))))
      {
        quantity += GET_OBJ_TYPE(obj) == ITEM_MISSILE ? ammunition_remaining(obj) : 1;
        if (ammunition_is_unlimited(obj, weapon)) unlimited = true;
      }
  }
  if (selected && GET_OBJ_TYPE(selected) == ITEM_WEAPON && quantity == 0) quantity = 1;
  if (unlimited)
    snprintf(buffer, size, "%s:unlimited%s ", thrown ? "Thrown" : "Ammo", fallback ? "(fallback)" : "");
  else
    snprintf(buffer, size, "%s:%lld%s ", thrown ? "Thrown" : "Ammo", quantity, fallback ? "(fallback)" : "");
}

static char *make_prompt(struct descriptor_data *d)
{
  static char prompt[MAX_PROMPT_LENGTH] = {'\0'};
  int door = 0, slen = 0, i = 0;
  struct char_data *ch = NULL;
  int count = 0, prompt_size = 0;
  size_t len = 0;
  // bool found = TRUE;

  /* Note, prompt is truncated at MAX_PROMPT_LENGTH chars (structs.h) */

  ch = d->character;

  if (d->showstr_count)
  { /* # of pages to page through */
    count =
        snprintf(prompt, sizeof(prompt),
                 "\tn[ Return to continue, (q)uit, (r)efresh, (b)ack, or page number (%d/%d) ]\tn",
                 d->showstr_page, d->showstr_count);
    if (count >= 0)
      len += count;
  }
  else if (d->str)
  {                       /* for the modify-str system */
    strcpy(prompt, "] "); // strcpy: OK (for 'MAX_PROMPT_LENGTH >= 3')
    len += 3;
  } /* start building a prompt */

  else if (STATE(d) == CON_PLAYING && !IS_NPC(d->character))
  { /*PC only*/

    /* show invis level if applicable */
    if (GET_INVIS_LEV(d->character) && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "i%d ", GET_INVIS_LEV(d->character));
      if (count >= 0)
        len += count;
    }

    /* show only when below 25% (autoprompt) */
    if (PRF_FLAGGED(d->character, PRF_DISPAUTO) && len < sizeof(prompt))
    {
      struct char_data *ch = d->character;
      if (GET_HIT(ch) << 2 < GET_MAX_HIT(ch))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%d%sH%s ", GET_HIT(ch),
                         CCYEL(ch, C_NRM), CCNRM(ch, C_NRM));
        if (count >= 0)
          len += count;
      }
      if (CLASS_LEVEL(ch, CLASS_PSIONICIST) > 0 && GET_PSP(ch) << 2 < GET_MAX_PSP(ch) &&
          len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%d%sP%s ", GET_PSP(ch),
                         CCYEL(ch, C_NRM), CCNRM(ch, C_NRM));
        if (count >= 0)
          len += count;
      }
      if (GET_MOVE(ch) << 2 < GET_MAX_MOVE(ch) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%d%sV%s ", GET_MOVE(ch),
                         CCYEL(ch, C_NRM), CCNRM(ch, C_NRM));
        if (count >= 0)
          len += count;
      }

      /* autoprompt is OFF - normal prompt processing */
    }
    else
    {
      /* display hit points */
      float hit_percent = (float)GET_HIT(d->character) / (float)GET_MAX_HIT(d->character) * 100.0;

      if (PRF_FLAGGED(d->character, PRF_DISPHP) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%s%d%s/%s%d%sH%s ",
                         hit_percent >= 100  ? CCWHT(ch, C_CMP)
                         : hit_percent >= 90 ? CBGRN(ch, C_CMP)
                         : hit_percent >= 65 ? CCCYN(ch, C_CMP)
                         : hit_percent >= 25 ? CBYEL(ch, C_CMP)
                                             : CBRED(ch, C_CMP),
                         GET_HIT(d->character), CCNRM(d->character, C_NRM),
                         hit_percent >= 100  ? CCWHT(ch, C_CMP)
                         : hit_percent >= 90 ? CBGRN(ch, C_CMP)
                         : hit_percent >= 65 ? CCCYN(ch, C_CMP)
                         : hit_percent >= 25 ? CBYEL(ch, C_CMP)
                                             : CBRED(ch, C_CMP),
                         GET_MAX_HIT(d->character), CCYEL(d->character, C_NRM),
                         CCNRM(d->character, C_NRM));
        if (count >= 0)
          len += count;
      }

      /* display psp points */
      if (CLASS_LEVEL(d->character, CLASS_PSIONICIST) > 0 &&
          PRF_FLAGGED(d->character, PRF_DISPPSP) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%d/%d%sP%s ", GET_PSP(d->character),
                         GET_MAX_PSP(d->character), CCYEL(d->character, C_NRM),
                         CCNRM(d->character, C_NRM));
        if (count >= 0)
          len += count;
      }

      /* display move points */
      if (PRF_FLAGGED(d->character, PRF_DISPMOVE) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%d/%d%sV%s ", GET_MOVE(d->character),
                         GET_MAX_MOVE(d->character), CCYEL(d->character, C_NRM),
                         CCNRM(d->character, C_NRM));
        if (count >= 0)
          len += count;
      }

      /* display exp to next level */
      if (PRF_FLAGGED(d->character, PRF_DISPEXP) && len < sizeof(prompt))
      {
        count = snprintf(
            prompt + len, sizeof(prompt) - len, "%sXP:%s%ld ", CCYEL(d->character, C_NRM),
            CCNRM(d->character, C_NRM),
            (long)(level_exp(d->character, GET_LEVEL(d->character) + 1) - GET_EXP(d->character)));
        if (count >= 0)
          len += count;
      }

      /* display gold on hand */
      if (PRF_FLAGGED(d->character, PRF_DISPGOLD) && len < sizeof(prompt))
      {
        count =
            snprintf(prompt + len, sizeof(prompt) - len, "%sGold:%s%d ", CCYEL(d->character, C_NRM),
                     CCNRM(d->character, C_NRM), GET_GOLD(d->character));
        if (count >= 0)
          len += count;
      }

      /* display rooms */
      if (PRF_FLAGGED(d->character, PRF_DISPROOM) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%s%s ", world[IN_ROOM(ch)].name,
                         CCNRM(d->character, C_NRM));
        if (count >= 0)
          len += count;
        if (!IS_NPC(ch) && PRF_FLAGGED(ch, PRF_SHOWVNUMS))
        {
          count = snprintf(prompt + len, sizeof(prompt) - len, "[%5d]%s ",
                           GET_ROOM_VNUM(IN_ROOM(ch)), CCNRM(ch, C_NRM));
          if (count >= 0)
            len += count;
        }
      }

      /* display memtime */
      if (PRF_FLAGGED(d->character, PRF_DISPMEMTIME) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "PrepTime: ");
        if (count >= 0)
          len += count;
        for (i = 0; i < NUM_CLASSES; i++)
        {
          if (SPELL_PREP_QUEUE(d->character, i) && SPELL_PREP_QUEUE(d->character, i)->prep_time)
          {
            count = snprintf(prompt + len, sizeof(prompt) - len, "%d ",
                             SPELL_PREP_QUEUE(d->character, i)->prep_time);
            if (count >= 0)
              len += count;
          }
          if (INNATE_MAGIC(d->character, i) && INNATE_MAGIC(d->character, i)->prep_time)
          {
            count = snprintf(prompt + len, sizeof(prompt) - len, "%d ",
                             INNATE_MAGIC(d->character, i)->prep_time);
            if (count >= 0)
              len += count;
          }
        }
      }

      /* display available actions. */
      if (PRF_FLAGGED(d->character, PRF_DISPACTIONS) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "[%s%s%s] ",
                         (is_action_available(d->character, atSTANDARD, FALSE) ? "s" : "-"),
                         (is_action_available(d->character, atMOVE, FALSE) ? "m" : "-"),
                         (is_action_available(d->character, atSWIFT, FALSE) ? "w" : "-"));
        if (count >= 0)
          len += count;
      }

      /* display exits */
      if (PRF_FLAGGED(d->character, PRF_DISPEXITS) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%sEX:", CCYEL(d->character, C_NRM));

        int isDark = 0, seesExits = 1;

        if (IS_DARK(IN_ROOM(ch)))
          isDark = 1;

        if (isDark && !CAN_SEE_IN_DARK(ch) && !CAN_INFRA_IN_DARK(ch))
        {
          seesExits = 0;
        }
        else if (AFF_FLAGGED(ch, AFF_BLIND) && GET_LEVEL(ch) < LVL_IMMORT && !has_blindsight(ch))
        {
          seesExits = 0;
        }
        else if (ROOM_AFFECTED(ch->in_room, RAFF_FOG))
        {
          seesExits = 0;
        }
        else if (ROOM_AFFECTED(ch->in_room, RAFF_FOG_CLOUD))
        {
          seesExits = 0;
        }
        else if (ROOM_AFFECTED(ch->in_room, RAFF_SOLID_FOG))
        {
          seesExits = 0;
        }

        if (count >= 0)
          len += count;
        for (door = 0; door < DIR_COUNT; door++)
        {
          if (!EXIT(ch, door) || EXIT(ch, door)->to_room == NOWHERE)
            continue;
          if (EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED) && !CONFIG_DISP_CLOSED_DOORS)
            continue;
          if (EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) && !PRF_FLAGGED(ch, PRF_HOLYLIGHT))
            continue;
          if (!seesExits)
            continue;
          if (EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED))
            count = snprintf(prompt + len, sizeof(prompt) - len, "%s(%s)%s",
                             EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) ? CCWHT(ch, C_NRM)
                                                                     : CCRED(ch, C_NRM),
                             autoexits[door], CCCYN(ch, C_NRM));
          else if (EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN))
            count = snprintf(prompt + len, sizeof(prompt) - len, "%s%s%s", CCWHT(ch, C_NRM),
                             autoexits[door], CCCYN(ch, C_NRM));
          else
            count = snprintf(prompt + len, sizeof(prompt) - len, "%s", autoexits[door]);
          slen++;
          if (count >= 0)
            len += count;
        }
        count = snprintf(prompt + len, sizeof(prompt) - len, "%s%s ", slen ? "" : "None! ",
                         CCNRM(ch, C_NRM));
        if (count >= 0)
          len += count;
      }
      // display time
      if (PRF_FLAGGED(d->character, PRF_DISPTIME) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%sTime:%s%d%s ",
                         CCYEL(d->character, C_NRM), CCNRM(ch, C_NRM),
                         (time_info.hours % 12 == 0) ? 12 : (time_info.hours % 12),
                         (time_info.hours >= 12) ? "pm" : "am");

        if (count >= 0)
          len += count;
      }

      /* display survey rooms */
      if (PRF_FLAGGED(d->character, PRF_SURVEY_ROOMS_PROMPT) && len < sizeof(prompt))
      {
        count = snprintf(prompt + len, sizeof(prompt) - len, "%sSurvey:%s%d ",
                         CCYEL(d->character, C_NRM), CCNRM(ch, C_NRM),
                         GET_SURVEY_ROOMS(ch));
        if (count >= 0)
          len += count;
      }
    } /* end prompt itself, start extra */

    if (PRF_FLAGGED(ch, PRF_DISPAMMO) && len < sizeof(prompt))
    {
      char ammo[64];
      prompt_ammo_indicator(ch, ammo, sizeof(ammo));
      count = snprintf(prompt + len, sizeof(prompt) - len, "%s", ammo);
      if (count >= 0) len += count;
    }


    if (HAS_WAIT(d->character) && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "{wait} ");
      if (count >= 0)
        len += count;
    }

    if (PRF_FLAGGED(d->character, PRF_BUILDWALK) && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "(BUILDWALKING) ");
      if (count >= 0)
        len += count;
    }

    if (PRF_FLAGGED(d->character, PRF_AFK) && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "(AFK) ");
      if (count >= 0)
        len += count;
    }

    if (PRF_FLAGGED(d->character, PRF_RP) && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "(RP) ");
      if (count >= 0)
        len += count;
    }

    if (GET_LAST_NEWS(d->character) < newsmod && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "(news) ");
      if (count >= 0)
        len += count;
    }

    if (GET_LAST_MOTD(d->character) < motdmod && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "(motd) ");
      if (count >= 0)
        len += count;
    }

    /*
    // causing crash, no time to investigate -- gicker apr-05-2021
    if (has_mail(GET_IDNUM(d->character)) && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "(mail) ");
      if (count >= 0)
        len += count;
    }

    // causing crash, no time to investigate -- gicker apr-05-2021
    if (new_mail_alert(d->character, TRUE) && len < sizeof(prompt))
    {
      count = snprintf(prompt + len, sizeof(prompt) - len, "(mail) ");
      if (count >= 0)
        len += count;
    }
    */

    /********* Auto Diagnose Code *************/
    struct char_data *char_fighting = NULL;
    struct char_data *tank = NULL;
    int percent = 0;

    /* the prompt elements only active while fighting */
    char_fighting = FIGHTING(d->character);
    if (char_fighting && (d->character->in_room == char_fighting->in_room) &&
        GET_HIT(char_fighting) > -10 && len < sizeof(prompt))
    {
      count = sprintf(prompt + strlen(prompt), ">\tn\r\n<");
      if (count >= 0)
        len += count;

      /* TANK elements only active if... */
      if ((tank = char_fighting->char_specials.fighting) &&
          (d->character->in_room == tank->in_room) && len < sizeof(prompt))
      {
        if (count >= 0)
          len += count;

        /* tank name */
        if (len < sizeof(prompt))
          count = sprintf(prompt + strlen(prompt), "\tCT:\tn %s",
                          PERS(tank, d->character));
        if (count >= 0)
          len += count;

        if (len < sizeof(prompt))
        {
          /* tank condition */
          strlcat(prompt, " \tCTC:", sizeof(prompt));
          if (GET_MAX_HIT(tank) > 0)
            percent = (100 * GET_HIT(tank)) / GET_MAX_HIT(tank);
          else
            percent = -1;

          if (percent >= 100)
            strlcat(prompt, " \t[F050]perfect\tn", sizeof(prompt));
          else if (percent >= 90)
            strlcat(prompt, " \t[F350]excellent\tn", sizeof(prompt));
          else if (percent >= 75)
            strlcat(prompt, " \t[F450]good\tn", sizeof(prompt));
          else if (percent >= 50)
            strlcat(prompt, " \t[F550]fair\tn", sizeof(prompt));
          else if (percent >= 30)
            strlcat(prompt, " \t[F530]poor\tn", sizeof(prompt));
          else if (percent >= 15)
            strlcat(prompt, " \t[F520]bad\tn", sizeof(prompt));
          else if (percent >= 0)
            strlcat(prompt, " \t[F510]awful\tn", sizeof(prompt));
          else
            strlcat(prompt, " \t[F500]unconscious\tn", sizeof(prompt));
        }
        len += 30; // just counting the strcat's above
      } /* end tank elements */

      /* tank combat-position,  enemy name */
      if (len < sizeof(prompt))
        count =
            sprintf(prompt + strlen(prompt), " (%s)> <\tRE:\tn %s",
                    tank ? position_types[GET_POS(tank)] : " ",
                    PERS(char_fighting, d->character));
      if (count >= 0)
        len += count;

      /* enemy condition */
      if (GET_MAX_HIT(char_fighting) > 0)
        percent = (100 * GET_HIT(char_fighting)) / GET_MAX_HIT(char_fighting);
      else
        percent = -1;

      if (len < sizeof(prompt))
      {
        strlcat(prompt, " \tREC:", sizeof(prompt));
        if (percent >= 100)
          strlcat(prompt, " \t[F050]perfect\tn", sizeof(prompt));
        else if (percent >= 90)
          strlcat(prompt, " \t[F350]excellent\tn", sizeof(prompt));
        else if (percent >= 75)
          strlcat(prompt, " \t[F450]good\tn", sizeof(prompt));
        else if (percent >= 50)
          strlcat(prompt, " \t[F550]fair\tn", sizeof(prompt));
        else if (percent >= 30)
          strlcat(prompt, " \t[F530]poor\tn", sizeof(prompt));
        else if (percent >= 15)
          strlcat(prompt, " \t[F520]bad\tn", sizeof(prompt));
        else if (percent >= 0)
          strlcat(prompt, " \t[F510]awful\tn", sizeof(prompt));
        else
          strlcat(prompt, " \t[F500]unconscious\tn", sizeof(prompt));
        len += 30; // just counting the strcat's above
      }
    } // end fighting
    /*********************************/

    /* position of enemey and closing ">", also optional carrier-return */
    if (char_fighting)
    {
      if ((len < sizeof(prompt)) && !IS_NPC(d->character) &&
          !PRF_FLAGGED(d->character, PRF_COMPACT))
      {
        count =
            sprintf(prompt + strlen(prompt), " (%s)> \r\n", position_types[GET_POS(char_fighting)]);
        if (count >= 0)
          len += count;
      }
      else if (len < sizeof(prompt))
      {
        count = sprintf(prompt + strlen(prompt), " (%s)> ", position_types[GET_POS(char_fighting)]);
        if (count >= 0)
          len += count;
      }
    }

    /* if someone wants a "none" prompt we have to make sure we are clear here */
    if (is_prompt_empty(d->character))
    {
      len = 0;
      *prompt = '\0';
    }

    /* END of PC prompt */

    /* here we have our NPC prompt (switched mob, some spells, etc) */
  }
  else if (STATE(d) == CON_PLAYING && IS_NPC(d->character))
  {
    count = snprintf(prompt + len, sizeof(prompt) - len, "%sEX:", CCYEL(d->character, C_NRM));
    if (count >= 0)
      len += count;
    for (door = 0; door < DIR_COUNT; door++)
    {
      if (!EXIT(ch, door) || EXIT(ch, door)->to_room == NOWHERE)
        continue;
      if (EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED) && !CONFIG_DISP_CLOSED_DOORS)
        continue;
      if (EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) && !PRF_FLAGGED(ch, PRF_HOLYLIGHT))
        continue;
      if (EXIT_FLAGGED(EXIT(ch, door), EX_CLOSED))
      {
        if (len < sizeof(prompt))
          count = snprintf(prompt + len, sizeof(prompt) - len, "%s(%s)%s",
                           EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN) ? CCWHT(ch, C_NRM)
                                                                   : CCRED(ch, C_NRM),
                           autoexits[door], CCCYN(ch, C_NRM));
      }
      else if (EXIT_FLAGGED(EXIT(ch, door), EX_HIDDEN))
      {
        if (len < sizeof(prompt))
          count = snprintf(prompt + len, sizeof(prompt) - len, "%s%s%s", CCWHT(ch, C_NRM),
                           autoexits[door], CCCYN(ch, C_NRM));
      }
      else
      {
        if (len < sizeof(prompt))
          count = snprintf(prompt + len, sizeof(prompt) - len, "%s", autoexits[door]);
      }
      slen++;
      if (count >= 0)
        len += count;
    }
    if (len < sizeof(prompt))
      count = snprintf(prompt + len, sizeof(prompt) - len, "%s%s ", slen ? ">> " : "None! >> ",
                       CCNRM(ch, C_NRM));
    if (count >= 0)
      len += count;

    /* how did we get here again? */
  }
  else
  {
    *prompt = '\0';
    len = 0;
  }

  /* Add IAC GA */

  if (len < sizeof(prompt))
  {
    count = snprintf(prompt + len, sizeof(prompt) - len, "%c%c", (char)IAC, (char)GA);
    if (count >= 0)
    {
      len += count;
    }
  }

  prompt_size = (int)len;

  /* handy debug for prompt size our prompt has potential for some large numbers,
   * with a little experimentation I was able to approach 350 - 02/02/2013 */
  /* send_to_char(d->character, "%d", prompt_size); */

  return ((char *)ProtocolOutput(d, prompt, &prompt_size));
}

/* NOTE: 'txt' must be at most MAX_INPUT_LENGTH big. */
void write_to_q(const char *txt, struct txt_q *queue, int aliased)
{
  struct txt_block *newt;

  CREATE(newt, struct txt_block, 1);
  newt->text = strdup(txt);
  newt->aliased = aliased;

  /* queue empty? */
  if (!queue->head)
  {
    newt->next = NULL;
    queue->head = queue->tail = newt;
  }
  else
  {
    queue->tail->next = newt;
    queue->tail = newt;
    newt->next = NULL;
  }
}

/* NOTE: 'dest' must be at least MAX_INPUT_LENGTH big. */
static int get_from_q(struct txt_q *queue, char *dest, int *aliased)
{
  struct txt_block *tmp = NULL;

  /* queue empty? */
  if (!queue->head)
    return (0);

  strcpy(dest, queue->head->text); /* strcpy: OK (mutual MAX_INPUT_LENGTH) */

  *aliased = queue->head->aliased;

  tmp = queue->head;
  queue->head = queue->head->next;
  free(tmp->text);
  free(tmp);

  return (1);
}

/* Empty the queues before closing connection */
static void flush_queues(struct descriptor_data *d)
{
  if (d->large_outbuf)
  {
    /* Count how many buffers are already in the pool */
    int pool_count = 0;
    struct txt_block *tmp = bufpool;
    while (tmp)
    {
      pool_count++;
      tmp = tmp->next;
    }

    /* If we have too many buffers in the pool, free this one instead */
    if (pool_count >= 5) /* Keep max 5 buffers in pool */
    {
      if (d->large_outbuf->text)
        free(d->large_outbuf->text);
      free(d->large_outbuf);
      buf_largecount--;
    }
    else
    {
      /* Add to pool for reuse */
      d->large_outbuf->next = bufpool;
      bufpool = d->large_outbuf;
    }
  }
  while (d->input.head)
  {
    struct txt_block *tmp = d->input.head;
    d->input.head = d->input.head->next;
    free(tmp->text);
    free(tmp);
  }
}

/* Add a new string to a player's output queue. For outside use. */
size_t write_to_output(struct descriptor_data *t, const char *txt, ...)
{
  va_list args;
  size_t left;

  va_start(args, txt);
  left = vwrite_to_output(t, txt, args);
  va_end(args);

  return left;
}

/* Add a new string to a player's output queue. */
/* Queue a complete telnet packet verbatim. Formatting/color conversion can corrupt
 * structured data, and the ordinary text scratch buffer is deliberately smaller.
 * Check capacity before copying so a client never receives half a packet. */
bool write_protocol_packet(struct descriptor_data *t, const char *packet)
{
  size_t length;
  if (!t || !packet)
    return false;
  length = strlen(packet);
  if (length + 1 > LARGE_BUFSIZE)
  {
    log("SYSERR: Protocol packet exceeds descriptor output queue limit");
    return false;
  }
  /* A busy queue is normal backpressure; reported variables retry next pulse. */
  if (t->bufspace == 0 || length + t->bufptr + 1 > LARGE_BUFSIZE)
    return false;
  if ((size_t)t->bufspace <= length)
  {
    if (!t->large_outbuf)
    {
      if (bufpool)
      {
        t->large_outbuf = bufpool;
        bufpool = bufpool->next;
      }
      else
      {
        CREATE(t->large_outbuf, struct txt_block, 1);
        CREATE(t->large_outbuf->text, char, LARGE_BUFSIZE);
        buf_largecount++;
      }
      memcpy(t->large_outbuf->text, t->output, t->bufptr + 1);
      t->output = t->large_outbuf->text;
    }
    t->bufspace = LARGE_BUFSIZE - 1 - t->bufptr;
  }
  memcpy(t->output + t->bufptr, packet, length + 1);
  t->bufptr += length;
  t->bufspace -= length;
  if (t->pProtocol && t->pProtocol->WriteOOB > 0)
    --t->pProtocol->WriteOOB;
  return true;
}

/* Capture before ordinary text formatting/color conversion, preserving full
 * pages and leaving the descriptor's normal output queue/pager untouched. */
/* Native values accompany terminal fallback text; web clients never need to
 * infer fields or player identities from formatted MUD output. */
bool web_info_begin(struct char_data *ch, int variable, struct output_capture *capture)
{
  struct descriptor_data *d = ch ? ch->desc : NULL;
  if (!d || IS_NPC(ch) || !d->pProtocol || !d->pProtocol->bMSDP || d->output_capture ||
      !d->pProtocol->pVariables[variable]->bReport) return FALSE;
  capture->web_data = json_object_new_object();
  json_object_object_add(capture->web_data, "fields", json_object_new_array());
  d->output_capture = capture;
  return TRUE;
}

void web_info_field(struct char_data *ch, const char *section, const char *label, const char *format, ...)
{
  struct json_object *fields, *field;
  struct output_capture *capture = ch && ch->desc ? ch->desc->output_capture : NULL;
  char value[4096]; va_list args;
  if (!capture || !capture->web_data) return;
  if (!json_object_object_get_ex(capture->web_data, "fields", &fields) || json_object_array_length(fields) >= 512)
  { capture->truncated = TRUE; return; }
  va_start(args, format); vsnprintf(value, sizeof(value), format, args); va_end(args);
  field = json_object_new_object();
  json_object_object_add(field, "section", json_object_new_string(section));
  json_object_object_add(field, "label", json_object_new_string(label));
  json_object_object_add(field, "value", json_object_new_string(value));
  json_object_array_add(fields, field);
}

/* Present canonical command output as a visible section without maintaining a
 * second, inevitably incomplete serializer for every item type and proc. */
size_t web_info_output_mark(struct char_data *ch)
{
  struct output_capture *capture = ch && ch->desc ? ch->desc->output_capture : NULL;
  return capture ? capture->length : 0;
}

void web_info_output_section(struct char_data *ch, const char *section, size_t start)
{
  struct output_capture *capture = ch && ch->desc ? ch->desc->output_capture : NULL;
  struct json_object *fields, *field;
  if (!capture || !capture->web_data || !capture->text || start >= capture->length) return;
  if (!json_object_object_get_ex(capture->web_data, "fields", &fields) ||
      json_object_array_length(fields) >= 512)
  { capture->truncated = TRUE; return; }
  field = json_object_new_object();
  json_object_object_add(field, "section", json_object_new_string(section));
  json_object_object_add(field, "label", json_object_new_string(""));
  /* These bytes are already bounded by OUTPUT_CAPTURE_LIMIT. Do not apply the
   * shorter printf field limit to spellbooks, special abilities or proc text. */
  json_object_object_add(field, "value", json_object_new_string_len(
      capture->text + start, (int)(capture->length - start)));
  json_object_array_add(fields, field);
}

/* Use the same exact-object selector as room item links, so duplicate names
 * and color codes never change which item the lore command attempts. */
void web_info_item(struct char_data *ch, const char *section, struct obj_data *obj)
{
  struct output_capture *capture = ch && ch->desc ? ch->desc->output_capture : NULL;
  struct json_object *fields, *field;
  size_t count;
  char target[64];
  if (!obj || !capture || !capture->web_data ||
      !json_object_object_get_ex(capture->web_data, "fields", &fields)) return;
  count = json_object_array_length(fields);
  web_info_field(ch, section, "Item", "%s", object_short_description(obj));
  if (json_object_array_length(fields) != count + 1 || GET_ID(obj) <= 0) return;
  field = json_object_array_get_idx(fields, count);
  snprintf(target, sizeof(target), "}o%ld", (long)GET_ID(obj));
  json_object_object_add(field, "loreTarget", json_object_new_string(target));
}

void web_info_finish(struct char_data *ch, int variable, struct output_capture *capture, const char *topic)
{
  static unsigned long sequence;
  struct descriptor_data *d = ch->desc;
  struct json_object *fields = NULL, *players = NULL;
  char id[80];
  bool has_fields = json_object_object_get_ex(capture->web_data, "fields", &fields) && json_object_array_length(fields) > 0;
  bool has_players = json_object_object_get_ex(capture->web_data, "players", &players);
  d->output_capture = NULL;
  /* Native results are sufficient, including a valid empty who list. Do not
   * depend on terminal output being enabled by the player's score settings. */
  if (capture->length || has_fields || has_players)
  {
    snprintf(id, sizeof(id), "%ld:%lu", (long)time(NULL), ++sequence);
    json_object_object_add(capture->web_data, "id", json_object_new_string(id));
    json_object_object_add(capture->web_data, "topic", json_object_new_string(topic ? topic : ""));
    json_object_object_add(capture->web_data, "body", json_object_new_string(capture->text ? capture->text : ""));
    json_object_object_add(capture->web_data, "truncated", json_object_new_boolean(capture->truncated));
    MSDPSetString(d, variable, json_object_to_json_string_ext(capture->web_data, JSON_C_TO_STRING_PLAIN));
    d->pProtocol->pVariables[variable]->bDirty = TRUE;
    MSDPFlush(d, variable);
  }
  json_object_put(capture->web_data); free(capture->text);
}

static void capture_output_printf(struct output_capture *capture, const char *format, va_list args)
{
  va_list copy;
  int wanted;
  size_t count, required, capacity;
  char *buffer;
  va_copy(copy, args);
  wanted = vsnprintf(NULL, 0, format, copy);
  va_end(copy);
  if (wanted < 0)
  {
    capture->truncated = true;
    return;
  }
  count = MIN((size_t)wanted, OUTPUT_CAPTURE_LIMIT - capture->length);
  if (count < (size_t)wanted)
    capture->truncated = true;
  required = capture->length + count + 1;
  if (required > capture->capacity)
  {
    capacity = MIN(OUTPUT_CAPTURE_LIMIT + 1, MAX(required, MAX(256, capture->capacity * 2)));
    buffer = realloc(capture->text, capacity);
    if (!buffer)
    {
      capture->truncated = true;
      return;
    }
    capture->text = buffer;
    capture->capacity = capacity;
  }
  vsnprintf(capture->text + capture->length, count + 1, format, args);
  capture->length += count;
}

static bool send_communication_event(struct descriptor_data *t, const char *text)
{
  if (communication_output_depth <= 0 || !t->pProtocol || !t->pProtocol->bMSDP ||
      !t->pProtocol->pVariables[eMSDP_CLIENT_ID]->pValueString ||
      strcmp(t->pProtocol->pVariables[eMSDP_CLIENT_ID]->pValueString, "LuminariWebClient"))
    return false;
  struct json_object *event = json_object_new_object();
  json_object_object_add(event, "text", json_object_new_string(text));
  MSDPSendPair(t, "CHAT_MESSAGE", json_object_to_json_string_ext(event, JSON_C_TO_STRING_PLAIN));
  json_object_put(event);
  return true;
}

size_t vwrite_to_output(struct descriptor_data *t, const char *format, va_list args)
{
  const char *text_overflow = "\r\nOVERFLOW\r\n";
  static char txt[MAX_STRING_LENGTH] = {'\0'};
  size_t wantsize = 0;
  int size = 0;

  if (t->output_capture)
  {
    capture_output_printf(t->output_capture, format, args);
    return t->bufspace;
  }

  /* if we're in the overflow state already, ignore this new output */
  if (t->bufspace == 0)
    return (0);

  wantsize = size = vsnprintf(txt, sizeof(txt), format, args);

  /* this block is Kavir's protocol */
  strcpy(txt, ProtocolOutput(t, txt, (int *)&wantsize));
  size = wantsize;
  if (t->pProtocol->WriteOOB > 0)
    --t->pProtocol->WriteOOB;

  /* If exceeding the size of the buffer, truncate it for the overflow message */
  if (size < 0 || wantsize >= sizeof(txt))
  {
    size = sizeof(txt) - 1;
    strcpy(txt + size - strlen(text_overflow), text_overflow); /* strcpy: OK */
  }

  if (send_communication_event(t, txt))
    return t->bufspace;

  /* If the text is too big to fit into even a large buffer, truncate
   * the new text to make it fit.  (This will switch to the overflow
   * state automatically because t->bufspace will end up 0.) */
  if (size + t->bufptr + 1 > LARGE_BUFSIZE)
  {
    size = LARGE_BUFSIZE - t->bufptr - 1;
    txt[size] = '\0';
    buf_overflows++;
  }

  /* If we have enough space, just write to buffer and that's it! If the
   * text just barely fits, then it's switched to a large buffer instead. */
  if (t->bufspace > size)
  {
    strcpy(t->output + t->bufptr, txt); /* strcpy: OK (size checked above) */
    t->bufspace -= size;
    t->bufptr += size;
    return (t->bufspace);
  }

  buf_switches++;

  /* Check if we already have a large buffer allocated */
  if (t->large_outbuf)
  {
    /* We already have a large buffer, just use it */
    /* IMPORTANT: When reusing an existing large buffer, t->output might already
     * point to t->large_outbuf->text from a previous buffer switch. This means
     * the source and destination of the copy operation below could overlap.
     * We must handle this case carefully to avoid undefined behavior. */
  }
  else if (bufpool != NULL)
  {
    /* if the pool has a buffer in it, grab it */
    t->large_outbuf = bufpool;
    bufpool = bufpool->next;
  }
  else
  { /* else create a new one */
    CREATE(t->large_outbuf, struct txt_block, 1);
    CREATE(t->large_outbuf->text, char, LARGE_BUFSIZE);
    buf_largecount++;
  }

  /* CRITICAL FIX: Check if source and destination are the same to avoid overlap.
   * When a large buffer is reused, t->output may already point to t->large_outbuf->text,
   * causing source and destination to overlap. In this case, we don't need to copy
   * at all since the data is already in the right place.
   *
   * This fixes a critical memory corruption issue detected by Valgrind where
   * "Source and destination overlap in strcpy" was reported. */
  if (t->output != t->large_outbuf->text)
  {
    /* Source and destination are different - safe to use strcpy */
    strcpy(t->large_outbuf->text, t->output); /* strcpy: OK (no overlap) */
  }
  /* else: source and destination are the same - no copy needed, data already there */

  t->output = t->large_outbuf->text; /* make big buffer primary */
  strcat(t->output, txt);            /* strcat: OK (size checked) */

  /* set the pointer for the next write */
  t->bufptr = strlen(t->output);

  /* calculate how much space is left in the buffer */
  t->bufspace = LARGE_BUFSIZE - 1 - t->bufptr;

  return (t->bufspace);
}

static void free_bufpool(void)
{
  struct txt_block *tmp = NULL;

  while (bufpool)
  {
    tmp = bufpool->next;
    if (bufpool->text)
      free(bufpool->text);
    free(bufpool);
    bufpool = tmp;
  }
}

/*  socket handling */

/* get_bind_addr: Return a struct in_addr that should be used in our
 * call to bind().  If the user has specified a desired binding
 * address, we try to bind to it; otherwise, we bind to INADDR_ANY.
 * Note that inet_aton() is preferred over inet_addr() so we use it if
 * we can.  If neither is available, we always bind to INADDR_ANY. */
static struct in_addr *get_bind_addr()
{
  static struct in_addr bind_addr;

  /* Clear the structure */
  memset((char *)&bind_addr, 0, sizeof(bind_addr));

  /* If DLFT_IP is unspecified, use INADDR_ANY */
  if (CONFIG_DFLT_IP == NULL)
  {
    bind_addr.s_addr = htonl(INADDR_ANY);
  }
  else
  {
    /* If the parsing fails, use INADDR_ANY */
    if (!parse_ip(CONFIG_DFLT_IP, &bind_addr))
    {
      log("SYSERR: DFLT_IP of %s appears to be an invalid IP address", CONFIG_DFLT_IP);
      bind_addr.s_addr = htonl(INADDR_ANY);
    }
  }

  /* Put the address that we've finally decided on into the logs */
  if (bind_addr.s_addr == htonl(INADDR_ANY))
    log("Binding to all IP interfaces on this host.");
  else
    log("Binding only to IP address %s", inet_ntoa(bind_addr));

  return (&bind_addr);
}

#ifdef HAVE_INET_ATON

/* inet_aton's interface is the same as parse_ip's: 0 on failure, non-0 if
 * successful. */
static int parse_ip(const char *addr, struct in_addr *inaddr)
{
  return (inet_aton(addr, inaddr));
}

#elif HAVE_INET_ADDR

/* inet_addr has a different interface, so we emulate inet_aton's */
int parse_ip(const char *addr, struct in_addr *inaddr)
{
  long ip;

  if ((ip = inet_addr(addr)) == -1)
  {
    return (0);
  }
  else
  {
    inaddr->s_addr = (unsigned long)ip;
    return (1);
  }
}

#else

/* If you have neither function - sorry, you can't do specific binding. */
int parse_ip(const char *addr, struct in_addr *inaddr)
{
  log("SYSERR: warning: you're trying to set DFLT_IP but your system has no "
      "functions to parse IP addresses (how bizarre!)");
  return (0);
}
#endif /* INET_ATON and INET_ADDR */

/* Sets the kernel's send buffer size for the descriptor */
static int set_sendbuf(socket_t s)
{
#if defined(SO_SNDBUF) && !defined(CIRCLE_MACINTOSH)
  int opt = MAX_SOCK_BUF;

  if (setsockopt(s, SOL_SOCKET, SO_SNDBUF, (char *)&opt, sizeof(opt)) < 0)
  {
    perror("SYSERR: setsockopt SNDBUF");
    return (-1);
  }
#endif

  return (0);
}

/* Initialize a descriptor */
static void init_descriptor(struct descriptor_data *newd, int desc)
{
  static int last_desc = 0; /* last descriptor number */

  newd->descriptor = desc;
  newd->idle_tics = 0;
  newd->output = newd->small_outbuf;
  newd->bufspace = SMALL_BUFSIZE - 1;
  newd->login_time = time(0);
  *newd->output = '\0';
  newd->bufptr = 0;
  newd->has_prompt = 1; /* prompt is part of greetings */
  STATE(newd) = CONFIG_PROTOCOL_NEGOTIATION ? CON_GET_PROTOCOL : CON_ACCOUNT_NAME; // CON_GET_NAME;
  CREATE(newd->history, char *, HISTORY_SIZE);
  if (++last_desc == 1000)
    last_desc = 1;
  newd->desc_num = last_desc;
  newd->pProtocol = ProtocolCreate(); /* KaVir's plugin*/
  newd->events = create_list();
}

static int new_descriptor(socket_t s)
{
  socket_t desc;
  int sockets_connected = 0;
  int greetsize;
  socklen_t i;
  struct descriptor_data *newd;
  struct sockaddr_in peer;
  struct hostent *from;

  /* accept the new connection */
  i = sizeof(peer);
  if ((desc = accept(s, (struct sockaddr *)&peer, &i)) == INVALID_SOCKET)
  {
    perror("SYSERR: accept");
    return (-1);
  }
  /* keep it from blocking */
  nonblock(desc);

  /* set the send buffer size */
  if (set_sendbuf(desc) < 0)
  {
    CLOSE_SOCKET(desc);
    return (0);
  }

  /* make sure we have room for it */
  for (newd = descriptor_list; newd; newd = newd->next)
    sockets_connected++;

  if (sockets_connected >= CONFIG_MAX_PLAYING)
  {
    write_to_descriptor(desc, "Sorry, the game is full right now... please try again later!\r\n");
    CLOSE_SOCKET(desc);
    return (0);
  }
  /* create a new descriptor */
  CREATE(newd, struct descriptor_data, 1);

  /* find the sitename */
  if (CONFIG_NS_IS_SLOW ||
      !(from = gethostbyaddr((char *)&peer.sin_addr, sizeof(peer.sin_addr), AF_INET)))
  {
    /* resolution failed */
    if (!CONFIG_NS_IS_SLOW)
      perror("SYSERR: gethostbyaddr");

    /* find the numeric site address */
    strncpy(newd->host, (char *)inet_ntoa(peer.sin_addr),
            HOST_LENGTH); /* strncpy: OK (n->host:HOST_LENGTH+1) */
    *(newd->host + HOST_LENGTH) = '\0';
  }
  else
  {
    strncpy(newd->host, from->h_name, HOST_LENGTH); /* strncpy: OK (n->host:HOST_LENGTH+1) */
    *(newd->host + HOST_LENGTH) = '\0';
  }

  /* determine if the site is banned */
  if (isbanned(newd->host) == BAN_ALL)
  {
    CLOSE_SOCKET(desc);
    mudlog(CMP, LVL_STAFF, TRUE, "Connection attempt denied from [%s]", newd->host);
    free(newd);
    return (0);
  }

  /* initialize descriptor data */
  init_descriptor(newd, desc);

  /* prepend to list */
  newd->next = descriptor_list;
  descriptor_list = newd;

  if (CONFIG_PROTOCOL_NEGOTIATION)
  {
    /* Attach Event */
    NEW_EVENT(ePROTOCOLS, newd, NULL, 1.5 * PASSES_PER_SEC);
    /* KaVir's plugin*/
    write_to_output(newd, "Attempting to Detect Client, Please Wait...\r\n");
    ProtocolNegotiate(newd);
  }
  else
  {
    greetsize = strlen(GREETINGS);
    write_to_output(newd, "%s", ProtocolOutput(newd, GREETINGS, &greetsize));
  }
  return (0);
}

/* Send all of the output that we've accumulated for a player out to the
 * player's descriptor. 32 byte GARBAGE_SPACE in MAX_SOCK_BUF used for:
 *	 2 bytes: prepended \r\n
 *	14 bytes: overflow message
 *	 2 bytes: extra \r\n for non-comapct
 *      14 bytes: unused */
static int process_output(struct descriptor_data *t)
{
  char i[MAX_SOCK_BUF], *osb = i + 2;
  int result;

  /* we may need this \r\n for later -- see below */
  strcpy(i, "\r\n"); /* strcpy: OK (for 'MAX_SOCK_BUF >= 3') */

  /* now, append the 'real' output */
  strcpy(osb, t->output); /* strcpy: OK (t->output:LARGE_BUFSIZE < osb:MAX_SOCK_BUF-2) */

  // color code fix attempt -zusuk
  // parse_at(osb);

  /* if we're in the overflow state, notify the user */
  /* Ornir attempt to remove blank lines */
  /*if (t->bufspace == 0 && !t->pProtocol->WriteOOB){
    strcat(osb, "**OVERFLOW**\r\n"); // strcpy: OK (osb:MAX_SOCK_BUF-2 reserves space)
  }
  else*/
  if (t->bufspace == 0)
  {
    strcat(osb, "**OVERFLOW**");
  }

  /* add the extra CRLF if the person isn't in compact mode */
  if (STATE(t) == CON_PLAYING && t->character && !IS_NPC(t->character) &&
      !PRF_FLAGGED(t->character, PRF_COMPACT))
  {
    if (!t->pProtocol->WriteOOB)
      strcat(osb, "\r\n"); /* strcpy: OK (osb:MAX_SOCK_BUF-2 reserves space) */
  }

  if (!t->pProtocol->WriteOOB) /* add a prompt */
    strcat(i, make_prompt(t)); /* strcpy: OK (i:MAX_SOCK_BUF reserves space) */

  /* now, send the output.  If this is an 'interruption', use the prepended
   * CRLF, otherwise send the straight output sans CRLF. */
  if (t->has_prompt && !t->pProtocol->WriteOOB)
  {
    t->has_prompt = FALSE;
    result = write_to_descriptor(t->descriptor, i);
    if (result >= 2)
      result -= 2;
  }
  else
    result = write_to_descriptor(t->descriptor, osb);

  if (result < 0)
  { /* Oops, fatal error. Bye! */
    return (-1);
  }
  else if (result == 0) /* Socket buffer full. Try later. */
    return (0);

  /* Handle snooping: prepend "% " and send to snooper. */
  if (t->snoop_by)
    write_to_output(t->snoop_by, "%% %*s%%%%", result, t->output);

  /* The common case: all saved output was handed off to the kernel buffer. */
  if (result >= t->bufptr)
  {
    /* If we were using a large buffer, put the large buffer on the buffer pool
     * and switch back to the small one. */
    if (t->large_outbuf)
    {
      /* Count how many buffers are already in the pool */
      int pool_count = 0;
      struct txt_block *tmp = bufpool;
      while (tmp)
      {
        pool_count++;
        tmp = tmp->next;
      }

      /* If we have too many buffers in the pool, free this one instead */
      if (pool_count >= 5) /* Keep max 5 buffers in pool */
      {
        if (t->large_outbuf->text)
          free(t->large_outbuf->text);
        free(t->large_outbuf);
        buf_largecount--;
      }
      else
      {
        /* Add to pool for reuse */
        t->large_outbuf->next = bufpool;
        bufpool = t->large_outbuf;
      }
      t->large_outbuf = NULL;
      t->output = t->small_outbuf;
    }
    /* reset total bufspace back to that of a small buffer */
    t->bufspace = SMALL_BUFSIZE - 1;
    t->bufptr = 0;
    *(t->output) = '\0';

    /* If the overflow message or prompt were partially written, try to save
     * them. There will be enough space for them if this is true.  'result'
     * is effectively unsigned here anyway. */
    if ((unsigned int)result < strlen(osb))
    {
      size_t savetextlen = strlen(osb + result);

      strcat(t->output, osb + result);
      t->bufptr -= savetextlen;
      t->bufspace += savetextlen;
    }
  }
  else
  {
    /* Not all data in buffer sent.  result < output buffersize. */
    memmove(t->output, t->output + result, t->bufptr - result + 1);
    t->bufptr -= result;
    t->bufspace += result;
  }
  return (result);
}

/* perform_socket_write: takes a descriptor, a pointer to text, and a
 * text length, and tries once to send that text to the OS.  This is
 * where we stuff all the platform-dependent stuff that used to be
 * ugly #ifdef's in write_to_descriptor(). This function must return:
 * -1  If a fatal error was encountered in writing to the descriptor.
 *  0  If a transient failure was encountered (e.g. socket buffer full).
 * >0  To indicate the number of bytes successfully written, possibly
 *     fewer than the number the caller requested be written.
 * Right now there are two versions of this function: one for Windows,
 * and one for all other platforms. */

#if defined(CIRCLE_WINDOWS)

ssize_t perform_socket_write(socket_t desc, const char *txt, size_t length)
{
  ssize_t result;

  result = send(desc, txt, length, 0);

  if (result > 0)
  {
    /* Write was successful */
    return (result);
  }

  if (result == 0)
  {
    /* This should never happen! */
    log("SYSERR: Huh??  write() returned 0???  Please report this!");
    return (-1);
  }

  /* result < 0: An error was encountered. */

  /* Transient error? */
  if (WSAGetLastError() == WSAEWOULDBLOCK || WSAGetLastError() == WSAEINTR)
    return (0);

  /* Must be a fatal error. */
  return (-1);
}

#else

#if defined(CIRCLE_ACORN)
#define write socketwrite
#endif

/* perform_socket_write for all Non-Windows platforms */
static ssize_t perform_socket_write(socket_t desc, const char *txt, size_t length)
{
  ssize_t result;

  result = write(desc, txt, length);

  if (result > 0)
  {
    /* Write was successful. */
    return (result);
  }

  if (result == 0)
  {
    /* This should never happen! */
    log("SYSERR: Huh??  write() returned 0???  Please report this!");
    return (-1);
  }

  /* result < 0, so an error was encountered - is it transient? Unfortunately,
   * different systems use different constants to indicate this. */

#ifdef EAGAIN /* POSIX */
  if (errno == EAGAIN)
    return (0);
#endif

#ifdef EWOULDBLOCK /* BSD */
  if (errno == EWOULDBLOCK)
    return (0);
#endif

#ifdef EDEADLK /* Macintosh */
  if (errno == EDEADLK)
    return (0);
#endif

  /* Looks like the error was fatal.  Too bad. */
  return (-1);
}
#endif /* CIRCLE_WINDOWS */

/* write_to_descriptor takes a descriptor, and text to write to the descriptor.
 * It keeps calling the system-level write() until all the text has been
 * delivered to the OS, or until an error is encountered. Returns:
 * >=0  If all is well and good.
 *  -1  If an error was encountered, so that the player should be cut off. */
int write_to_descriptor(socket_t desc, const char *txt)
{
  ssize_t bytes_written;
  size_t total = strlen(txt), write_total = 0;

  while (total > 0)
  {
    bytes_written = perform_socket_write(desc, txt, total);

    if (bytes_written < 0)
    {
      /* Fatal error.  Disconnect the player. */
      perror("SYSERR: Write to socket");
      return (-1);
    }
    else if (bytes_written == 0)
    {
      /* Temporary failure -- socket buffer full. */
      return (write_total);
    }
    else
    {
      txt += bytes_written;
      total -= bytes_written;
      write_total += bytes_written;
    }
  }

  return (write_total);
}

/* Same information about perform_socket_write applies here. I like
 * standards, there are so many of them. -gg 6/30/98 */
static ssize_t perform_socket_read(socket_t desc, char *read_point, size_t space_left)
{
  ssize_t ret;

#if defined(CIRCLE_ACORN)
  ret = recv(desc, read_point, space_left, MSG_DONTWAIT);
#elif defined(CIRCLE_WINDOWS)
  ret = recv(desc, read_point, space_left, 0);
#else
  ret = read(desc, read_point, space_left);
#endif

  /* Read was successful. */
  if (ret > 0)
    return (ret);

  /* read() returned 0, meaning we got an EOF. */
  if (ret == 0)
  {
    log("WARNING: EOF on socket read (connection broken by peer)");
    return (-1);
  }

  /* Read returned a value < 0: there was an error. */
#if defined(CIRCLE_WINDOWS) /* Windows */
  if (WSAGetLastError() == WSAEWOULDBLOCK || WSAGetLastError() == WSAEINTR)
    return (0);
#else

#ifdef EINTR /* Interrupted system call - various platforms */
  if (errno == EINTR)
    return (0);
#endif

#ifdef EAGAIN /* POSIX */
  if (errno == EAGAIN)
    return (0);
#endif

#ifdef EWOULDBLOCK /* BSD */
  if (errno == EWOULDBLOCK)
    return (0);
#endif             /* EWOULDBLOCK */

#ifdef EDEADLK /* Macintosh */
  if (errno == EDEADLK)
    return (0);
#endif

#ifdef ECONNRESET
  if (errno == ECONNRESET)
    return (-1);
#endif

#endif /* CIRCLE_WINDOWS */

  /* We don't know what happened, cut them off. This qualifies for
   * a SYSERR because we have no idea what happened at this point.*/
  perror("SYSERR: perform_socket_read: about to lose connection");
  return (-1);
}

/* ASSUMPTION: There will be no newlines in the raw input buffer when this
 * function is called.  We must maintain that before returning.
 *
 * Ever wonder why 'tmp' had '+8' on it?  The crusty old code could write
 * MAX_INPUT_LENGTH+1 bytes to 'tmp' if there was a '$' as the final character
 * in the input buffer.  This would also cause 'space_left' to drop to -1,
 * which wasn't very happy in an unsigned variable.  Argh. So to fix the
 * above, 'tmp' lost the '+8' since it doesn't need it and the code has been
 * changed to reserve space by accepting one less character. (Do you really
 * need 256 characters on a line?) -gg 1/21/2000 */
static int process_input(struct descriptor_data *t)
{
  int buf_length = 0, failed_subst = 0;
  ssize_t bytes_read = 0;
  size_t space_left = 0;
  char *ptr = NULL, *read_point = NULL, *write_point = NULL, *nl_pos = NULL;
  char tmp[MAX_INPUT_LENGTH] = {'\0'};
  static char read_buf[MAX_PROTOCOL_BUFFER] = {'\0'}; /* KaVir's plugin */

  /* first, find the point where we left off reading data */
  buf_length = strlen(t->inbuf);
  read_point = t->inbuf + buf_length;
  space_left = MAX_RAW_INPUT_LENGTH - buf_length - 1;

  do
  {
    if (space_left <= 0)
    {
      log("WARNING: process_input: about to close connection: input overflow");
      return (-1);
    }

    /* Read # of "bytes_read" from socket, and if we have something, mark the
     * sizeof data in the read_buf array as NULL */
    if ((bytes_read = perform_socket_read(t->descriptor, read_buf, space_left)) > 0)
      read_buf[bytes_read] = '\0';

    /* Since we have received at least 1 byte of data from the socket, lets run
     * it through ProtocolInput() and rip out anything that is Out Of Band */
    if (bytes_read > 0)
      bytes_read = ProtocolInput(t, read_buf, bytes_read, t->inbuf);

    if (bytes_read < 0) /* Error, disconnect them. */
      return (-1);
    else if (bytes_read == 0) /* Just blocking, no problems. */
      return (0);

    /* at this point, we know we got some data from the read */
    *(read_point + bytes_read) = '\0'; /* terminate the string */

    /* search for a newline in the data we just read */
    for (ptr = read_point; *ptr && !nl_pos; ptr++)
      if (ISNEWL(*ptr))
        nl_pos = ptr;

    read_point += bytes_read;
    space_left -= bytes_read;

    /* on some systems such as AIX, POSIX-standard nonblocking I/O is broken,
     * causing the MUD to hang when it encounters input not terminated by a
     * newline.  This was causing hangs at the Password: prompt, for example.
     * I attempt to compensate by always returning after the _first_ read, instead
     * of looping forever until a read returns -1.  This simulates non-blocking
     * I/O because the result is we never call read unless we know from select()
     * that data is ready (process_input is only called if select indicates that
     * this descriptor is in the read set).  JE 2/23/95. */
#if !defined(POSIX_NONBLOCK_BROKEN)
  } while (nl_pos == NULL);
#else
  } while (0);

  if (nl_pos == NULL)
    return (0);
#endif /* POSIX_NONBLOCK_BROKEN */

  /* okay, at this point we have at least one newline in the string; now we
   * can copy the formatted data to a new array for further processing. */

  read_point = t->inbuf;

  while (nl_pos != NULL)
  {
    write_point = tmp;
    space_left = MAX_INPUT_LENGTH - 1;

    /* The '> 1' reserves room for a '$ => $$' expansion. */
    for (ptr = read_point; (space_left > 1) && (ptr < nl_pos); ptr++)
    {
      if (*ptr == '\b' || *ptr == 127)
      { /* handle backspacing or delete key */
        if (write_point > tmp)
        {
          if (*(--write_point) == '$')
          {
            write_point--;
            space_left += 2;
          }
          else
            space_left++;
        }
      }
      else if (isascii(*ptr) && isprint(*ptr))
      {
        if ((*(write_point++) = *ptr) == '$')
        {                         /* copy one character */
          *(write_point++) = '$'; /* if it's a $, double it */
          space_left -= 2;
        }
        else
          space_left--;
      }
    }

    *write_point = '\0';

    if ((space_left <= 0) && (ptr < nl_pos))
    {
      char buffer[MAX_INPUT_LENGTH + 64];

      snprintf(buffer, sizeof(buffer), "Line too long.  Truncated to:\r\n%s\r\n", tmp);
      if (write_to_descriptor(t->descriptor, buffer) < 0)
        return (-1);
    }
    if (t->snoop_by)
      write_to_output(t->snoop_by, "%% %s\r\n", tmp);
    failed_subst = 0;

    if (*tmp == '!' && !(*(tmp + 1))) /* Redo last command. */
      strcpy(tmp, t->last_input);     /* strcpy: OK (by mutual MAX_INPUT_LENGTH) */
    else if (*tmp == '!' && *(tmp + 1))
    {
      char *commandln = (tmp + 1);
      int starting_pos = t->history_pos,
          cnt = (t->history_pos == 0 ? HISTORY_SIZE - 1 : t->history_pos - 1);

      skip_spaces(&commandln);
      for (; cnt != starting_pos; cnt--)
      {
        if (t->history[cnt] && is_abbrev(commandln, t->history[cnt]))
        {
          strcpy(tmp, t->history[cnt]); /* strcpy: OK (by mutual MAX_INPUT_LENGTH) */
          strcpy(t->last_input, tmp);   /* strcpy: OK (by mutual MAX_INPUT_LENGTH) */
          write_to_output(t, "%s\r\n", tmp);
          break;
        }
        if (cnt == 0) /* At top, loop to bottom. */
          cnt = HISTORY_SIZE;
      }
    }
    else if (*tmp == '^')
    {
      if (!(failed_subst = perform_subst(t, t->last_input, tmp)))
        strcpy(t->last_input, tmp); /* strcpy: OK (by mutual MAX_INPUT_LENGTH) */
    }
    else
    {
      strcpy(t->last_input, tmp); /* strcpy: OK (by mutual MAX_INPUT_LENGTH) */
      if (t->history[t->history_pos])
        free(t->history[t->history_pos]);       /* Clear the old line. */
      t->history[t->history_pos] = strdup(tmp); /* Save the new. */
      if (++t->history_pos >= HISTORY_SIZE)     /* Wrap to top. */
        t->history_pos = 0;
    }

    /* The '--' command flushes the queue. */
    if ((*tmp == '-') && (*(tmp + 1) == '-') && !(*(tmp + 2)))
    {
      write_to_output(t, "All queued commands cancelled.\r\n");
      flush_queues(t);  /* Flush the command queue */
      failed_subst = 1; /* Allow the read point to be moved, but don't add to queue */
    }

    if (!failed_subst)
      write_to_q(tmp, &t->input, 0);

    /* find the end of this line */
    while (ISNEWL(*nl_pos))
      nl_pos++;

    /* see if there's another newline in the input buffer */
    read_point = ptr = nl_pos;
    for (nl_pos = NULL; *ptr && !nl_pos; ptr++)
      if (ISNEWL(*ptr))
        nl_pos = ptr;
  }

  /* now move the rest of the buffer up to the beginning for the next pass */
  write_point = t->inbuf;
  while (*read_point)
    *(write_point++) = *(read_point++);
  *write_point = '\0';

  return (1);
}

/* Perform substitution for the '^..^' csh-esque syntax orig is the orig string,
 * i.e. the one being modified.  subst contains the substition string, i.e.
 * "^telm^tell" */
static int perform_subst(struct descriptor_data *t, char *orig, char *subst)
{
  char newsub[MAX_INPUT_LENGTH + 5];

  char *first, *second, *strpos;

  /* First is the position of the beginning of the first string (the one to be
   * replaced. */
  first = subst + 1;

  /* now find the second '^' */
  if (!(second = strchr(first, '^')))
  {
    write_to_output(t, "Invalid substitution.\r\n");
    return (1);
  }
  /* terminate "first" at the position of the '^' and make 'second' point
   * to the beginning of the second string */
  *(second++) = '\0';

  /* now, see if the contents of the first string appear in the original */
  if (!(strpos = strstr(orig, first)))
  {
    write_to_output(t, "Invalid substitution.\r\n");
    return (1);
  }
  /* now, we construct the new string for output. */

  /* first, everything in the original, up to the string to be replaced */
  strncpy(newsub, orig,
          strpos - orig); /* strncpy: OK (newsub:MAX_INPUT_LENGTH+5 > orig:MAX_INPUT_LENGTH) */
  newsub[strpos - orig] = '\0';

  /* now, the replacement string */
  strncat(newsub, second, MAX_INPUT_LENGTH - strlen(newsub) - 1); /* strncpy: OK */

  /* now, if there's anything left in the original after the string to
   * replaced, copy that too. */
  if (((strpos - orig) + strlen(first)) < strlen(orig))
    strncat(newsub, strpos + strlen(first),
            MAX_INPUT_LENGTH - strlen(newsub) - 1); /* strncpy: OK */

  /* terminate the string in case of an overflow from strncat */
  newsub[MAX_INPUT_LENGTH - 1] = '\0';
  strcpy(subst, newsub); /* strcpy: OK (by mutual MAX_INPUT_LENGTH) */

  return (0);
}

static void extract_linkdead_player(struct char_data *ch)
{
  if (!ch || IS_NPC(ch) || ch->desc)
    return;

  if (PLR_FLAGGED(ch, PLR_NOTDEADYET))
    return;

  if (!return_all_eidolon_gear(ch)) return;

  mudlog(CMP, LVL_STAFF, TRUE, "%s linkdead for 5 minutes; saving and extracting.",
         GET_NAME(ch));

  if (IN_ROOM(ch) != NOWHERE)
  {
    if (FIGHTING(ch))
    {
      stop_fighting(FIGHTING(ch));
      stop_fighting(ch);
    }
    act("$n fades away after being linkdead too long.", TRUE, ch, 0, 0, TO_ROOM);
  }
  /* Keep the real room through the final save and extraction. */
  if (IN_ROOM(ch) == NOWHERE)
    char_to_room(ch, 3);

  cleanup_supply_slots(ch);
  save_char_pets(ch);
  dismiss_all_followers(ch);
  save_char(ch, 0);
  if (!Crash_rentsave(ch, 0))
    return;
  add_llog_entry(ch, LAST_IDLEOUT);
  extract_char(ch);
}

static void check_linkdead_players(void)
{
  struct char_data *ch, *next_ch;
  time_t now = time(0);

  for (ch = character_list; ch; ch = next_ch)
  {
    next_ch = ch->next;

    if (IS_NPC(ch) || ch->desc)
      continue;

    if (!ch->char_specials.linkdead_at)
      continue;

    if ((now - ch->char_specials.linkdead_at) >= LINKDEAD_TIMEOUT)
      extract_linkdead_player(ch);
  }
}

void close_socket(struct descriptor_data *d)
{
  if (d->character) {
    legendary_effects_cancel(d->character);
    epic_destiny_effects_cancel(d->character);
  }
  struct descriptor_data *temp;
  int keep_desc_for_save = FALSE;

  REMOVE_FROM_LIST(d, descriptor_list, next);
  CLOSE_SOCKET(d->descriptor);
  flush_queues(d);

  /* Forget snooping */
  if (d->snooping)
    d->snooping->snoop_by = NULL;

  if (d->snoop_by)
  {
    write_to_output(d->snoop_by, "Your victim is no longer among us.\r\n");
    d->snoop_by->snooping = NULL;
  }

  if (d->character)
  {
    //    if (GET_HOST(d->character))
    //      free(GET_HOST(d->character));

    /* save_char() persists protocol preferences from ch->desc; keep it through linkdead saves. */
    if (!IS_NPC(d->character) && (IS_PLAYING(d) || STATE(d) == CON_DISCONNECT))
      keep_desc_for_save = TRUE;
    else
    {
      /* If we're switched, this resets the mobile taken. */
      d->character->desc = NULL;
    }

    /* Plug memory leak, from Eric Green. */
    if (!IS_NPC(d->character) && PLR_FLAGGED(d->character, PLR_MAILING) && d->str)
    {
      if (*(d->str))
        free(*(d->str));
      free(d->str);
      d->str = NULL;
    }
    else if (d->backstr && !IS_NPC(d->character) && !PLR_FLAGGED(d->character, PLR_WRITING))
    {
      free(d->backstr); /* editing description ... not olc */
      d->backstr = NULL;
    }

    add_llog_entry(d->character, LAST_DISCONNECT);

    if (IS_PLAYING(d) || STATE(d) == CON_DISCONNECT)
    {
      struct char_data *link_challenged = d->original ? d->original : d->character;

      /* We are guaranteed to have a person. */
      act("$n has lost $s link.", TRUE, link_challenged, 0, 0, TO_ROOM);

      /* Clean up supply order slots before saving */
      if (link_challenged)
      {
        if (link_challenged->trade)
          cancel_trade(link_challenged, "Trade canceled because someone lost link.\r\n");
        clear_trade_invites(link_challenged, "Trade request canceled because someone lost link.\r\n");
        cleanup_supply_slots(link_challenged);
        link_challenged->char_specials.timer = 0;
        link_challenged->char_specials.linkdead_at = time(0);
      }

      save_char(link_challenged, 0);
      mudlog(NRM, MAX(LVL_IMMORT, GET_INVIS_LEV(link_challenged)), TRUE, "Closing link to: %s.",
             GET_NAME(link_challenged));
    }
    else
    {
      mudlog(CMP, LVL_IMMORT, TRUE, "Losing player: %s.",
             GET_NAME(d->character) ? GET_NAME(d->character) : "<null>");
      free_char(d->character);
    }

    if (keep_desc_for_save && d->character)
      d->character->desc = NULL;
  }
  else
    mudlog(CMP, LVL_IMMORT, TRUE, "Losing descriptor without char.");

  /* JE 2/22/95 -- part of my unending quest to make switch stable */
  if (d->original && d->original->desc)
    d->original->desc = NULL;

  /* Clear the command history. */
  if (d->history)
  {
    int cnt;
    for (cnt = 0; cnt < HISTORY_SIZE; cnt++)
      if (d->history[cnt])
        free(d->history[cnt]);
    free(d->history);
  }

  if (d->showstr_head)
    free(d->showstr_head);
  if (d->showstr_count)
    free(d->showstr_vector);

  /* KaVir's plugin*/
  ProtocolDestroy(d->pProtocol);

  /* Mud Events */
  if (d->events != NULL)
  {
    if (d->events->iSize > 0)
    {
      struct event *pEvent;

      /* Use safe iteration - get first item directly to avoid iterator issues */
      while (d->events->iSize > 0 && d->events->pFirstItem)
      {
        pEvent = (struct event *)d->events->pFirstItem->pContent;
        event_cancel(pEvent);
      }
    }
    free_list(d->events);
    d->events = NULL;
  }

  /*. Kill any OLC stuff .*/
  switch (d->connected)
  {
  case CON_OEDIT:
  case CON_IEDIT:
  case CON_REDIT:
  case CON_ZEDIT:
  case CON_MEDIT:
  case CON_SEDIT:
  case CON_TEDIT:
  case CON_TRIGEDIT:
  case CON_AEDIT:
  case CON_HEDIT:
  case CON_QEDIT:
  case CON_HLQEDIT:
  case CON_STUDY:
  case CON_MSGEDIT:
    cleanup_olc(d, CLEANUP_ALL);
    break;
  default:
    break;
  }

  //  if (d->host)
  //    free(d->host);

  /* Free account data if present */
  if (d->account)
  {
    int i;
    if (d->account->name)
    {
      free(d->account->name);
      d->account->name = NULL;
    }
    if (d->account->email)
    {
      free(d->account->email);
      d->account->email = NULL;
    }
    for (i = 0; i < MAX_CHARS_PER_ACCOUNT; i++)
    {
      if (d->account->character_names[i])
      {
        free(d->account->character_names[i]);
        d->account->character_names[i] = NULL;
      }
    }
    free(d->account);
    d->account = NULL;
  }

  free(d);
}

static void check_idle_passwords(void)
{
  struct descriptor_data *d, *next_d;

  for (d = descriptor_list; d; d = next_d)
  {
    next_d = d->next;
    if (STATE(d) != CON_PASSWORD && STATE(d) != CON_ACCOUNT_NAME) // CON_GET_NAME)
      continue;
    if (!d->idle_tics)
    {
      d->idle_tics++;
      continue;
    }
    else
    {
      // echo_on(d);
      ProtocolNoEcho(d, false);
      write_to_output(d, "\r\nTimed out... goodbye.\r\n");
      STATE(d) = CON_CLOSE;
    }
  }
}

/* I tried to universally convert Circle over to POSIX compliance, but
 * alas, some systems are still straggling behind and don't have all the
 * appropriate defines.  In particular, NeXT 2.x defines O_NDELAY but not
 * O_NONBLOCK.  Krusty old NeXT machines!  (Thanks to Michael Jones for
 * this and various other NeXT fixes.) */

#if defined(CIRCLE_WINDOWS)

void nonblock(socket_t s)
{
  unsigned long val = 1;
  ioctlsocket(s, FIONBIO, &val);
}

#elif defined(CIRCLE_AMIGA)

void nonblock(socket_t s)
{
  long val = 1;
  IoctlSocket(s, FIONBIO, &val);
}

#elif defined(CIRCLE_ACORN)

  void nonblock(socket_t s)
  {
    int val = 1;
    socket_ioctl(s, FIONBIO, &val);
  }

#elif defined(CIRCLE_VMS)

  void nonblock(socket_t s)
  {
    int val = 1;

    if (ioctl(s, FIONBIO, &val) < 0)
    {
      perror("SYSERR: Fatal error executing nonblock (comm.c)");
      exit(1);
    }
  }

#elif defined(CIRCLE_UNIX) || defined(CIRCLE_OS2) || defined(CIRCLE_MACINTOSH)

#ifndef O_NONBLOCK
#define O_NONBLOCK O_NDELAY
#endif

  static void nonblock(socket_t s)
  {
    int flags;

    flags = fcntl(s, F_GETFL, 0);
    flags |= O_NONBLOCK;
    if (fcntl(s, F_SETFL, flags) < 0)
    {
      perror("SYSERR: Fatal error executing nonblock (comm.c)");
      exit(1);
    }
  }
#endif /* CIRCLE_UNIX || CIRCLE_OS2 || CIRCLE_MACINTOSH */

/*  signal-handling functions (formerly signals.c).  UNIX only. */
#if defined(CIRCLE_UNIX) || defined(CIRCLE_MACINTOSH)

static RETSIGTYPE reread_wizlists(int sig)
{
  reread_wizlist = TRUE;
}

/* Orphaned right now in place of Webster ...
static RETSIGTYPE unrestrict_game(int sig)
{
  emergency_unban = TRUE;
}
 */

static RETSIGTYPE websterlink(int sig)
{
  webster_file_ready = TRUE;
}

#ifdef CIRCLE_UNIX

/* clean up our zombie kids to avoid defunct processes */
static RETSIGTYPE reap(int sig)
{
  while (waitpid(-1, NULL, WNOHANG) > 0)
    ;

  my_signal(SIGCHLD, reap);
}

/* Dying anyway... */
static RETSIGTYPE checkpointing(int sig)
{
#ifndef MEMORY_DEBUG
  if (!tics_passed)
  {
    log("SYSERR: CHECKPOINT shutdown: tics not updated. (Infinite loop suspected)");
    abort();
  }
  else
    tics_passed = 0;
#endif
}

/* Dying anyway... */
/* Global flag to signal that shutdown was requested by signal handler.
 * When set to 1, the main game loop will exit gracefully, allowing
 * proper cleanup of all allocated memory (rooms, objects, characters, etc.) */
/* Variable moved to top of file with other globals */

static RETSIGTYPE hupsig(int sig)
{
  /* Beginner's Note: Signal handlers should do minimal work to avoid race conditions.
   * We just set a flag here that the main game loop checks. This ensures all
   * cleanup code in destroy_db() runs before exit, preventing memory leaks.
   *
   * The 'volatile sig_atomic_t' type ensures the variable can be safely
   * modified in a signal handler and read in the main program. */
  log("SYSERR: Received SIGHUP, SIGINT, or SIGTERM [%d].  Initiating graceful shutdown...", sig);
  shutdown_requested = 1; /* Set flag for main loop to check */

  /* Do NOT call exit() here! That would skip all cleanup code and leak memory.
   * The main game loop will detect shutdown_requested and exit cleanly. */
}

#endif /* CIRCLE_UNIX */

/* This is an implementation of signal() using sigaction() for portability.
 * (sigaction() is POSIX; signal() is not.)  Taken from Stevens' _Advanced
 * Programming in the UNIX Environment_.  We are specifying that all system
 * calls _not_ be automatically restarted for uniformity, because BSD systems
 * do not restart select(), even if SA_RESTART is used.
 * Note that NeXT 2.x is not POSIX and does not have sigaction; therefore,
 * I just define it to be the old signal.  If your system doesn't have
 * sigaction either, you can use the same fix.
 * SunOS Release 4.0.2 (sun386) needs this too, according to Tim Aldric. */

#ifndef POSIX
#define my_signal(signo, func) signal(signo, func)
#else

static sigfunc *my_signal(int signo, sigfunc *func)
{
  struct sigaction sact, oact;

  sact.sa_handler = func;
  sigemptyset(&sact.sa_mask);
  sact.sa_flags = 0;
#ifdef SA_INTERRUPT
  sact.sa_flags |= SA_INTERRUPT; /* SunOS */
#endif

  if (sigaction(signo, &sact, &oact) < 0)
    return (SIG_ERR);

  return (oact.sa_handler);
}
#endif /* POSIX */

static void signal_setup(void)
{
#ifndef CIRCLE_MACINTOSH
  struct itimerval itime;
  struct timeval interval;

  /* user signal 1: reread wizlists.  Used by autowiz system. */
  my_signal(SIGUSR1, reread_wizlists);

  /* user signal 2: unrestrict game.  Used for emergencies if you lock
   * yourself out of the MUD somehow. */
  my_signal(SIGUSR2, websterlink);

  /* set up the deadlock-protection so that the MUD aborts itself if it gets
   * caught in an infinite loop for more than 3 minutes. */
  interval.tv_sec = 180;
  interval.tv_usec = 0;
  itime.it_interval = interval;
  itime.it_value = interval;
  if (my_signal(SIGVTALRM, checkpointing) != SIG_ERR)
  {
    if (setitimer(ITIMER_VIRTUAL, &itime, NULL) < 0)
      log("SYSERR: Unable to start checkpoint timer: %s", strerror(errno));
  }
  else
    log("SYSERR: Unable to install checkpoint signal handler: %s", strerror(errno));

  /* just to be on the safe side: */
  my_signal(SIGHUP, hupsig);
  my_signal(SIGCHLD, reap);
#endif /* CIRCLE_MACINTOSH */
  my_signal(SIGINT, hupsig);
  my_signal(SIGTERM, hupsig);
  my_signal(SIGPIPE, SIG_IGN);
  my_signal(SIGALRM, SIG_IGN);
}

#endif /* CIRCLE_UNIX || CIRCLE_MACINTOSH */

/* Public routines for system-to-player-communication. */
void game_info(const char *format, ...)
{
  struct descriptor_data *i;
  va_list args;
  char messg[MAX_STRING_LENGTH] = {'\0'};
  if (format == NULL)
    return;
  snprintf(messg, sizeof(messg), "\tcInfo: \ty");
  for (i = descriptor_list; i; i = i->next)
  {
    if (STATE(i) != CON_PLAYING)
      continue;
    if (!(i->character))
      continue;

    write_to_output(i, "%s", messg);
    va_start(args, format);
    vwrite_to_output(i, format, args);
    va_end(args);
    write_to_output(i, "\tn\r\n");
  }
}

size_t send_to_char(struct char_data *ch, const char *messg, ...)
{
  if (ch->desc && messg && *messg)
  {
    size_t left;
    va_list args;

    va_start(args, messg);
    left = vwrite_to_output(ch->desc, messg, args);
    va_end(args);
    return left;
  }
  return 0;
}

/* given broadcaster, send a message to every player that can see the broadcaster */
void send_to_mud(struct char_data *broadcaster, char *message)
{
  if (!message)
    return;

  struct descriptor_data *i;

  for (i = descriptor_list; i; i = i->next)
  {
    if (!i)
      continue;

    if (!i->character)
      continue;

    if (STATE(i) != CON_PLAYING)
      continue;

    if (broadcaster && !CAN_SEE(i->character, broadcaster))
      continue;

    send_to_char(i->character, "%s", message);
  }
}

void send_to_all(const char *messg, ...)
{
  struct descriptor_data *i;
  va_list args;

  if (messg == NULL)
    return;

  for (i = descriptor_list; i; i = i->next)
  {
    if (STATE(i) != CON_PLAYING)
      continue;

    va_start(args, messg);
    vwrite_to_output(i, messg, args);
    va_end(args);
  }
}

void send_to_clan(clan_vnum c_id, const char *messg, ...)
{
  struct descriptor_data *i;
  va_list args;

  if (messg == NULL)
    return;

  for (i = descriptor_list; i; i = i->next)
  {
    if (STATE(i) != CON_PLAYING)
      continue;

    if (GET_CLAN(i->character) != c_id)
      continue;

    if (GET_CLANRANK(i->character) == NO_CLANRANK)
      continue;

    va_start(args, messg);
    vwrite_to_output(i, messg, args);
    va_end(args);
  }
}

void send_to_outdoor(const char *messg, ...)
{
  struct descriptor_data *i;
  va_list args;

  if (!messg || !*messg)
    return;

  for (i = descriptor_list; i; i = i->next)
  {
    room_rnum rm;
    zone_rnum zn;

    if (STATE(i) != CON_PLAYING || i->character == NULL)
      continue;

    rm = IN_ROOM(i->character);
    zn = GET_ROOM_ZONE(rm);

    if (!AWAKE(i->character) || !OUTSIDE(i->character) || !zone_table[zn].show_weather)
      continue;

    va_start(args, messg);
    vwrite_to_output(i, messg, args);
    va_end(args);
  }
}

void send_to_room(room_rnum room, const char *messg, ...)
{
  struct char_data *i;
  va_list args;

  if (messg == NULL)
    return;

  for (i = world[room].people; i; i = i->next_in_room)
  {
    if (!i->desc)
      continue;

    va_start(args, messg);
    vwrite_to_output(i->desc, messg, args);
    va_end(args);
  }
}

/* Sends a message to the entire group, except for ch.
 * Send 'ch' as NULL, if you want to message to reach
 * everyone. -Vatiken */
void send_to_group(struct char_data *ch, struct group_data *group, const char *msg, ...)
{
  struct char_data *tch;
  va_list args;

  if (msg == NULL)
    return;

  /* Beginner's Note: Reset simple_list iterator before use to prevent
   * cross-contamination from previous iterations. Without this reset,
   * if simple_list was used elsewhere and not completed, it would
   * continue from where it left off instead of starting fresh. */
  simple_list(NULL);

  while ((tch = (struct char_data *)simple_list(group->members)) != NULL)
  {
    if (tch != ch && !IS_NPC(tch) && tch->desc && STATE(tch->desc) == CON_PLAYING)
    {
      write_to_output(tch->desc, "%s[%sGroup%s]%s ", CCGRN(tch, C_NRM), CBGRN(tch, C_NRM),
                      CCGRN(tch, C_NRM), CCNRM(tch, C_NRM));
      va_start(args, msg);
      vwrite_to_output(tch->desc, msg, args);
      va_end(args);
    }
  }
}

/* Group messages involving an identity need per-recipient act expansion. */
void send_identity_to_group(struct char_data *excluded, struct group_data *group,
                            struct char_data *actor, const char *format, ...)
{
  struct char_data *recipient;
  struct iterator_data iterator;
  va_list args;
  char message[MAX_STRING_LENGTH];
  if (!group || !actor || !format)
    return;
  va_start(args, format);
  vsnprintf(message, sizeof(message), format, args);
  va_end(args);
  for (recipient = merge_iterator(&iterator, group->members); recipient;
       recipient = next_in_list(&iterator))
    if (recipient != excluded && !IS_NPC(recipient) && recipient->desc &&
        STATE(recipient->desc) == CON_PLAYING)
    {
      write_to_output(recipient->desc, "%s[Group]%s ", CCGRN(recipient, C_NRM), CCNRM(recipient, C_NRM));
      perform_act(message, actor, NULL, NULL, recipient, FALSE);
      /* These formats already contain their terminating newline. */
      show_pending_disguise_notice(actor, recipient);
    }
  remove_iterator(&iterator);
}

/* Thx to Jamie Nelson of 4D for this contribution */
void send_to_range(room_vnum start, room_vnum finish, const char *messg, ...)
{
  struct char_data *i;
  va_list args;
  int j;

  if (start > finish)
  {
    log("send_to_range passed start room value greater then finish.");
    return;
  }
  if (messg == NULL)
    return;

  for (j = 0; j < top_of_world; j++)
  {
    if (GET_ROOM_VNUM(j) >= start && GET_ROOM_VNUM(j) <= finish)
    {
      for (i = world[j].people; i; i = i->next_in_room)
      {
        if (!i->desc)
          continue;

        va_start(args, messg);
        vwrite_to_output(i->desc, messg, args);
        va_end(args);
      }
    }
  }
}

const char *ACTNULL = "<NULL>";
#define CHECK_NULL(pointer, expression)                                                            \
  if ((pointer) == NULL)                                                                           \
    i = ACTNULL;                                                                                   \
  else                                                                                             \
    i = (expression);

/* higher-level communication: the act() function */
void perform_act(const char *orig, struct char_data *ch, struct obj_data *obj, void *vict_obj,
                 struct char_data *to, bool carrier_return)
{
  const char *i = NULL;
  char lbuf[MAX_STRING_LENGTH] = {'\0'}, *buf = NULL, *j = NULL;
  bool uppercasenext = FALSE;
  struct char_data *dg_victim = NULL;
  struct obj_data *dg_target = NULL;
  char *dg_arg = NULL;

  buf = lbuf;

  for (;;)
  {
    if (*orig == '$')
    {
      switch (*(++orig))
      {
      case 'n':
        i = PERS(ch, to);
        break;
      case 'N':
        CHECK_NULL(vict_obj, PERS((struct char_data *)vict_obj, to));
        dg_victim = (struct char_data *)vict_obj;
        break;
      case 'm':
        i = visible_sex(ch, to) == SEX_MALE ? "him" : visible_sex(ch, to) == SEX_FEMALE ? "her" : "it";
        break;
      case 'M':
        CHECK_NULL(vict_obj, visible_sex((struct char_data *)vict_obj, to) == SEX_MALE ? "him" : visible_sex((struct char_data *)vict_obj, to) == SEX_FEMALE ? "her" : "it");
        dg_victim = (struct char_data *)vict_obj;
        break;
      case 's':
        i = visible_sex(ch, to) == SEX_MALE ? "his" : visible_sex(ch, to) == SEX_FEMALE ? "her" : "its";
        break;
      case 'S':
        CHECK_NULL(vict_obj, visible_sex((struct char_data *)vict_obj, to) == SEX_MALE ? "his" : visible_sex((struct char_data *)vict_obj, to) == SEX_FEMALE ? "her" : "its");
        dg_victim = (struct char_data *)vict_obj;
        break;
      case 'e':
        i = visible_sex(ch, to) == SEX_MALE ? "he" : visible_sex(ch, to) == SEX_FEMALE ? "she" : "it";
        break;
      case 'E':
        CHECK_NULL(vict_obj, visible_sex((struct char_data *)vict_obj, to) == SEX_MALE ? "he" : visible_sex((struct char_data *)vict_obj, to) == SEX_FEMALE ? "she" : "it");
        dg_victim = (struct char_data *)vict_obj;
        break;
      case 'o':
        CHECK_NULL(obj, OBJS(obj, to));
        break;
      case 'O':
        CHECK_NULL(vict_obj, OBJS((const struct obj_data *)vict_obj, to));
        dg_target = (struct obj_data *)vict_obj;
        break;
      case 'p':
        CHECK_NULL(obj, OBJS(obj, to));
        break;
      case 'w':
        /* Weapon-special combat messages also fire for knuckle equipment and
         * unarmed attacks. Keep their source noun accurate without requiring
         * every effect message to duplicate an armed and unarmed variant. */
        i = obj && (GET_OBJ_TYPE(obj) == ITEM_WEAPON || GET_OBJ_TYPE(obj) == ITEM_FIREWEAPON)
                ? "weapon"
                : "fist";
        break;
      case 'P':
        CHECK_NULL(vict_obj, OBJS((const struct obj_data *)vict_obj, to));
        dg_target = (struct obj_data *)vict_obj;
        break;
      case 'a':
        CHECK_NULL(obj, SANA(obj));
        break;
      case 'A':
        CHECK_NULL(vict_obj, SANA((const struct obj_data *)vict_obj));
        dg_target = (struct obj_data *)vict_obj;
        break;
      case 'T':
        CHECK_NULL(vict_obj, (const char *)vict_obj);
        dg_arg = (char *)vict_obj;
        break;
      case 't':
        CHECK_NULL(obj, (char *)obj);
        break;
      case 'F':
        CHECK_NULL(vict_obj, fname((const char *)vict_obj));
        break;
        /* uppercase previous word */
      case 'u':
        for (j = buf; j > lbuf && !isspace((int)*(j - 1)); j--)
          ;
        if (j != buf)
          *j = UPPER(*j);
        i = "";
        break;
        /* uppercase next word */
      case 'U':
        uppercasenext = TRUE;
        i = "";
        break;
      case '$':
        i = "$";
        break;
      default:
        log("SYSERR: Illegal $-code to act(): %c", *orig);
        log("SYSERR: %s", orig);
        i = "";
        break;
      }
      while ((*buf = *(i++)))
      {
        if (uppercasenext && !isspace((int)*buf))
        {
          *buf = UPPER(*buf);
          uppercasenext = FALSE;
        }
        buf++;
      }
      orig++;
    }
    else if (!(*(buf++) = *(orig++)))
    {
      break;
    }
    else if (uppercasenext && !isspace((int)*(buf - 1)))
    {
      *(buf - 1) = UPPER(*(buf - 1));
      uppercasenext = FALSE;
    }
  }

  if (carrier_return)
  {
    *(--buf) = '\r';
    *(++buf) = '\n';
    *(++buf) = '\0';
  }
  else
  {
    *(--buf) = '\0';
  }

  if (to->desc)
  {
    write_to_output(to->desc, "%s", CAP(lbuf));
    if (carrier_return)
    {
      show_pending_disguise_notice(ch, to);
      if (dg_victim && dg_victim != ch)
        show_pending_disguise_notice(dg_victim, to);
    }
  }

  if ((IS_NPC(to) && dg_act_check) && (to != ch))
    act_mtrigger(to, lbuf, ch, dg_victim, obj, dg_target, dg_arg);

  if (last_act_message)
    free(last_act_message);
  last_act_message = strdup(lbuf);
}

/* the central act() function for handling messaging
     as a temporary solution i'm using the hide_invisible field as
     a field for other extraneous handling not originally built
     into this function until we develop a more elegant handling -zusuk
   hide_invisible = ACT_CONDENSE_VALUE : this is for handling to_room condensed combat mode scenarios -zusuk */
const char *act(const char *str, int hide_invisible, struct char_data *ch, struct obj_data *obj,
                void *vict_obj, int type)
{
  struct char_data *to = NULL;
  int to_sleeping = 0;
  int hide_invis = FALSE;
  bool handle_condensed = FALSE;

  /* signal ACT_CONDENSE_VALUE is FALSE for hididing invisible AND used to let us know we are handling
     a condensed-combat potentialy scenario */
  if (hide_invisible == ACT_CONDENSE_VALUE)
  {
    hide_invis = FALSE;
    handle_condensed = TRUE;
  }
  else
    hide_invis = hide_invisible;

  /* use only hide_invis (not hide_invisible) past this point :) */

  /*
  if (ch && ch->in_room > top_of_world)
    return NULL;
  if (obj && obj->in_room > top_of_world)
    return NULL;
   */

  if (!str || !*str)
    return NULL;

  /* Warning: the following TO_SLEEP code is a hack. I wanted to be able to tell
   * act to deliver a message regardless of sleep without adding an additional
   * argument.  TO_SLEEP is 128 (a single bit high up).  It's ONLY legal to
   * combine TO_SLEEP with one other TO_x command.  It's not legal to combine
   * TO_x's with each other otherwise. TO_SLEEP only works because its value
   * "happens to be" a single bit; do not change it to something else.  In
   * short, it is a hack. */

  /* check if TO_SLEEP is there, and remove it if it is. */
  if ((to_sleeping = (type & TO_SLEEP)))
    type &= ~TO_SLEEP;

  /* this is a hack as well - DG_NO_TRIG is 256 -- Welcor */
  /* If the bit is set, unset dg_act_check, thus the ! below */
  if (!(dg_act_check = !IS_SET(type, DG_NO_TRIG)))
    REMOVE_BIT(type, DG_NO_TRIG);

  /* to character */
  if (type == TO_CHAR)
  {
    if (ch && SENDOK(ch))
    {
      perform_act(str, ch, obj, vict_obj, ch, TRUE);
      return last_act_message;
    }
    return NULL;
  }

  /* to victim / target */
  if (type == TO_VICT)
  {
    if ((to = vict_obj) != NULL && SENDOK(to))
    {
      perform_act(str, ch, obj, vict_obj, to, TRUE);
      return last_act_message;
    }
    return NULL;
  }

  /* this is for the global emote channel */
  if (type == TO_GMOTE && !IS_NPC(ch))
  {
    struct descriptor_data *i;
    char buf[MAX_STRING_LENGTH] = {'\0'};

    for (i = descriptor_list; i; i = i->next)
    {
      if (!i->connected && i->character && !PRF_FLAGGED(i->character, PRF_NOGOSS) &&
          !PLR_FLAGGED(i->character, PLR_WRITING) &&
          !ROOM_FLAGGED(IN_ROOM(i->character), ROOM_SOUNDPROOF))
      {
        snprintf(buf, sizeof(buf), "%s%s%s", CCYEL(i->character, C_NRM), str,
                 CCNRM(i->character, C_NRM));
        perform_act(buf, ch, obj, vict_obj, i->character, TRUE);
      }
    }
    return last_act_message;
  }

  /* ASSUMPTION: at this point we know type must be TO_NOTVICT or TO_ROOM */

  if (ch && IN_ROOM(ch) != NOWHERE)
  {
    /*if (ch->in_room <= top_of_world)*/ /* zusuk dummy check */
    to = world[IN_ROOM(ch)].people;
  }
  else if (obj && IN_ROOM(obj) != NOWHERE)
  {
    /*if (obj->in_room <= top_of_world)*/ /* zusuk dummy check */
    to = world[IN_ROOM(obj)].people;
  }
  else
  {
    log("SYSERR: no valid target to act()!");
    return NULL;
  }

  /* loop through all the peeps in the room */
  for (; to; to = to->next_in_room)
  {
    /* general check that its okay for this character to see a message including
         if target is writing or sleeping */
    if (!SENDOK(to) || (to == ch))
      continue;
    /* is this message visible to those that can't see? */
    if (hide_invis && ch && !CAN_SEE(to, ch))
      continue;
    /* TO_NOTVICT mode will not accomodate object target */
    if (type != TO_ROOM && to == vict_obj)
      continue;

    /* this is for handling condensed */
    if (handle_condensed && ch && !IS_NPC(to) && PRF_FLAGGED(to, PRF_CONDENSED) && CNDNSD(to))
    {
      if (ch && GROUP(ch) && to && GROUP(to) && GROUP(ch) == GROUP(to))
      {
        /* TODO:  more handling? */
      }

      continue;
    }

    /* made it!  show the message */
    perform_act(str, ch, obj, vict_obj, to, TRUE);
  }
  return last_act_message;
}

/* Prefer the file over the descriptor. */
static void setup_log(const char *filename, int fd)
{
  FILE *s_fp;

#if defined(__MWERKS__) || defined(__GNUC__)
  s_fp = stderr;
#else
  if ((s_fp = fdopen(STDERR_FILENO, "w")) == NULL)
  {
    puts("SYSERR: Error opening stderr, trying stdout.");

    if ((s_fp = fdopen(STDOUT_FILENO, "w")) == NULL)
    {
      puts("SYSERR: Error opening stdout, trying a file.");

      /* If we don't have a file, try a default. */
      if (filename == NULL || *filename == '\0')
        filename = "log/syslog";
    }
  }
#endif

  if (filename == NULL || *filename == '\0')
  {
    /* No filename, set us up with the descriptor we just opened. */
    if (logfile && logfile != stderr && logfile != stdout)
      fclose(logfile);
    logfile = s_fp;
    puts("Using file descriptor for logging.");
    return;
  }

  /* We honor the default filename first. */
  if (open_logfile(filename, s_fp))
    return;

  /* Well, that failed but we want it logged to a file so try a default. */
  if (open_logfile("log/syslog", s_fp))
    return;

  /* Ok, one last shot at a file. */
  if (open_logfile("syslog", s_fp))
    return;

  /* Erp, that didn't work either, just die. */
  puts("SYSERR: Couldn't open anything to log to, giving up.");
  exit(1);
}

static int open_logfile(const char *filename, FILE *stderr_fp)
{
  if (stderr_fp) /* freopen() the descriptor. */
    logfile = freopen(filename, "w", stderr_fp);
  else
    logfile = fopen(filename, "w");

  if (logfile)
  {
    printf("Using log file '%s'%s.\n", filename, stderr_fp ? " with redirection" : "");
    return (TRUE);
  }

  printf("SYSERR: Error opening file '%s': %s\n", filename, strerror(errno));
  return (FALSE);
}

/* This may not be pretty but it keeps game_loop() neater than if it was inline. */
#if defined(CIRCLE_WINDOWS)

void circle_sleep(struct timeval *timeout)
{
  Sleep(timeout->tv_sec * 1000 + timeout->tv_usec / 1000);
}

#else

static void circle_sleep(struct timeval *timeout)
{
  if (select(0, (fd_set *)0, (fd_set *)0, (fd_set *)0, timeout) < 0)
  {
    if (errno != EINTR)
    {
      perror("SYSERR: Select sleep");
      exit(1);
    }
  }
}

#endif /* CIRCLE_WINDOWS */

static void handle_webster_file(void)
{
  FILE *fl;
  struct char_data *ch = find_char(last_webster_teller);
  char retval[MAX_STRING_LENGTH] = {'\0'}, line[READ_SIZE];
  size_t len = 0, nlen = 0;

  last_webster_teller = -1L;

  if (!ch) /* they quit ? */
    return;

  fl = fopen("websterinfo", "r");
  if (!fl)
  {
    send_to_char(ch, "It seems the dictionary is offline..\r\n");
    return;
  }

  unlink("websterinfo");

  get_line(fl, line);
  while (!feof(fl))
  {
    nlen = snprintf(retval + len, sizeof(retval) - len, "%s\r\n", line);
    if (len + nlen >= sizeof(retval))
      break;
    len += nlen;
    get_line(fl, line);
  }

  if (len >= sizeof(retval))
  {
    const char *overflow = "\r\n**OVERFLOW**\r\n";
    strcpy(retval + sizeof(retval) - strlen(overflow) - 1, overflow); /* strcpy: OK */
  }
  fclose(fl);

  send_to_char(ch, "You get this feedback from Merriam-Webster:\r\n");
  page_string(ch->desc, retval, 1);
}

#define MODE_NORMAL_HIT 0      // Normal damage calculating in hit()
#define MODE_DISPLAY_PRIMARY 2 // Display damage info primary
#define MODE_DISPLAY_OFFHAND 3 // Display damage info offhand
#define MODE_DISPLAY_RANGED 4  // Display damage info ranged

static void update_msdp_automap(struct descriptor_data *d, struct char_data *ch)
{
  char mapbuf[MAX_STRING_LENGTH] = {'\0'};
  char plain_mapbuf[MAX_STRING_LENGTH] = {'\0'};

  if (!d || !ch)
    return;

  if (IN_ROOM(ch) != NOWHERE && can_see_map(ch) &&
      !(ZONE_FLAGGED(GET_ROOM_ZONE(IN_ROOM(ch)), ZONE_NOMAP) && GET_LEVEL(ch) < LVL_IMMORT))
  {
    const char *automap_data = get_map_string(ch, IN_ROOM(ch));

    snprintf(mapbuf, sizeof(mapbuf), "%s", automap_data ? automap_data : "");
    MSDPSetString(d, eMSDP_MINIMAP, mapbuf);
    snprintf(plain_mapbuf, sizeof(plain_mapbuf), "%s", mapbuf);
    strip_colors(plain_mapbuf);
    MSDPSetString(d, eMSDP_AUTOMAP, plain_mapbuf);
  }
  else
  {
    MSDPSetString(d, eMSDP_MINIMAP, "");
    MSDPSetString(d, eMSDP_AUTOMAP, "");
  }
}

#define GRAPHIC_MAP_RADIUS 10
#define GRAPHIC_MAP_MAX_ROOMS \
  (((GRAPHIC_MAP_RADIUS * 2) + 1) * ((GRAPHIC_MAP_RADIUS * 2) + 1))

/* GRAPHIC_MAP room connector bits, ordered to match the web client:
 *   bit 0: north
 *   bit 1: east
 *   bit 2: south
 *   bit 3: west
 *   bit 4: northwest
 *   bit 5: northeast
 *   bit 6: southeast
 *   bit 7: southwest
 */
#define GRAPHIC_MAP_CONN_N  (1U << 0)
#define GRAPHIC_MAP_CONN_E  (1U << 1)
#define GRAPHIC_MAP_CONN_S  (1U << 2)
#define GRAPHIC_MAP_CONN_W  (1U << 3)
#define GRAPHIC_MAP_CONN_NW (1U << 4)
#define GRAPHIC_MAP_CONN_NE (1U << 5)
#define GRAPHIC_MAP_CONN_SE (1U << 6)
#define GRAPHIC_MAP_CONN_SW (1U << 7)

struct graphic_map_room_data
{
  room_rnum room;
  sh_int x;
  sh_int y;
};

struct graphic_map_buffer
{
  char *data;
  size_t len;
  size_t size;
  bool truncated;
};

static void graphic_map_buffer_appendf(struct graphic_map_buffer *buffer, const char *format, ...)
{
  int written;
  size_t remaining;
  va_list args;

  if (!buffer || !buffer->data || !format || buffer->truncated)
    return;

  remaining = (buffer->len < buffer->size) ? (buffer->size - buffer->len) : 0;
  if (remaining == 0)
  {
    buffer->truncated = true;
    return;
  }

  va_start(args, format);
  written = vsnprintf(buffer->data + buffer->len, remaining, format, args);
  va_end(args);

  if (written < 0 || (size_t)written >= remaining)
  {
    buffer->len = buffer->size - 1;
    buffer->data[buffer->len] = '\0';
    buffer->truncated = true;
    return;
  }

  buffer->len += (size_t)written;
}

static int graphic_map_find_room(const struct graphic_map_room_data *rooms, int room_count,
                                 room_rnum room)
{
  int index;

  for (index = 0; index < room_count; index++)
  {
    if (rooms[index].room == room)
      return index;
  }

  return -1;
}

static int graphic_map_find_position(const struct graphic_map_room_data *rooms, int room_count,
                                     int x, int y)
{
  int index;

  for (index = 0; index < room_count; index++)
  {
    if (rooms[index].x == x && rooms[index].y == y)
      return index;
  }

  return -1;
}

static struct room_direction_data *graphic_map_visible_exit(struct char_data *ch, room_rnum room,
                                                            int door)
{
  struct room_direction_data *pexit;

  if (!ch || !VALID_ROOM_RNUM(room) || door < 0 || door >= DIR_COUNT)
    return NULL;

  pexit = world[room].dir_option[door];
  if (!pexit || pexit->to_room == NOWHERE || !VALID_ROOM_RNUM(pexit->to_room))
    return NULL;

  if (EXIT_FLAGGED(pexit, EX_CLOSED))
    return NULL;

  if (EXIT_FLAGGED(pexit, EX_HIDDEN) && !PRF_FLAGGED(ch, PRF_HOLYLIGHT))
    return NULL;

  return pexit;
}

static unsigned int build_graphic_map_connections(struct char_data *ch,
                                                  const struct graphic_map_room_data *rooms,
                                                  int room_count,
                                                  int room_index)
{
  static const int map_dirs[] = {NORTH, EAST, SOUTH, WEST, NORTHWEST,
                                 NORTHEAST, SOUTHEAST, SOUTHWEST};
  static const int map_offsets[][2] = {{0, -1}, {1, 0},  {0, 1},  {-1, 0},
                                       {-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
  static const unsigned int map_bits[] = {
      GRAPHIC_MAP_CONN_N,
      GRAPHIC_MAP_CONN_E,
      GRAPHIC_MAP_CONN_S,
      GRAPHIC_MAP_CONN_W,
      GRAPHIC_MAP_CONN_NW,
      GRAPHIC_MAP_CONN_NE,
      GRAPHIC_MAP_CONN_SE,
      GRAPHIC_MAP_CONN_SW,
  };
  unsigned int connections = 0;
  int dir_index;

  if (!ch || !rooms || room_index < 0 || room_index >= room_count)
    return 0;

  for (dir_index = 0; dir_index < (int)(sizeof(map_dirs) / sizeof(map_dirs[0])); dir_index++)
  {
    struct room_direction_data *pexit;
    int next_x;
    int next_y;
    int target_index;

    pexit = graphic_map_visible_exit(ch, rooms[room_index].room, map_dirs[dir_index]);
    if (!pexit)
      continue;

    next_x = rooms[room_index].x + map_offsets[dir_index][0];
    next_y = rooms[room_index].y + map_offsets[dir_index][1];

    target_index = graphic_map_find_position(rooms, room_count, next_x, next_y);
    if (target_index < 0)
      continue;

    if (rooms[target_index].room != pexit->to_room)
      continue;

    connections |= map_bits[dir_index];
  }

  return connections;
}

static void build_graphic_map_specials(struct char_data *ch, room_rnum room, char *specials,
                                       size_t specials_size)
{
  size_t length = 0;

  if (!specials || specials_size == 0)
    return;

  specials[0] = '\0';

  if (graphic_map_visible_exit(ch, room, UP) && length + 1 < specials_size)
    specials[length++] = 'u';
  if (graphic_map_visible_exit(ch, room, DOWN) && length + 1 < specials_size)
    specials[length++] = 'd';
#ifdef CAMPAIGN_FR
  if (graphic_map_visible_exit(ch, room, IN) && length + 1 < specials_size)
    specials[length++] = 'i';
  if (graphic_map_visible_exit(ch, room, OUT) && length + 1 < specials_size)
    specials[length++] = 'o';
#endif

  specials[length] = '\0';
}

static int collect_graphic_map_rooms(struct char_data *ch, room_rnum start_room,
                                     struct graphic_map_room_data *rooms, int max_rooms)
{
  static const int map_dirs[] = {NORTH, EAST, SOUTH, WEST, NORTHWEST,
                                 NORTHEAST, SOUTHEAST, SOUTHWEST};
  static const int map_offsets[][2] = {{0, -1}, {1, 0},  {0, 1},  {-1, 0},
                                       {-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
  int index = 0;
  int room_count = 0;
  int dir_index;

  if (!ch || !rooms || max_rooms <= 0 || !VALID_ROOM_RNUM(start_room))
    return 0;

  rooms[0].room = start_room;
  rooms[0].x = 0;
  rooms[0].y = 0;
  room_count = 1;

  while (index < room_count)
  {
    for (dir_index = 0; dir_index < (int)(sizeof(map_dirs) / sizeof(map_dirs[0])); dir_index++)
    {
      struct room_direction_data *pexit;
      int next_x;
      int next_y;

      pexit = graphic_map_visible_exit(ch, rooms[index].room, map_dirs[dir_index]);
      if (!pexit)
        continue;

      next_x = rooms[index].x + map_offsets[dir_index][0];
      next_y = rooms[index].y + map_offsets[dir_index][1];

      if (abs(next_x) > GRAPHIC_MAP_RADIUS || abs(next_y) > GRAPHIC_MAP_RADIUS)
        continue;

      if (graphic_map_find_room(rooms, room_count, pexit->to_room) >= 0)
        continue;

      if (graphic_map_find_position(rooms, room_count, next_x, next_y) >= 0)
        continue;

      if (room_count >= max_rooms)
        return room_count;

      rooms[room_count].room = pexit->to_room;
      rooms[room_count].x = next_x;
      rooms[room_count].y = next_y;
      room_count++;
    }

    index++;
  }

  return room_count;
}

static void update_msdp_graphic_map(struct descriptor_data *d, struct char_data *ch)
{
  const char MsdpVar = (char)MSDP_VAR;
  const char MsdpVal = (char)MSDP_VAL;
  const char MsdpTableOpen = (char)MSDP_TABLE_OPEN;
  const char MsdpTableClose = (char)MSDP_TABLE_CLOSE;
  const char MsdpArrayOpen = (char)MSDP_ARRAY_OPEN;
  const char MsdpArrayClose = (char)MSDP_ARRAY_CLOSE;
  struct graphic_map_room_data rooms[GRAPHIC_MAP_MAX_ROOMS];
  struct graphic_map_buffer buffer;
  int room_count;
  int index;

  if (!d || !ch)
    return;

  if (IN_ROOM(ch) == NOWHERE || !VALID_ROOM_RNUM(IN_ROOM(ch)) || !can_see_map(ch) ||
      (ZONE_FLAGGED(GET_ROOM_ZONE(IN_ROOM(ch)), ZONE_NOMAP) && GET_LEVEL(ch) < LVL_IMMORT))
  {
    MSDPSetString(d, eMSDP_GRAPHIC_MAP, "");
    return;
  }

  buffer.size = MAX_VARIABLE_LENGTH + 1;
  buffer.len = 0;
  buffer.truncated = false;
  buffer.data = (char *)calloc(buffer.size, sizeof(char));

  if (!buffer.data)
  {
    mudlog(BRF, LVL_IMMORT, TRUE, "GRAPHIC_MAP: Out of memory while building MSDP payload.");
    MSDPSetString(d, eMSDP_GRAPHIC_MAP, "");
    return;
  }

  room_count = collect_graphic_map_rooms(ch, IN_ROOM(ch), rooms, GRAPHIC_MAP_MAX_ROOMS);

  graphic_map_buffer_appendf(&buffer, "%cver%c2%cradius%c%d%crooms%c%c", MsdpVar, MsdpVal,
                             MsdpVar, MsdpVal, GRAPHIC_MAP_RADIUS, MsdpVar, MsdpVal,
                             MsdpArrayOpen);

  for (index = 0; index < room_count && !buffer.truncated; index++)
  {
    char specials[8] = {'\0'};
    unsigned int connections;

    build_graphic_map_specials(ch, rooms[index].room, specials, sizeof(specials));
    connections = build_graphic_map_connections(ch, rooms, room_count, index);

    graphic_map_buffer_appendf(&buffer,
                               "%c%c"
                               "%cx%c%d"
                               "%cy%c%d"
                               "%cv%c%d"
                               "%cs%c%d"
                               "%ci%c%d",
                               MsdpVal, MsdpTableOpen, MsdpVar, MsdpVal, rooms[index].x, MsdpVar,
                               MsdpVal, rooms[index].y, MsdpVar, MsdpVal,
                               GET_ROOM_VNUM(rooms[index].room), MsdpVar, MsdpVal,
                               world[rooms[index].room].sector_type, MsdpVar, MsdpVal,
                               ROOM_FLAGGED(rooms[index].room, ROOM_INDOORS) ? 1 : 0);

    if (connections)
      graphic_map_buffer_appendf(&buffer, "%cc%c%u", MsdpVar, MsdpVal, connections);

    if (*specials)
      graphic_map_buffer_appendf(&buffer, "%csp%c%s", MsdpVar, MsdpVal, specials);

    graphic_map_buffer_appendf(&buffer, "%c", MsdpTableClose);
  }

  graphic_map_buffer_appendf(&buffer, "%c", MsdpArrayClose);

  if (buffer.truncated)
  {
    mudlog(BRF, LVL_IMMORT, TRUE,
           "GRAPHIC_MAP: Payload exceeded MAX_VARIABLE_LENGTH and was dropped.");
    MSDPSetString(d, eMSDP_GRAPHIC_MAP, "");
  }
  else
  {
    MSDPSetTable(d, eMSDP_GRAPHIC_MAP, buffer.data);
  }

  free(buffer.data);
}

static bool should_force_room_change_msdp_variable(variable_t variable)
{
  switch (variable)
  {
  case eMSDP_ROOM:
  case eMSDP_AREA_NAME:
  case eMSDP_ROOM_EXITS:
  case eMSDP_ROOM_NAME:
  case eMSDP_ROOM_VNUM:
  case eMSDP_MINIMAP:
  case eMSDP_AUTOMAP:
  case eMSDP_GRAPHIC_MAP:
    return true;
  default:
    return false;
  }
}

static void send_room_change_msdp_variables(struct descriptor_data *d)
{
  int variable;

  if (!d || !d->pProtocol || !d->pProtocol->pVariables)
    return;

  for (variable = eMSDP_NONE + 1; variable < eMSDP_MAX; variable++)
  {
    if (!d->pProtocol->pVariables[variable])
      continue;

    if (!d->pProtocol->pVariables[variable]->bReport &&
        !should_force_room_change_msdp_variable((variable_t)variable))
      continue;

    if (MSDPSend(d, (variable_t)variable))
      d->pProtocol->pVariables[variable]->bDirty = false;
  }
}

/* Only publish visible room entities. Display names remain viewer-aware, so
 * disguises and unknown player identities follow the normal room presentation. */
/* HUD inspection never consumes ammo, reorders stacks, or changes FIRING. */
static void update_msdp_ammo_status(struct char_data *ch)
{
  struct descriptor_data *d = ch ? ch->desc : NULL;
  struct obj_data *weapon = NULL, *pouch, *ammo, *selected = NULL;
  struct json_object *status;
  const int slots[] = {WEAR_WIELD_2H, WEAR_WIELD_1, WEAR_WIELD_OFFHAND};
  int i, type, preference, ammo_vnum = NOTHING;
  long long quantity = 0;
  bool unlimited = FALSE;
  const char *name = "";
  if (!d || IS_NPC(ch) || !d->pProtocol ||
      !d->pProtocol->pVariables[eMSDP_AMMO_STATUS]->bReport) return;
  if (!IS_WILDSHAPED(ch) && !IS_MORPHED(ch))
    for (i = 0; i < 3; i++)
    {
      weapon = GET_EQ(ch, slots[i]);
      if (!weapon || GET_OBJ_TYPE(weapon) != ITEM_WEAPON) { weapon = NULL; continue; }
      type = GET_OBJ_VAL(weapon, 0);
      if (type >= 0 && type < NUM_WEAPON_TYPES &&
          (IS_SET(weapon_list[type].weaponFlags, WEAPON_FLAG_RANGED) || type == WEAPON_TYPE_HOOPAK)) break;
      weapon = NULL;
    }
  if (!weapon && !THROWING(ch))
  {
    MSDPSetString(d, eMSDP_AMMO_STATUS, "{\"ranged\":false}");
    return;
  }
  pouch = GET_EQ(ch, WEAR_AMMO_POUCH);
  preference = GET_PREFERRED_AMMO(ch);
  selected = THROWING(ch) ? get_throwing_source(ch) : select_ammo_in_pouch(ch, weapon);
  if (selected)
  {
    ammo_vnum = GET_OBJ_VNUM(selected);
    name = selected->short_description;
    for (ammo = pouch ? pouch->contains : NULL; ammo; ammo = ammo->next_content)
      if (GET_OBJ_TYPE(ammo) == GET_OBJ_TYPE(selected) && GET_OBJ_VNUM(ammo) == ammo_vnum &&
          (ammo_vnum != NOTHING || (GET_OBJ_VAL(ammo, 0) == GET_OBJ_VAL(selected, 0) &&
           !strcmp(ammo->short_description, selected->short_description))))
      {
        quantity += GET_OBJ_TYPE(ammo) == ITEM_MISSILE ? ammunition_remaining(ammo) : 1;
        if (ammunition_is_unlimited(ammo, weapon)) unlimited = TRUE;
      }
  }
  if (selected && GET_OBJ_TYPE(selected) == ITEM_WEAPON && quantity == 0)
  {
    quantity = 1;
    unlimited = ammunition_is_unlimited(selected, weapon);
  }
  status = json_object_new_object();
  json_object_object_add(status, "ranged", json_object_new_boolean(TRUE));
  json_object_object_add(status, "pouch", json_object_new_boolean(pouch != NULL));
  json_object_object_add(status, "preferred", json_object_new_boolean(selected && preference > 0 && ammo_vnum == preference - 1));
  json_object_object_add(status, "fallback",
                         json_object_new_boolean(selected && preference > 0 && ammo_vnum != preference - 1));
  json_object_object_add(status, "name", json_object_new_string(name ? name : ""));
  json_object_object_add(status, "quantity", json_object_new_int64(quantity));
  json_object_object_add(status, "unlimited", json_object_new_boolean(unlimited));
  MSDPSetString(d, eMSDP_AMMO_STATUS, json_object_to_json_string_ext(status, JSON_C_TO_STRING_PLAIN));
  json_object_put(status);
}

static void update_msdp_room_contents(struct char_data *ch)
{
  struct descriptor_data *d = ch ? ch->desc : NULL;
  struct json_object *report, *entries, *entry;
  struct char_data *person;
  struct obj_data *obj;
  char id[64];
  const char *serialized;
  bool valid;
  if (!d || !d->pProtocol || !d->pProtocol->bMSDP ||
      !d->pProtocol->pVariables[eMSDP_ROOM_CONTENTS]->bReport) return;
  valid = IN_ROOM(ch) != NOWHERE && VALID_ROOM_RNUM(IN_ROOM(ch));
  report = json_object_new_object();
  entries = json_object_new_array();
  json_object_object_add(report, "room", json_object_new_int(valid ? GET_ROOM_VNUM(IN_ROOM(ch)) : NOWHERE));
  if (valid)
  {
    for (person = world[IN_ROOM(ch)].people; person; person = person->next_in_room)
    {
      if (person == ch || GET_POS(person) == POS_DEAD ||
          MOB_FLAGGED(person, MOB_NOTDEADYET) || PLR_FLAGGED(person, PLR_NOTDEADYET) ||
          !CAN_SEE(ch, person)) continue;
      entry = json_object_new_object();
      snprintf(id, sizeof(id), "}c%ld", GET_ID(person));
      json_object_object_add(entry, "target", json_object_new_string(id));
      json_object_object_add(entry, "kind", json_object_new_string(IS_NPC(person) ? "mob" : "player"));
      json_object_object_add(entry, "name", json_object_new_string(PERS(person, ch)));
      json_object_array_add(entries, entry);
    }
    for (obj = world[IN_ROOM(ch)].contents; obj; obj = obj->next_content)
    {
      if (!CAN_SEE_OBJ(ch, obj) ||
          (obj->description && *obj->description == '.' && !PRF_FLAGGED(ch, PRF_HOLYLIGHT))) continue;
      entry = json_object_new_object();
      snprintf(id, sizeof(id), "}o%ld", GET_ID(obj));
      json_object_object_add(entry, "target", json_object_new_string(id));
      json_object_object_add(entry, "kind", json_object_new_string("object"));
      json_object_object_add(entry, "name", json_object_new_string(GET_OBJ_SHORT(obj)));
      json_object_object_add(entry, "takeable", json_object_new_boolean(CAN_WEAR(obj, ITEM_WEAR_TAKE)));
      json_object_array_add(entries, entry);
    }
    /* Survey knowledge reveals the room's resource without exposing unseen
     * nodes. Refreshing the report also removes depleted/expired discoveries. */
    if (!IS_NPC(ch) && GET_SURVEY_ROOMS(ch) > 0 &&
        world[IN_ROOM(ch)].harvest_material > CRAFT_MAT_NONE &&
        world[IN_ROOM(ch)].harvest_material < NUM_CRAFT_MATS &&
        world[IN_ROOM(ch)].harvest_material_amount > 0)
    {
      entry = json_object_new_object();
      snprintf(id, sizeof(id), "}h%d", GET_ROOM_VNUM(IN_ROOM(ch)));
      json_object_object_add(entry, "target", json_object_new_string(id));
      json_object_object_add(entry, "kind", json_object_new_string("harvest"));
      json_object_object_add(entry, "name", json_object_new_string(harvest_node_name(IN_ROOM(ch))));
      json_object_array_add(entries, entry);
    }
  }
  json_object_object_add(report, "entries", entries);
  serialized = json_object_to_json_string_ext(report, JSON_C_TO_STRING_PLAIN);
  if (strlen(serialized) + 64 < MAX_VARIABLE_LENGTH)
    MSDPSetString(d, eMSDP_ROOM_CONTENTS, serialized);
  else
    MSDPSetString(d, eMSDP_ROOM_CONTENTS, "{\"room\":-1,\"entries\":[]}");
  json_object_put(report);
}

static void update_msdp_descriptor(struct descriptor_data *d, struct char_data *ch)
{
  const char MsdpVar = (char)MSDP_VAR;
  const char MsdpVal = (char)MSDP_VAL;
  extern const char *dirs[];
  extern const char *sector_types[];
  struct char_data *pOpponent;
  struct char_data *tank = NULL;
  char buf[MAX_STRING_LENGTH] = {'\0'};
  char sectors[MAX_STRING_LENGTH] = {'\0'};
  char sector_buf[80];
  char room_exits[MAX_STRING_LENGTH] = {'\0'};
  int door;
  int sector;

  if (!d || !ch || IS_NPC(ch) || d->connected != CON_PLAYING || !d->pProtocol ||
      !d->pProtocol->pVariables || (!d->pProtocol->bMSDP && !d->pProtocol->bGMCP))
    return;

  pOpponent = FIGHTING(ch);
  if (pOpponent)
    tank = FIGHTING(pOpponent);

  MSDPSetString(d, eMSDP_CHARACTER_NAME, GET_NAME(ch));
  MSDPSetString(d, eMSDP_TITLE, GET_TITLE(ch) ? GET_TITLE(ch) : "");
  MSDPSetString(d, eMSDP_ALIGNMENT, get_align_by_num(GET_ALIGNMENT(ch)));
  MSDPSetNumber(d, eMSDP_EXPERIENCE, GET_EXP(ch));
  MSDPSetNumber(d, eMSDP_EXPERIENCE_TNL, level_exp(ch, GET_LEVEL(ch) + 1) - GET_EXP(ch));
  MSDPSetNumber(d, eMSDP_EXPERIENCE_MAX,
                level_exp(ch, GET_LEVEL(ch) + 1) - level_exp(ch, GET_LEVEL(ch)));

  MSDPSetNumber(d, eMSDP_HEALTH, GET_HIT(ch));
  MSDPSetNumber(d, eMSDP_HEALTH_MAX, GET_MAX_HIT(ch));
  MSDPSetNumber(d, eMSDP_LEVEL, GET_LEVEL(ch));

  MSDPSetNumber(d, eMSDP_STR, GET_STR(ch));
  MSDPSetNumber(d, eMSDP_INT, GET_INT(ch));
  MSDPSetNumber(d, eMSDP_WIS, GET_WIS(ch));
  MSDPSetNumber(d, eMSDP_DEX, GET_DEX(ch));
  MSDPSetNumber(d, eMSDP_CON, GET_CON(ch));
  MSDPSetNumber(d, eMSDP_CHA, GET_CHA(ch));
  MSDPSetNumber(d, eMSDP_FORTITUDE, compute_mag_saves(ch, SAVING_FORT, 0));
  MSDPSetNumber(d, eMSDP_REFLEX, compute_mag_saves(ch, SAVING_REFL, 0));
  MSDPSetNumber(d, eMSDP_WILLPOWER, compute_mag_saves(ch, SAVING_WILL, 0));

  snprintf(buf, sizeof(buf), "%s", position_types[GET_POS(ch)]);
  strip_colors(buf);
  MSDPSetString(d, eMSDP_POSITION, buf);

  update_msdp_affects(ch);
  update_msdp_actions(ch);
  update_msdp_group(ch);
  update_msdp_inventory(ch);
  update_msdp_quest_info(d, ch);
  update_msdp_room_quests(ch);
  update_msdp_room_contents(ch);
  update_msdp_ammo_status(ch);
  clan_web_update(ch,false);

  update_msdp_room(ch);
  update_msdp_automap(d, ch);
  update_msdp_graphic_map(d, ch);

  MSDPSetNumber(d, eMSDP_ATTACK_BONUS, compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY));

  snprintf(buf, sizeof(buf), "%s", race_list[GET_RACE(ch)].type);
  strip_colors(buf);
  MSDPSetString(d, eMSDP_RACE, buf);

  snprintf(buf, sizeof(buf), "%s", CLSLIST_NAME(ch->player.chclass));
  strip_colors(buf);
  MSDPSetString(d, eMSDP_CLASS, buf);

  if (IN_ROOM(ch) != NOWHERE && VALID_ROOM_RNUM(IN_ROOM(ch)))
  {
    room_exits[0] = '\0';
    for (door = 0; door < DIR_COUNT; door++)
    {
      char buf3[MAX_STRING_LENGTH] = {'\0'};

      if (!EXIT(ch, door) || EXIT(ch, door)->to_room == NOWHERE)
        continue;

      snprintf(buf3, sizeof(buf3), "%c%s%c%d%c", MsdpVar, dirs[door], MsdpVal,
               GET_ROOM_VNUM(EXIT(ch, door)->to_room), '\0');
      strlcat(room_exits, buf3, sizeof(room_exits));
    }

    for (sector = 0; sector < NUM_ROOM_SECTORS; sector++)
    {
      sector_buf[0] = '\0';
      snprintf(sector_buf, sizeof(sector_buf), "%c%s%c%d", MsdpVar, sector_types[sector],
               MsdpVal, sector);
      strlcat(sectors, sector_buf, sizeof(sectors));
    }

    MSDPSetTable(d, eMSDP_SECTORS, sectors);
    MSDPSetString(d, eMSDP_AREA_NAME, zone_table[GET_ROOM_ZONE(IN_ROOM(ch))].name);
    MSDPSetString(d, eMSDP_ROOM_NAME, world[IN_ROOM(ch)].name);
    MSDPSetTable(d, eMSDP_ROOM_EXITS, room_exits);
    MSDPSetNumber(d, eMSDP_ROOM_VNUM, GET_ROOM_VNUM(IN_ROOM(ch)));
  }

  MSDPSetNumber(d, eMSDP_PSP, GET_PSP(ch));
  MSDPSetNumber(d, eMSDP_PSP_MAX, GET_MAX_PSP(ch));
  MSDPSetNumber(d, eMSDP_WIMPY, GET_WIMP_LEV(ch));
  MSDPSetNumber(d, eMSDP_MONEY, GET_GOLD(ch));
  MSDPSetNumber(d, eMSDP_MOVEMENT, GET_MOVE(ch));
  MSDPSetNumber(d, eMSDP_MOVEMENT_MAX, GET_MAX_MOVE(ch));
  MSDPSetNumber(d, eMSDP_AC, compute_armor_class(NULL, ch, FALSE, MODE_ARMOR_CLASS_NORMAL));

  if (pOpponent != NULL)
  {
    char opponent_buf[255];
    int hit_points = (GET_HIT(pOpponent) * 100) / GET_MAX_HIT(pOpponent);
    MSDPSetNumber(d, eMSDP_OPPONENT_HEALTH, hit_points);
    MSDPSetNumber(d, eMSDP_OPPONENT_HEALTH_MAX, 100);
    MSDPSetNumber(d, eMSDP_OPPONENT_LEVEL, GET_LEVEL(pOpponent));
    snprintf(opponent_buf, sizeof(opponent_buf), "%s", PERS(pOpponent, ch));
    strip_colors(opponent_buf);
    MSDPSetString(d, eMSDP_OPPONENT_NAME, opponent_buf);

    if (tank != NULL && tank != ch)
    {
      snprintf(opponent_buf, sizeof(opponent_buf), "%s", PERS(tank, ch));
      strip_colors(opponent_buf);
      MSDPSetString(d, eMSDP_TANK_NAME, opponent_buf);
      MSDPSetNumber(d, eMSDP_TANK_HEALTH, (GET_HIT(tank) * 100) / GET_MAX_HIT(tank));
      MSDPSetNumber(d, eMSDP_TANK_HEALTH_MAX, 100);
    }
  }
  else
  {
    MSDPSetNumber(d, eMSDP_OPPONENT_HEALTH, 0);
    MSDPSetNumber(d, eMSDP_OPPONENT_LEVEL, 0);
    MSDPSetString(d, eMSDP_OPPONENT_NAME, "");
    MSDPSetString(d, eMSDP_TANK_NAME, "");
    MSDPSetNumber(d, eMSDP_TANK_HEALTH, 0);
    MSDPSetNumber(d, eMSDP_TANK_HEALTH_MAX, 0);
  }

  send_room_change_msdp_variables(d);
}

void update_msdp_all(struct char_data *ch)
{
  if (!ch || IS_NPC(ch) || !ch->desc || ch->desc->character != ch)
    return;

  update_msdp_descriptor(ch->desc, ch);
}

/* Build structured JSON before serializing so long text cannot leave partial JSON. */
static void append_msdp_quest_target(struct json_object *targets, int target_id,
                                     const char *target_name)
{
  struct json_object *target = json_object_new_object();
  json_object_object_add(target, "id", json_object_new_int(target_id));
  json_object_object_add(target, "name",
                         json_object_new_string(target_name ? target_name : "Unknown"));
  json_object_array_add(targets, target);
}

static void update_msdp_quest_info(struct descriptor_data *d, struct char_data *ch)
{
  int index;
  struct json_object *quests;
  const char *quest_info;

  if (!d || !ch)
    return;

  quests = json_object_new_array();

  for (index = 0; index < MAX_CURRENT_QUESTS; index++)
  {
    qst_rnum rnum;
    int required;
    int remaining;
    int completed;
    int time_remaining;
    struct json_object *entry, *progress, *targets, *commands;
    const char *type_name = "Unknown";

    if (GET_QUEST(ch, index) == NOTHING)
      continue;

    rnum = real_quest(GET_QUEST(ch, index));
    if (rnum == NOTHING)
      continue;

    required = QST_QUANTITY(rnum);
    if (required < 1)
      required = 1;

    remaining = GET_QUEST_COUNTER(ch, index);
    if (remaining < 0)
      remaining = 0;
    if (remaining > required)
      remaining = required;

    completed = required - remaining;
    time_remaining = GET_QUEST_TIME(ch, index);

    if (QST_TYPE(rnum) >= 0 && QST_TYPE(rnum) < NUM_AQ_TYPES)
      type_name = quest_types[QST_TYPE(rnum)];

    targets = json_object_new_array();
    switch (QST_TYPE(rnum))
    {
    case AQ_OBJ_FIND:
    case AQ_OBJ_RETURN:
    {
      obj_rnum target_obj = real_object(QST_TARGET(rnum));
      const char *target_name = (target_obj != NOTHING)
                                    ? obj_proto[target_obj].short_description
                                    : "Unknown Object";
      append_msdp_quest_target(targets,
                               QST_TARGET(rnum), target_name);
      break;
    }
    case AQ_ROOM_FIND:
    case AQ_ROOM_CLEAR:
    {
      room_rnum target_room = real_room(QST_TARGET(rnum));
      const char *target_name =
          (target_room != NOWHERE) ? world[target_room].name : "Unknown Room";
      append_msdp_quest_target(targets,
                               QST_TARGET(rnum), target_name);
      break;
    }
    case AQ_MOB_FIND:
    case AQ_MOB_KILL:
    case AQ_MOB_SAVE:
    case AQ_DIALOGUE:
    {
      mob_rnum target_mob = real_mobile(QST_TARGET(rnum));
      const char *target_name = (target_mob != NOBODY)
                                    ? mob_proto[target_mob].player.short_descr
                                    : "Unknown Mob";
      append_msdp_quest_target(targets,
                               QST_TARGET(rnum), target_name);
      break;
    }
    case AQ_MOB_MULTI_KILL:
    {
      if (QST_KLIST(rnum) && *QST_KLIST(rnum))
      {
        char kill_list_copy[MAX_STRING_LENGTH] = {'\0'};
        char *mob_vnum_str;

        snprintf(kill_list_copy, sizeof(kill_list_copy), "%s", QST_KLIST(rnum));
        mob_vnum_str = strtok(kill_list_copy, ",");
        while (mob_vnum_str)
        {
          mob_vnum mvnum = atoi(mob_vnum_str);
          mob_rnum target_mob = real_mobile(mvnum);
          const char *target_name = (target_mob != NOBODY)
                                        ? mob_proto[target_mob].player.short_descr
                                        : "Unknown Mob";
          append_msdp_quest_target(targets, mvnum,
                                   target_name);
          mob_vnum_str = strtok(NULL, ",");
        }
      }
      break;
    }
    case AQ_WILD_FIND:
    {
      char coord_target[64] = {'\0'};
      snprintf(coord_target, sizeof(coord_target), "X:%d Y:%d", QST_COORD_X(rnum),
               QST_COORD_Y(rnum));
      append_msdp_quest_target(targets,
                               QST_TARGET(rnum), coord_target);
      break;
    }
    case AQ_GIVE_GOLD:
    {
      char gold_target[64] = {'\0'};
      snprintf(gold_target, sizeof(gold_target), "%d gold", QST_TARGET(rnum));
      append_msdp_quest_target(targets,
                               QST_TARGET(rnum), gold_target);
      break;
    }
    default:
    {
      char numeric_target[64] = {'\0'};
      snprintf(numeric_target, sizeof(numeric_target), "Target %d", QST_TARGET(rnum));
      append_msdp_quest_target(targets,
                               QST_TARGET(rnum), numeric_target);
      break;
    }
    }

    entry = json_object_new_object();
    json_object_object_add(entry, "slot", json_object_new_int(index));
    json_object_object_add(entry, "vnum", json_object_new_int(QST_NUM(rnum)));
    json_object_object_add(entry, "name",
                           json_object_new_string(QST_NAME(rnum) ? QST_NAME(rnum) : "Unknown"));
    json_object_object_add(entry, "type", json_object_new_string(type_name));
    json_object_object_add(entry, "description",
                           json_object_new_string(QST_DESC(rnum) ? QST_DESC(rnum) : ""));
    json_object_object_add(entry, "info",
                           json_object_new_string(QST_INFO(rnum) ? QST_INFO(rnum) : ""));
    progress = json_object_new_object();
    json_object_object_add(progress, "remaining", json_object_new_int(remaining));
    json_object_object_add(progress, "required", json_object_new_int(required));
    json_object_object_add(progress, "completed", json_object_new_int(completed));
    json_object_object_add(entry, "progress", progress);
    json_object_object_add(entry, "time_remaining", json_object_new_int(time_remaining));
    json_object_object_add(entry, "targets", targets);
    commands = json_object_new_array();
    if (QST_TYPE(rnum) == AQ_DIALOGUE)
    {
      if (aquest_table[rnum].diplomacy_dc > 0)
        json_object_array_add(commands, json_object_new_string("convince"));
      if (aquest_table[rnum].intimidate_dc > 0)
        json_object_array_add(commands, json_object_new_string("threaten"));
      if (aquest_table[rnum].bluff_dc > 0)
        json_object_array_add(commands, json_object_new_string("beguile"));
    }
    json_object_object_add(entry, "dialogue_commands", commands);
    json_object_array_add(quests, entry);
  }

  quest_info = json_object_to_json_string_ext(quests, JSON_C_TO_STRING_PLAIN);
  /* Leave room for the variable name and telnet framing; never send broken JSON. */
  if (strlen(quest_info) + 64 < MAX_VARIABLE_LENGTH)
    MSDPSetString(d, eMSDP_QUEST_INFO, quest_info);
  else
    log("SYSERR: QUEST_INFO exceeds MSDP payload limit for %s", GET_NAME(ch));
  json_object_put(quests);
}

/* KaVir's plugin*/
void update_msdp_room(struct char_data *ch)
{
  const char MsdpVar = (char)MSDP_VAR;
  const char MsdpVal = (char)MSDP_VAL;

  extern const char *dirs[];
  extern const char *sector_types[];

  int door;

  char buf2[3 * MAX_STRING_LENGTH + 512] = {'\0'};
  char room_exits[MAX_STRING_LENGTH] = {'\0'};
  char room_doors[MAX_STRING_LENGTH] = {'\0'};

  /* MSDP */

  buf2[0] = '\0';
  if (ch && ch->desc)
  {
    /* Location information */
    if (IN_ROOM(ch) != NOWHERE && VALID_ROOM_RNUM(IN_ROOM(ch)))
    {
      room_rnum room = IN_ROOM(ch);
      zone_rnum zone = GET_ROOM_ZONE(room);
      const char *zone_name = "Unknown";

      if (zone != NOWHERE && zone >= 0 && zone <= top_of_zone_table && zone_table[zone].name)
        zone_name = zone_table[zone].name;

      /* Format for the room data is:
       * ROOM
       *   VNUM
       *   NAME
       *   AREA
       *   COORDS
       *     X
       *     Y
       *     Z
       *   TERRAIN
       *   EXITS
       *     'n'
       *       vnum for room to the north
       *     's'
       *       vnum for room to the south
       *     etc.
       *   DOORS
       *     'n'
       *       keyword for door to the north
       *     's'
       *       keyword for door to the south
       *     etc.
       **/
      room_exits[0] = '\0';
      room_doors[0] = '\0';
      for (door = 0; door < DIR_COUNT; door++)
      {
        char buf3[MAX_STRING_LENGTH] = {'\0'};
        char buf4[MAX_STRING_LENGTH] = {'\0'};

        if (!EXIT(ch, door) || EXIT(ch, door)->to_room == NOWHERE)
          continue;

        snprintf(buf3, sizeof(buf3), "%c%s%c%d%c", MsdpVar, dirs[door], MsdpVal,
                 GET_ROOM_VNUM(EXIT(ch, door)->to_room), '\0');
        //          send_to_char(ch, "DEBUG: %s\r\n", buf3);
        strlcat(room_exits, buf3, sizeof(room_exits));
        if (!EXIT_FLAGGED(EXIT(ch, door), EX_ISDOOR))
          continue;
        snprintf(buf4, sizeof(buf4), "%c%s%c%s%c", MsdpVar, dirs[door], MsdpVal,
                 EXIT(ch, door)->keyword, '\0');
        strlcat(room_doors, buf4, sizeof(room_doors));
      }

      //        send_to_char(ch, "DEBUG: %s\r\n", room_exits);

      /* Build the ROOM table.  */
      snprintf(buf2, sizeof(buf2),
               "%cVNUM"
               "%c%d"
               "%cNAME"
               "%c%s"
               "%cAREA"
               "%c%s"
               "%cENVIRONMENT"
               "%c%s"
               "%cCOORDS"
               "%c%c"
               "%cX"
               "%c%d"
               "%cY"
               "%c%d"
               "%cZ"
               "%c%d%c"
               "%cTERRAIN"
               "%c%s"
               "%cEXITS"
               "%c%c%s%c"
               "%cDOORS"
               "%c%c%s%c",
               MsdpVar, MsdpVal, GET_ROOM_VNUM(room), MsdpVar, MsdpVal,
               world[room].name ? world[room].name : "An Unnamed Location", MsdpVar, MsdpVal,
               zone_name, MsdpVar, MsdpVal,
               (IS_WILDERNESS_VNUM(GET_ROOM_VNUM(room)) ? "Wilderness" : "Room"), MsdpVar, MsdpVal,
               MSDP_TABLE_OPEN, MsdpVar, MsdpVal, world[room].coords[X_COORD], MsdpVar, MsdpVal,
               world[room].coords[Y_COORD], MsdpVar, MsdpVal, 0, MSDP_TABLE_CLOSE, MsdpVar, MsdpVal,
               sector_types[world[room].sector_type], MsdpVar, MsdpVal, MSDP_TABLE_OPEN, room_exits,
               MSDP_TABLE_CLOSE, MsdpVar, MsdpVal, MSDP_TABLE_OPEN, room_doors, MSDP_TABLE_CLOSE);

      strip_colors(buf2);
      MSDPSetTable(ch->desc, eMSDP_ROOM, buf2);
      update_msdp_automap(ch->desc, ch);
      update_msdp_graphic_map(ch->desc, ch);
    }
  }
}

static void msdp_update(void)
{
  const char MsdpVar = (char)MSDP_VAR;
  const char MsdpVal = (char)MSDP_VAL;

  extern const char *dirs[];
  extern const char *sector_types[];

  struct descriptor_data *d;
  int PlayerCount = 0;
  int door, sector;
  // int damage_bonus = 0;

  for (d = descriptor_list; d; d = d->next)
  {
    char buf[MAX_STRING_LENGTH] = {'\0'};
    char sectors[MAX_STRING_LENGTH] = {'\0'};
    char sector_buf[80];

    char room_exits[MAX_STRING_LENGTH] = {'\0'};

    struct char_data *ch = d->character;
    if (ch && !IS_NPC(ch) && d->connected == CON_PLAYING)
    {
      struct char_data *pOpponent = FIGHTING(ch);
      struct char_data *tank = NULL;

      if (pOpponent)
      {
        tank = FIGHTING(pOpponent);
      }

      ++PlayerCount;

      MSDPSetString(d, eMSDP_CHARACTER_NAME, GET_NAME(ch));
      MSDPSetString(d, eMSDP_TITLE, GET_TITLE(ch) ? GET_TITLE(ch) : "");
      MSDPSetString(d, eMSDP_ALIGNMENT, get_align_by_num(GET_ALIGNMENT(ch)));
      MSDPSetNumber(d, eMSDP_EXPERIENCE, GET_EXP(ch));
      MSDPSetNumber(d, eMSDP_EXPERIENCE_TNL, level_exp(ch, GET_LEVEL(ch) + 1) - GET_EXP(ch));
      MSDPSetNumber(d, eMSDP_EXPERIENCE_MAX,
                    level_exp(ch, GET_LEVEL(ch) + 1) - level_exp(ch, GET_LEVEL(ch)));

      MSDPSetNumber(d, eMSDP_HEALTH, GET_HIT(ch));
      MSDPSetNumber(d, eMSDP_HEALTH_MAX, GET_MAX_HIT(ch));
      MSDPSetNumber(d, eMSDP_LEVEL, GET_LEVEL(ch));

      MSDPSetNumber(d, eMSDP_STR, GET_STR(ch));
      MSDPSetNumber(d, eMSDP_INT, GET_INT(ch));
      MSDPSetNumber(d, eMSDP_WIS, GET_WIS(ch));
      MSDPSetNumber(d, eMSDP_DEX, GET_DEX(ch));
      MSDPSetNumber(d, eMSDP_CON, GET_CON(ch));
      MSDPSetNumber(d, eMSDP_CHA, GET_CHA(ch));
      MSDPSetNumber(d, eMSDP_FORTITUDE, compute_mag_saves(ch, SAVING_FORT, 0));
      MSDPSetNumber(d, eMSDP_REFLEX, compute_mag_saves(ch, SAVING_REFL, 0));
      MSDPSetNumber(d, eMSDP_WILLPOWER, compute_mag_saves(ch, SAVING_WILL, 0));

      snprintf(buf, sizeof(buf), "%s", position_types[GET_POS(ch)]);
      strip_colors(buf);
      MSDPSetString(d, eMSDP_POSITION, buf);

      /* Affects */
      update_msdp_affects(ch);

      /* Actions */
      update_msdp_actions(ch);

      /* Group */
      update_msdp_group(ch);

      /* Inventory */
      update_msdp_inventory(ch);

      /* Subscriptions may start after login; keep ammunition current after
       * every shot, pouch change, preference change, or weapon swap. */
      update_msdp_ammo_status(ch);
  clan_web_update(ch,false);

      /* Quests */
      update_msdp_quest_info(d, ch);

      /* Room contents can change while this player stays in place. */
      update_msdp_room_contents(ch);

      /* Room */
      update_msdp_room(ch);
      update_msdp_automap(d, ch);
      update_msdp_graphic_map(d, ch);

      /* gotta adjust compute_hit_damage() so it doesn't send messages randomly */
      /*
      if (is_using_ranged_weapon(ch, TRUE))
        damage_bonus = compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE,
                                          NO_DICEROLL, MODE_NORMAL_HIT, FALSE, ATTACK_TYPE_RANGED);
      else
        damage_bonus = compute_hit_damage(ch, ch, TYPE_UNDEFINED_WTYPE,
                                          NO_DICEROLL, MODE_NORMAL_HIT, FALSE, ATTACK_TYPE_PRIMARY);
      MSDPSetNumber(d, eMSDP_DAMAGE_BONUS, damage_bonus);
       */
      MSDPSetNumber(d, eMSDP_ATTACK_BONUS, compute_attack_bonus(ch, ch, ATTACK_TYPE_PRIMARY));

      snprintf(buf, sizeof(buf), "%s", race_list[GET_RACE(ch)].type);
      strip_colors(buf);
      MSDPSetString(d, eMSDP_RACE, buf);

      // sprinttype(ch->player.chclass, CLSLIST_NAME, buf, sizeof (buf));
      snprintf(buf, sizeof(buf), "%s", CLSLIST_NAME(ch->player.chclass));
      strip_colors(buf);
      MSDPSetString(d, eMSDP_CLASS, buf);

      /* Location information */
      /*  Only update room stuff if they've changed room */
      if (IN_ROOM(ch) != NOWHERE &&
          GET_ROOM_VNUM(IN_ROOM(ch)) != d->pProtocol->pVariables[eMSDP_ROOM_VNUM]->ValueInt)
      {
        /* Format for the room data is:
         * ROOM
         *   VNUM
         *   NAME
         *   AREA
         *   COORDS
         *     X
         *     Y
         *     Z
         *   TERRAIN
         *   EXITS
         *     'n'
         *       vnum for room to the north
         *     's'
         *       vnum for room to the south
         *     etc.
         **/
        room_exits[0] = '\0';
        for (door = 0; door < DIR_COUNT; door++)
        {
          char buf3[MAX_STRING_LENGTH] = {'\0'};

          if (!EXIT(ch, door) || EXIT(ch, door)->to_room == NOWHERE)
            continue;

          snprintf(buf3, sizeof(buf3), "%c%s%c%d%c", MsdpVar, dirs[door], MsdpVal,
                   GET_ROOM_VNUM(EXIT(ch, door)->to_room), '\0');
          //          send_to_char(ch, "DEBUG: %s\r\n", buf3);
          strlcat(room_exits, buf3, sizeof(room_exits));
        }

        // Sectors
        // ector_buf, "%c", MSDP_TABLE_OPEN);
        // strlcat(sectors, sector_buf, sizeof(sectors));
        for (sector = 0; sector < NUM_ROOM_SECTORS; sector++)
        {
          sector_buf[0] = '\0';
          snprintf(sector_buf, sizeof(sector_buf), "%c%s%c%d", MsdpVar, sector_types[sector],
                   MsdpVal, sector);
          strlcat(sectors, sector_buf, sizeof(sectors));
        }
        // snprintf(sector_buf, sizeof(sector_buf), "%c", MSDP_TABLE_CLOSE);
        // strlcat(sectors, sector_buf, sizeof(sectors));

        MSDPSetTable(d, eMSDP_SECTORS, sectors);
        // End Sectors

        //        send_to_char(ch, "DEBUG: %s\r\n", buf2);

        MSDPSetString(d, eMSDP_AREA_NAME, zone_table[GET_ROOM_ZONE(IN_ROOM(ch))].name);

        MSDPSetString(d, eMSDP_ROOM_NAME, world[IN_ROOM(ch)].name);
        MSDPSetTable(d, eMSDP_ROOM_EXITS, room_exits);
        MSDPSetNumber(d, eMSDP_ROOM_VNUM, GET_ROOM_VNUM(IN_ROOM(ch)));
      } /*end location info*/

      MSDPSetNumber(d, eMSDP_PSP, GET_PSP(ch));
      MSDPSetNumber(d, eMSDP_PSP_MAX, GET_MAX_PSP(ch));
      MSDPSetNumber(d, eMSDP_WIMPY, GET_WIMP_LEV(ch));
      MSDPSetNumber(d, eMSDP_MONEY, GET_GOLD(ch));
      MSDPSetNumber(d, eMSDP_MOVEMENT, GET_MOVE(ch));
      MSDPSetNumber(d, eMSDP_MOVEMENT_MAX, GET_MAX_MOVE(ch));
      MSDPSetNumber(d, eMSDP_AC, compute_armor_class(NULL, ch, FALSE, MODE_ARMOR_CLASS_NORMAL));

      /* This would be better moved elsewhere? */
      if (pOpponent != NULL)
      {
        char buf[255];
        int hit_points = (GET_HIT(pOpponent) * 100) / GET_MAX_HIT(pOpponent);
        MSDPSetNumber(d, eMSDP_OPPONENT_HEALTH, hit_points);
        MSDPSetNumber(d, eMSDP_OPPONENT_HEALTH_MAX, 100);
        MSDPSetNumber(d, eMSDP_OPPONENT_LEVEL, GET_LEVEL(pOpponent));
        snprintf(buf, sizeof(buf), "%s", PERS(pOpponent, ch));
        strip_colors(buf);
        MSDPSetString(d, eMSDP_OPPONENT_NAME, buf);

        if (tank != NULL && tank != ch)
        {
          snprintf(buf, sizeof(buf), "%s", PERS(tank, ch));
          strip_colors(buf);
          MSDPSetString(d, eMSDP_TANK_NAME, buf);
          MSDPSetNumber(d, eMSDP_TANK_HEALTH, (GET_HIT(tank) * 100) / GET_MAX_HIT(tank));
          MSDPSetNumber(d, eMSDP_TANK_HEALTH_MAX, 100);
        }
      }
      else /* Clear the values */
      {
        MSDPSetNumber(d, eMSDP_OPPONENT_HEALTH, 0);
        MSDPSetNumber(d, eMSDP_OPPONENT_LEVEL, 0);
        MSDPSetString(d, eMSDP_OPPONENT_NAME, "");
        MSDPSetString(d, eMSDP_TANK_NAME, "");
        MSDPSetNumber(d, eMSDP_TANK_HEALTH, 0);
        MSDPSetNumber(d, eMSDP_TANK_HEALTH_MAX, 0);
      }

      update_msdp_room_quests(ch);
      MSDPUpdate(d);
    }

    /* Clear the private report after logout/switching, without publishing stale
     * values for unrelated variables while the descriptor is at an account menu. */
    if ((!ch || IS_NPC(ch) || d->connected != CON_PLAYING) && d->pProtocol &&
        d->pProtocol->pVariables && d->pProtocol->pVariables[eMSDP_CLAN_PROGRESS]->bReport)
    {
      clan_web_descriptor_update(d, false);
      MSDPFlush(d, eMSDP_CLAN_PROGRESS);
    }

    /* Ideally this should be called once at startup, and again whenever
     * someone leaves or joins the mud.  But this works, and it keeps the
     * snippet simple.  Optimise as you see fit.
     */
    MSSPSetPlayers(PlayerCount);
  }
}
#undef MODE_NORMAL_HIT
#undef MODE_DISPLAY_PRIMARY
#undef MODE_DISPLAY_OFFHAND
#undef MODE_DISPLAY_RANGED
