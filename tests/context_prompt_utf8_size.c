/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>

static void equal_bytes(libai_context_prompt_size a,libai_context_prompt_size b)
{
    assert(a.messages==b.messages && a.text_bytes==b.text_bytes &&
        a.system_messages==b.system_messages && a.system_bytes==b.system_bytes &&
        a.user_messages==b.user_messages && a.user_bytes==b.user_bytes &&
        a.assistant_messages==b.assistant_messages && a.assistant_bytes==b.assistant_bytes);
}
static void equal(libai_context_prompt_utf8_size a,libai_context_prompt_utf8_size b)
{
    equal_bytes(a.size,b.size);
    assert(a.scalars==b.scalars && a.system_scalars==b.system_scalars &&
        a.user_scalars==b.user_scalars && a.assistant_scalars==b.assistant_scalars);
}
/* All 3^5 role assignments, all pairs of message-list boundaries. Include
 * ASCII, null empty message, embedded NUL, two/three/four-byte scalars. */
static void prompt_partitions(void)
{
    const char two[]={(char)0xc5,(char)0xbe,0};
    const char three[]={(char)0xe2,(char)0x82,(char)0xac,'\n'};
    const char four[]={(char)0xf0,(char)0x9f,(char)0x98,(char)0x80};
    const ide_provider_text strings[]={
        {"abc",3},{NULL,0},{two,sizeof(two)},{three,sizeof(three)},{four,sizeof(four)}
    };
    const size_t counts[]={3,0,2,2,1};
    for (unsigned assignment=0;assignment<243u;++assignment) {
        ide_provider_message msgs[5];
        size_t msg_count[3]={0},byte_count[3]={0},cp_count[3]={0};
        unsigned x=assignment;
        for (size_t i=0;i<5;++i) {
            unsigned r=x%3u;
            x/=3u;
            msgs[i]=(ide_provider_message){(ide_provider_role)r,strings[i]};
            ++msg_count[r];
            byte_count[r]+=strings[i].len;
            cp_count[r]+=counts[i];
        }
        libai_context_prompt_utf8_size whole;
        libai_context_prompt_size bytes;
        assert(!libai_context_measure_prompt_utf8(msgs,5,&whole));
        assert(libai_context_prompt_utf8_size_valid(&whole));
        assert(!libai_context_measure_prompt(msgs,5,&bytes));
        equal_bytes(whole.size,bytes);
        assert(whole.size.messages==5 && whole.size.text_bytes==14 && whole.scalars==8);
        assert(whole.size.system_messages==msg_count[0] &&
            whole.size.system_bytes==byte_count[0] && whole.system_scalars==cp_count[0]);
        assert(whole.size.user_messages==msg_count[1] &&
            whole.size.user_bytes==byte_count[1] && whole.user_scalars==cp_count[1]);
        assert(whole.size.assistant_messages==msg_count[2] &&
            whole.size.assistant_bytes==byte_count[2] && whole.assistant_scalars==cp_count[2]);
        for (size_t i=0;i<=5;++i) for(size_t j=i;j<=5;++j) {
            libai_context_prompt_utf8_size a,b,c;
            assert(!libai_context_measure_prompt_utf8(msgs,i,&a));
            assert(!libai_context_measure_prompt_utf8(msgs+i,j-i,&b));
            assert(!libai_context_measure_prompt_utf8(msgs+j,5-j,&c));
            libai_context_prompt_utf8_size saved=b;
            libai_context_prompt_size merged=a.size;
            assert(!libai_context_prompt_size_merge(&merged,&b.size));
            assert(!libai_context_prompt_size_merge(&merged,&c.size));
            equal_bytes(merged,bytes);
            assert(!libai_context_prompt_utf8_size_merge(&a,&b));
            equal(b,saved);
            assert(!libai_context_prompt_utf8_size_merge(&a,&c));
            equal(a,whole);
        }
    }
}

static void invalid_inputs(void)
{
    const libai_context_prompt_utf8_size zero={0};
    libai_context_prompt_utf8_size m=zero;
    const char bad[]={ (char)0xc0,(char)0x80 };
    const char starter[]={ (char)0xe2 };
    const char continuation[]={ (char)0x82,(char)0xac };
    const ide_provider_message malformed[]={
        {IDE_PROVIDER_SYSTEM,{"valid",5}},{IDE_PROVIDER_USER,{bad,sizeof(bad)}}
    };
    const ide_provider_message partial[]={
        {IDE_PROVIDER_USER,{starter,sizeof(starter)}},
        {IDE_PROVIDER_USER,{continuation,sizeof(continuation)}}
    };
    const ide_provider_message invalid_role={(ide_provider_role)9,{"x",1}};
    const ide_provider_message invalid_pointer={IDE_PROVIDER_USER,{NULL,1}};
    const ide_provider_message impossible_lengths[]={
        {IDE_PROVIDER_USER,{"x",SIZE_MAX}},
        {IDE_PROVIDER_USER,{"x",1}}
    };
    libai_context_prompt_size bytes;
    /* Byte totals remain independent of encoding. */
    assert(!libai_context_measure_prompt(malformed,2,&bytes) && bytes.text_bytes==7);
    assert(!libai_context_measure_prompt(partial,2,&bytes) && bytes.text_bytes==3);
    assert(libai_context_measure_prompt_utf8(malformed,2,&m)==-1);
    equal(m,zero);
    assert(libai_context_measure_prompt_utf8(partial,2,&m)==-1);
    equal(m,zero);
    assert(libai_context_measure_prompt_utf8(&invalid_role,1,&m)==-1);
    equal(m,zero);
    assert(libai_context_measure_prompt_utf8(&invalid_pointer,1,&m)==-1);
    equal(m,zero);
    /* Metadata preflight sees aggregate overflow before reading content. */
    assert(libai_context_measure_prompt_utf8(impossible_lengths,2,&m)==-1);
    equal(m,zero);
    assert(libai_context_measure_prompt_utf8(NULL,1,&m)==-1);
    equal(m,zero);
    assert(!libai_context_measure_prompt_utf8(NULL,0,&m));
    equal(m,zero);
    assert(libai_context_measure_prompt_utf8(NULL,0,NULL)==-1);
}

static void aggregate_validation(void)
{
    libai_context_prompt_utf8_size whole={0};
    const ide_provider_message sample={IDE_PROVIDER_USER,{"x",1}};
    assert(!libai_context_measure_prompt_utf8(&sample,1,&whole));
    const libai_context_prompt_utf8_size saved=whole;
    const libai_context_prompt_utf8_size empty={0};
    assert(!libai_context_prompt_utf8_size_merge(&whole,&empty));
    equal(whole,saved);
    assert(libai_context_prompt_utf8_size_merge(&whole,&whole)==-1);
    assert(libai_context_prompt_size_merge(&whole.size,&whole.size)==-1);
    equal(whole,saved);
    const libai_context_prompt_utf8_size invalid[]={
        {.size={.messages=1,.text_bytes=1,.system_bytes=1,.user_messages=1},
          .scalars=1,.system_scalars=1},
        {.size={.messages=1,.text_bytes=2,.user_messages=1,.user_bytes=1},
          .scalars=1,.user_scalars=1},
        {.size={.messages=1,.text_bytes=5,.user_messages=1,.user_bytes=5},
          .scalars=1,.user_scalars=1},
        {.size={.messages=1,.text_bytes=1,.user_messages=1,.user_bytes=1},
          .scalars=1,.system_scalars=1},
        {.size={.messages=1,.text_bytes=1,.user_messages=1,.user_bytes=1},
          .scalars=2,.user_scalars=2}
    };
    for (size_t i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
        assert(!libai_context_prompt_utf8_size_valid(&invalid[i]));
        assert(libai_context_prompt_utf8_size_merge(&whole,&invalid[i])==-1);
        equal(whole,saved);
        libai_context_prompt_utf8_size copy=invalid[i];
        assert(libai_context_prompt_utf8_size_merge(&copy,&empty)==-1);
        equal(copy,invalid[i]);
    }
    whole=(libai_context_prompt_utf8_size){
        .size={.messages=SIZE_MAX,.user_messages=SIZE_MAX}
    };
    assert(libai_context_prompt_utf8_size_valid(&whole));
    assert(libai_context_prompt_utf8_size_merge(&whole,&saved)==-1 &&
        whole.size.messages==SIZE_MAX && !whole.size.text_bytes);
    whole=(libai_context_prompt_utf8_size){
        .size={.messages=1,.text_bytes=SIZE_MAX,.system_messages=1,.system_bytes=SIZE_MAX},
        .scalars=SIZE_MAX,.system_scalars=SIZE_MAX
    };
    assert(libai_context_prompt_utf8_size_valid(&whole));
    assert(libai_context_prompt_utf8_size_merge(&whole,&saved)==-1 &&
        whole.size.messages==1 && whole.scalars==SIZE_MAX);
    assert(libai_context_prompt_size_merge(&whole.size,&saved.size)==-1);
    assert(libai_context_prompt_utf8_size_merge(NULL,&saved)==-1);
    assert(libai_context_prompt_utf8_size_merge(&whole,NULL)==-1);
    assert(libai_context_prompt_size_merge(NULL,&saved.size)==-1);
}
int main(void)
{
    prompt_partitions();
    invalid_inputs();
    aggregate_validation();
    return 0;
}
