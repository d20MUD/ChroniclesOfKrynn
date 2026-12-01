#define __wrap_main unused_alignment_fixture_main
#include "epic_destiny_phase7a_native.c"
#undef __wrap_main
#include "account.h"
extern MYSQL *conn;
int __wrap_main(int argc,char **argv)
{
 struct char_data *ch;struct account_data account={0};MYSQL_RES *rows;MYSQL_ROW row;char cmd1[]="align evil",cmd2[]="ethos chaotic",cmd3[]="align good";
 assert(argc==2);logfile=stderr;CONFIG_CONFFILE="fixture-missing-config";load_config();
 global_lists=create_list();world_events=create_list();event_init();init_lookup_table();assign_races();assign_feats();load_class_list();load_weapons();load_armor();mag_assign_spells();
 mob_index=calloc(1,sizeof(*mob_index));top_of_mobt=0;mob_index[0].vnum=1;obj_index=calloc(1,sizeof(*obj_index));top_of_objt=0;
 zone_table=calloc(1,sizeof(*zone_table));top_of_zone_table=0;world=calloc(1,sizeof(*world));top_of_world=0;world[0].number=900000;world[0].sector_type=SECT_INSIDE;
 connection.conn=mysql_init(NULL);assert(connection.conn);assert(mysql_real_connect(connection.conn,NULL,"root",NULL,"clan_test",0,argv[1],0));conn=connection.conn;mysql_available=true;
 assert(!mysql_query(conn,"CREATE TABLE account_data(id INT PRIMARY KEY,experience INT NOT NULL) ENGINE=InnoDB"));
 assert(!mysql_query(conn,"CREATE TABLE account_alignment_receipts(player_id BIGINT PRIMARY KEY,account_id INT NOT NULL,target_alignment INT NOT NULL,state ENUM('pending','complete') NOT NULL) ENGINE=InnoDB"));
 assert(!mysql_query(conn,"INSERT INTO account_data VALUES(10,10000)"));
 ch=fixture(501,false);account.id=10;account.experience=10000;ch->desc->account=&account;descriptor_list=ch->desc;GET_ALIGNMENT(ch)=900;
 { char invalid[]="ethos nonsense",empty[]="align";do_accexp(ch,invalid,0,0);do_accexp(ch,empty,0,0);assert(GET_ALIGNMENT(ch)==900 && account.experience==10000); }
 do_accexp(ch,cmd1,0,0);assert(convert_alignment(GET_ALIGNMENT(ch))==LAWFUL_EVIL && account.experience==8000);
 do_accexp(ch,cmd2,0,0);assert(convert_alignment(GET_ALIGNMENT(ch))==CHAOTIC_EVIL && account.experience==6000);
 do_accexp(ch,cmd2,0,0);assert(account.experience==6000);
 saves_before_failure=0;do_accexp(ch,cmd3,0,0);assert(account.experience==4000 && STATE(ch->desc)==CON_CLOSE);
 assert(!mysql_query(conn,"SELECT state FROM account_alignment_receipts WHERE player_id=501"));rows=mysql_store_result(conn);row=mysql_fetch_row(rows);assert(row&&!strcmp(row[0],"pending"));mysql_free_result(rows);
 saves_before_failure=-1;GET_ALIGNMENT(ch)=-900;STATE(ch->desc)=CON_RMOTD;assert(account_alignment_recover(ch));assert(convert_alignment(GET_ALIGNMENT(ch))==CHAOTIC_GOOD);
 assert(!mysql_query(conn,"SELECT state FROM account_alignment_receipts WHERE player_id=501"));rows=mysql_store_result(conn);row=mysql_fetch_row(rows);assert(row&&!strcmp(row[0],"complete"));mysql_free_result(rows);
 assert(account_alignment_recover(ch) && account.experience==4000);
 {
   char input[]="align evil";
   assert(!mysql_query(conn,"CREATE TRIGGER reject_alignment BEFORE UPDATE ON account_alignment_receipts FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='test'"));
   STATE(ch->desc)=CON_PLAYING;do_accexp(ch,input,0,0);
   assert(account.experience==4000 && convert_alignment(GET_ALIGNMENT(ch))==CHAOTIC_GOOD);
   assert(!mysql_query(conn,"SELECT experience FROM account_data WHERE id=10"));rows=mysql_store_result(conn);row=mysql_fetch_row(rows);assert(row && atoi(row[0])==4000);mysql_free_result(rows);
   assert(!mysql_query(conn,"DROP TRIGGER reject_alignment"));
 }
 {
   const char *words[2][3]={{"good","neutral","evil"},{"lawful","neutral","chaotic"}};
   int old,axis,choice,expected,before; char input[40];
   for(old=0;old<9;++old) for(axis=0;axis<2;++axis) for(choice=0;choice<3;++choice) {
     set_alignment(ch,old);STATE(ch->desc)=CON_PLAYING;
     account.experience=100000;assert(!mysql_query(conn,"UPDATE account_data SET experience=100000 WHERE id=10"));
     before=account.experience;snprintf(input,sizeof(input),"%s %s",axis?"ethos":"align",words[axis][choice]);
     expected=axis ? (old/3)*3+choice : choice*3+old%3;
     do_accexp(ch,input,0,0);assert(convert_alignment(GET_ALIGNMENT(ch))==expected);
     assert(account.experience==before-(expected==old?0:2000));
   }
 }
 puts("PASS: all alignment/ethos combinations, no-op, interrupted checkpoint and recovery");return 0;
}
