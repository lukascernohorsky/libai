/* SPDX-License-Identifier: Apache-2.0 */
#include "ollama_request.h"
int ide_ollama_request(ide_ollama_text model, const ide_ollama_message *m,
    size_t count, int stream, char *out, size_t cap, size_t *len)
{
    return ide_chat_request(model, m, count, stream, out, cap, len);
}

int libai_ollama_request_options(ide_ollama_text model,
    const ide_ollama_message *m,size_t count,int stream,
    libai_ollama_generation_options opts,char *out,size_t cap,size_t *len)
{
    return libai_ollama_request_sampling(model,m,count,stream,opts,
        (libai_sampling_options){0},out,cap,len);
}
