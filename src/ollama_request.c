/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_request.h"
#include "json.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
int ide_ollama_request(ide_ollama_text model, const ide_ollama_message *m,
    size_t count, int stream, char *out, size_t cap, size_t *len)
{
    return ide_chat_request(model, m, count, stream, out, cap, len);
}

int libai_ollama_request_options(ide_ollama_text model,
    const ide_ollama_message *m,size_t count,int stream,
    libai_ollama_generation_options opts,char *out,size_t cap,size_t *len)
{
    if (!len) return -1;
    *len=0;
    if (opts.context_tokens>INT_MAX || opts.output_tokens>INT_MAX) return -1;
    if (ide_ollama_request(model,m,count,stream,out,cap,len)) return -1;
    if (!opts.context_tokens && !opts.output_tokens) return 0;
    size_t start=*len-1;
    char suffix[128];
    int n;
    if (opts.context_tokens && opts.output_tokens)
        n=snprintf(suffix,sizeof suffix,",\"options\":{\"num_ctx\":%zu,\"num_predict\":%zu}}",
            opts.context_tokens,opts.output_tokens);
    else if (opts.context_tokens)
        n=snprintf(suffix,sizeof suffix,",\"options\":{\"num_ctx\":%zu}}",opts.context_tokens);
    else
        n=snprintf(suffix,sizeof suffix,",\"options\":{\"num_predict\":%zu}}",opts.output_tokens);
    *len=0;
    if (n<0 || (size_t)n>=sizeof suffix || (out && (size_t)n>=cap-start) ||
        (size_t)n>IDE_JSON_MAX_BYTES-start) return -1;
    if(out) memcpy(out+start,suffix,(size_t)n+1);
    *len=start+(size_t)n;
    return 0;
}
