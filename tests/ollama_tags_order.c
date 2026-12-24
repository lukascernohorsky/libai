/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_tags.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
typedef struct {
    size_t count;
    char names[3][64];
    size_t lengths[3];
} capture;
static int sink(ide_provider_event event,ide_provider_text text,void *arg)
{
    capture *c=arg;
    if(event!=IDE_PROVIDER_MODEL || c->count>=3 || text.len>=sizeof c->names[0]) return -1;
    memcpy(c->names[c->count],text.data,text.len);
    c->names[c->count][text.len]=0;
    c->lengths[c->count++]=text.len;
    return 0;
}
int main(void)
{
    const char first[]="{\"models\":[{\"name\":\"llama3.2:3b\",\"size\":12},"
        "{\"modified_at\":\"2026-01-01\",\"name\":\"qwen2.5:7b\"},"
        "{\"name\":\"local-cz:latest\",\"details\":{\"family\":\"llama\"}}]}";
    const char second[]="{\"models\":[{\"name\":\"another:latest\"}]}";
    const char *const names[]={"llama3.2:3b","qwen2.5:7b","local-cz:latest"};
    capture c={0};
    CHECK(ide_ollama_tags_decode(first,strlen(first),sink,&c)==IDE_PROVIDER_OK && c.count==3);
    for(size_t i=0;i<3;i++) CHECK(c.lengths[i]==strlen(names[i]) && !strcmp(c.names[i],names[i]));
    c=(capture){0};
    CHECK(ide_ollama_tags_decode(second,strlen(second),sink,&c)==IDE_PROVIDER_OK && c.count==1);
    CHECK(c.lengths[0]==strlen("another:latest") && !strcmp(c.names[0],"another:latest"));
    /* Model-only replies use the alternate identifier; established name
     * remains preferred regardless of its position in mixed entries. */
    const char mixed[]="{\"models\":[{\"model\":\"fallback:latest\"},"
        "{\"model\":\"underlying:q4\",\"name\":\"display:latest\"},"
        "{\"name\":\"named:latest\",\"model\":\"other:q8\"}]}";
    const char *const mixed_names[]={"fallback:latest","display:latest","named:latest"};
    c=(capture){0};
    CHECK(ide_ollama_tags_decode(mixed,strlen(mixed),sink,&c)==IDE_PROVIDER_OK && c.count==3);
    for(size_t i=0;i<3;i++) CHECK(c.lengths[i]==strlen(mixed_names[i]) && !strcmp(c.names[i],mixed_names[i]));

    return 0;
}
