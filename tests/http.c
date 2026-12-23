/* SPDX-License-Identifier: Apache-2.0 */
#include "http.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"failure line %d\n",__LINE__);return 1;}}while(0)
static int sink(const char *p,size_t n,void *arg)
{
    (void)p; *(size_t *)arg+=n;return 0;
}
static int reject_sink(const char *p,size_t n,void *arg)
{
    (void)p; (void)n;
    ++*(size_t *)arg;
    return -1;
}
int main(int argc,char **argv)
{
    size_t n=0;long status=0;
    CHECK(!ide_http_init());
    CHECK(ide_http_request("file:///etc/passwd",NULL,0,100,100,sink,&n,&status)==IDE_HTTP_INVALID);
    CHECK(ide_http_request("http://user:pass@localhost/",NULL,0,100,100,sink,&n,&status)==IDE_HTTP_INVALID);
    CHECK(ide_http_request("http://localhost/?secret=1",NULL,0,100,100,sink,&n,&status)==IDE_HTTP_INVALID);
    CHECK(ide_http_request("http://localhost/#fragment",NULL,0,100,100,sink,&n,&status)==IDE_HTTP_INVALID);
    CHECK(ide_http_request("http://localhost/\\path",NULL,0,100,100,sink,&n,&status)==IDE_HTTP_INVALID);
    CHECK(ide_http_request("http://localhost/\n",NULL,0,100,100,sink,&n,&status)==IDE_HTTP_INVALID);
    CHECK(ide_http_request("http://localhost/",NULL,1,100,100,sink,&n,&status)==IDE_HTTP_INVALID);
    CHECK(ide_http_request("http://localhost/",NULL,0,0,100,sink,&n,&status)==IDE_HTTP_INVALID);
    ide_cancel cancel;
    ide_cancel_init(&cancel);
    ide_cancel_request(&cancel);
    CHECK(ide_http_request_cancel("http://localhost/",NULL,0,100,100,sink,&n,&status,&cancel)==IDE_HTTP_CANCELLED);
    CHECK(n==0 && status==0);
    if(argc==2) {
        char url[256];
        CHECK(snprintf(url,sizeof url,"%s/ok",argv[1])>0);
        CHECK(ide_http_request(url,"{}",2,5000,100,sink,&n,&status)==IDE_HTTP_OK);
        CHECK(status==200 && n==6);
        n=0;
        CHECK(ide_http_request(url,NULL,0,5000,3,sink,&n,&status)==IDE_HTTP_LIMIT);
        CHECK(snprintf(url,sizeof url,"%s/redirect",argv[1])>0);
        CHECK(ide_http_request(url,NULL,0,5000,100,sink,&n,&status)==IDE_HTTP_STATUS && status==302);
        n=0;
        CHECK(snprintf(url,sizeof url,"%s/timeout",argv[1])>0);
        CHECK(ide_http_request(url,NULL,0,200,100,sink,&n,&status)==IDE_HTTP_TIMEOUT);
        CHECK(n==0);
        CHECK(snprintf(url,sizeof url,"%s/short-body",argv[1])>0);
        CHECK(ide_http_request(url,NULL,0,5000,100,sink,&n,&status)==IDE_HTTP_TRANSPORT);
        n=0;
        CHECK(snprintf(url,sizeof url,"%s/ok",argv[1])>0);
        CHECK(ide_http_request(url,NULL,0,5000,100,reject_sink,&n,&status)==IDE_HTTP_SINK);
        CHECK(n==1);
        n=0;
        CHECK(ide_http_request(url,NULL,0,5000,6,sink,&n,&status)==IDE_HTTP_OK);
        CHECK(n==6 && status==200);
    }
    ide_http_cleanup();return 0;
}
