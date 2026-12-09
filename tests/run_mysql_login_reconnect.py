#!/usr/bin/env python3
"""Exercise the login connection check against a killed MariaDB session."""
from clan_database import ROOT, database
import shlex
import subprocess

source = (ROOT / 'src/mysql.c').read_text()
start = source.index('bool ensure_mysql_connection(')
helper = source[start:source.index('\n}', start) + 2]
with database(migrations=()) as (tmp, socket, sql, client):
    sql("CREATE TABLE account_data (name VARCHAR(80)); INSERT INTO account_data VALUES ('Testaccount')")
    harness = tmp / 'reconnect.c'
    harness.write_text('''#include <mysql.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#define log(...) ((void)fprintf(stderr, __VA_ARGS__))
''' + helper + '''
int main(int argc, char **argv) {
 MYSQL *login, *admin; MYSQL_RES *result; char query[128]; my_bool reconnect=0;
 assert(argc==2);
 login=mysql_init(NULL); admin=mysql_init(NULL); assert(login && admin);
 assert(mysql_real_connect(login,NULL,"root","","clan_test",0,argv[1],0));
 assert(mysql_real_connect(admin,NULL,"root","","clan_test",0,argv[1],0));
 assert(!mysql_options(login, MYSQL_OPT_RECONNECT, &reconnect));
 snprintf(query,sizeof(query),"KILL CONNECTION %lu",mysql_thread_id(login));
 assert(!mysql_query(admin,query));
 assert(ensure_mysql_connection(login,"load_account"));
 assert(!mysql_query(login,"SELECT name FROM account_data WHERE name='Testaccount'"));
 result=mysql_store_result(login); assert(result && mysql_num_rows(result)==1);
 mysql_free_result(result); mysql_close(admin); mysql_close(login);
 return 0;
}
''')
    flags = shlex.split(subprocess.check_output(
        ['pkg-config', '--cflags', '--libs', 'mariadb'], text=True))
    binary = tmp / 'reconnect'
    subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', str(harness),
                    *flags, '-o', str(binary)], check=True)
    subprocess.run([str(binary), str(socket)], check=True)
print('Login connection reconnects after its database session is killed')
