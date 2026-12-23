/* SPDX-License-Identifier: Apache-2.0 */
#include "ndjson.h"
static int record(void *ctx,const char *data,size_t len)
{ (void)ctx; (void)data; (void)len; return 0; }
int main(void)
{
    ide_ndjson s;
    char buf[8];
    ide_ndjson_init(NULL,buf,sizeof buf);
    if (!ide_ndjson_feed(NULL,"x",1,record,NULL)) return 1;
    if (!ide_ndjson_finish(NULL)) return 2;
    ide_ndjson_init(&s,buf,sizeof buf);
    if (!ide_ndjson_feed(&s,NULL,1,record,NULL)) return 3;
    ide_ndjson_init(&s,buf,sizeof buf);
    if (!ide_ndjson_feed(&s,"x",1,NULL,NULL)) return 4;
    ide_ndjson_init(&s,NULL,8);
    if (!ide_ndjson_feed(&s,"x",1,record,NULL)) return 5;
    return 0;
}
