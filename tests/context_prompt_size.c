/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main(void)
{
    const char system[]="Guide";
    const char user[]="\xc4\x8d" "aj\n";
    const char assistant[]="\"JSON\"";
    const char unicode[]="\xe6\x97\xa5\xe6\x9c\xac";
    ide_provider_message messages[]={
        {IDE_PROVIDER_SYSTEM,{system,sizeof system-1}},
        {IDE_PROVIDER_USER,{user,sizeof user-1}},
        {IDE_PROVIDER_ASSISTANT,{assistant,sizeof assistant-1}},
        {IDE_PROVIDER_ASSISTANT,{"",0}},
        {IDE_PROVIDER_USER,{unicode,sizeof unicode-1}},
        {IDE_PROVIDER_SYSTEM,{NULL,0}}
    };
    libai_context_prompt_size size;
    CHECK(!libai_context_measure_prompt(NULL,0,&size) && !size.messages && !size.text_bytes);
    CHECK(!libai_context_measure_prompt(messages,6,&size));
    CHECK(size.messages==6 && size.text_bytes==22);
    CHECK(size.system_messages==2 && size.system_bytes==5);
    CHECK(size.user_messages==2 && size.user_bytes==11);
    CHECK(size.assistant_messages==2 && size.assistant_bytes==6);
    const ide_chat_message request[]={
        {IDE_CHAT_SYSTEM,{system,sizeof system-1}},
        {IDE_CHAT_USER,{user,sizeof user-1}},
        {IDE_CHAT_ASSISTANT,{assistant,sizeof assistant-1}},
        {IDE_CHAT_ASSISTANT,{"",0}},
        {IDE_CHAT_USER,{unicode,sizeof unicode-1}},
        {IDE_CHAT_SYSTEM,{NULL,0}}
    };
    char json[512]; size_t json_len;
    CHECK(!ide_chat_request((ide_chat_text){"local",5},request,6,0,json,sizeof json,&json_len));
    CHECK(json_len>size.text_bytes); /* Encoding and escaping are not content lengths. */
    /* A subsequent local calibration can use the same measured request size
     * with the corresponding measured input count, not the JSON length. */
    libai_context_calibration cal={0};
    CHECK(libai_context_calibration_observe(&cal,size.text_bytes,
        (libai_token_usage){11,3,3})==1);
    size_t estimate;
    CHECK(!libai_context_calibration_estimate(&cal,44,&estimate) && estimate==22);
    CHECK(!libai_context_measure_prompt(messages,3,&size) &&
        size.messages==3 && size.text_bytes==16 && size.user_bytes==5);
    CHECK(!libai_context_measure_prompt(messages+3,1,&size) &&
        size.messages==1 && !size.text_bytes && size.assistant_messages==1);
    CHECK(libai_context_measure_prompt(NULL,1,&size)==-1 && !size.messages && !size.text_bytes);
    CHECK(libai_context_measure_prompt(messages,6,NULL)==-1);
    return 0;
}
