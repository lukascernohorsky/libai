/* SPDX-License-Identifier: Apache-2.0 */
#include "llama_provider.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
typedef struct {
    size_t count;
    char ids[4][64];
    size_t lengths[4];
} capture;
static int sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    capture *c=arg;
    if(event!=IDE_PROVIDER_MODEL || c->count>=4 || text.len>=sizeof c->ids[0]) return -1;
    memcpy(c->ids[c->count],text.data,text.len);
    c->ids[c->count][text.len]=0;
    c->lengths[c->count++]=text.len;
    return 0;
}
int main(void)
{
    const char models[]="{\"object\":\"list\",\"data\":["
        "{\"object\":\"model\",\"id\":\"local/\\u010desk\\u00fd:q4\",\"owned_by\":\"local\"},"
        "{\"created\":123,\"id\":\"local/\\u65e5\\u672c:latest\"},"
        "{\"id\":\"local/another:q8\",\"meta\":{\"family\":\"llama\"}},"
        "{\"id\":\"local/another:q8\"}]}";
    const char *const names[]={("local/\xc4\x8d" "esk\xc3\xbd:q4"),
        "local/\xe6\x97\xa5\xe6\x9c\xac:latest",
        "local/another:q8","local/another:q8"};
    capture c={0};
    CHECK(libai_llama_models_decode(models,strlen(models),sink,&c)==IDE_PROVIDER_OK && c.count==4);
    for(size_t i=0;i<4;i++) CHECK(c.lengths[i]==strlen(names[i]) && !strcmp(c.ids[i],names[i]));
    const char empty[]="{\"object\":\"list\",\"data\":[]}";
    c=(capture){0};
    CHECK(libai_llama_models_decode(empty,strlen(empty),sink,&c)==IDE_PROVIDER_OK && !c.count);
    const char next[]="{\"data\":[{\"id\":\"next:latest\"}]}";
    CHECK(libai_llama_models_decode(next,strlen(next),sink,&c)==IDE_PROVIDER_OK && c.count==1);
    CHECK(c.lengths[0]==strlen("next:latest") && !strcmp(c.ids[0],"next:latest"));
    CHECK(libai_llama_models_decode(next,strlen(next),NULL,&c)==IDE_PROVIDER_INVALID);
    return 0;
}
