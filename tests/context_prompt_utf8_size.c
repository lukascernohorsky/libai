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
/* Independent page reference from the original message lengths, known
 * scalar counts and role assignments; no second use of the measured API. */
static libai_context_prompt_utf8_size expected_page(
    const ide_provider_message *msgs,const size_t *scalars,size_t first,size_t count)
{
    size_t messages[3]={0},bytes[3]={0},unicode[3]={0};
    for (size_t n=first;n<first+count;++n) {
        unsigned role=(unsigned)msgs[n].role;
        ++messages[role];
        bytes[role]+=msgs[n].content.len;
        unicode[role]+=scalars[n];
    }
    return (libai_context_prompt_utf8_size){
        {count,bytes[0]+bytes[1]+bytes[2],messages[0],bytes[0],
         messages[1],bytes[1],messages[2],bytes[2]},
        unicode[0]+unicode[1]+unicode[2],unicode[0],unicode[1],unicode[2]};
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
        libai_conversation_snapshot saved={0};
        libai_conversation_snapshot_size required={0};
        ide_provider_message copied[6]={0};
        char storage[20]; memset(storage,'?',sizeof storage);
        assert(!libai_conversation_snapshot_measure(msgs,5,&required));
        assert(required.storage_bytes==19 && libai_conversation_snapshot_size_valid(&required));
        equal(required.prompt,whole);
        assert(libai_conversation_snapshot_copy(msgs,5,NULL,0,NULL,0,&saved,&required)==
            LIBAI_CONVERSATION_SNAPSHOT_SHORT && !saved.count && required.storage_bytes==19);
        assert(libai_conversation_snapshot_copy(msgs,5,copied,5,storage,19,&saved,&required)==
            LIBAI_CONVERSATION_SNAPSHOT_OK);
        assert(saved.count==5 && saved.messages==copied && saved.size.storage_bytes==19 &&
            required.storage_bytes==19 && storage[19]=='?' && !copied[5].content.data &&
            !copied[5].content.len);
        equal(saved.size.prompt,whole);
        size_t used=0;
        for (size_t n=0;n<5;++n) {
            size_t len=msgs[n].content.len;
            assert(saved.messages[n].role==msgs[n].role && saved.messages[n].content.len==len &&
                saved.messages[n].content.data==storage+used && storage[used+len]=='\0');
            if (len) assert(!memcmp(saved.messages[n].content.data,msgs[n].content.data,len));
            used+=len+1;
        }
        assert(used==19);
        /* Cover every short, exact and out-of-range viewport, including
         * zero capacity and SIZE_MAX bounds; neither roles nor messages
         * can be split or silently reordered. */
        for (size_t offset=0;offset<=7;++offset) for (size_t cap=0;cap<=7;++cap) {
            size_t first=offset>=5?5:offset;
            size_t maximum=cap==7?SIZE_MAX:cap;
            size_t n=maximum<5-first?maximum:5-first;
            libai_conversation_page page={0};
            assert(!libai_conversation_snapshot_page(&saved,offset==7?SIZE_MAX:offset,maximum,&page));
            assert(page.offset==first && page.count==n && page.last==(first+n==5) &&
                page.messages==(n?copied+first:NULL));
            equal(page.size,expected_page(msgs,counts,first,n));
        }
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
/* Snapshot lifetime does not depend on the mutable source or on the
 * application's subsequent edits. Refusal leaves an already displayed
 * snapshot and both destination buffers byte-for-byte unchanged. */
static void snapshot_lifetime(void)
{
    char system[]="role",user[]={'x',0,(char)0xc4,(char)0x8d},answer[]="reply";
    ide_provider_message source[]={
        {IDE_PROVIDER_SYSTEM,{system,4}},{IDE_PROVIDER_USER,{user,sizeof user}},
        {IDE_PROVIDER_ASSISTANT,{answer,5}},{IDE_PROVIDER_USER,{0}}
    };
    ide_provider_message entries[4]={0};
    char storage[17]={0};
    libai_conversation_snapshot snapshot={0};
    libai_conversation_snapshot_size need={0};
    assert(libai_conversation_snapshot_copy(source,4,entries,4,storage,sizeof storage,
        &snapshot,&need)==LIBAI_CONVERSATION_SNAPSHOT_OK);
    assert(need.storage_bytes==17 && snapshot.size.prompt.scalars==12 &&
        snapshot.size.prompt.size.user_messages==2 && snapshot.size.prompt.user_scalars==3);
    /* Change both content and the original descriptors after copying. */
    memset(system,'q',4); memset(user,'q',sizeof user); memset(answer,'q',5);
    memset(source,0,sizeof source);
    const char saved_text[]={'r','o','l','e',0,'x',0,(char)0xc4,(char)0x8d,0,'r','e','p','l','y',0,0};
    assert(!memcmp(storage,saved_text,sizeof storage) && snapshot.messages[3].content.len==0 &&
        snapshot.messages[0].role==IDE_PROVIDER_SYSTEM && snapshot.messages[1].role==IDE_PROVIDER_USER &&
        snapshot.messages[2].role==IDE_PROVIDER_ASSISTANT && snapshot.messages[3].role==IDE_PROVIDER_USER);
    unsigned char before[sizeof snapshot],before_entries[sizeof entries],before_storage[sizeof storage];
    memcpy(before,&snapshot,sizeof snapshot); memcpy(before_entries,entries,sizeof entries);
    memcpy(before_storage,storage,sizeof storage);
    const ide_provider_message updated[]={
        {IDE_PROVIDER_USER,{"abc",3}},{IDE_PROVIDER_ASSISTANT,{"def",3}}
    };
    assert(libai_conversation_snapshot_copy(updated,2,NULL,0,NULL,0,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_SHORT && need.storage_bytes==8 && need.prompt.size.messages==2);
    assert(libai_conversation_snapshot_copy(updated,2,entries,1,storage,sizeof storage,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_SHORT && need.storage_bytes==8);
    assert(libai_conversation_snapshot_copy(updated,2,entries,4,storage,7,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_SHORT && need.storage_bytes==8);
    assert(libai_conversation_snapshot_copy(updated,2,entries,4,NULL,0,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_SHORT && need.storage_bytes==8);
    assert(libai_conversation_snapshot_copy(updated,2,NULL,0,storage,sizeof storage,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_SHORT && need.storage_bytes==8);
    assert(libai_conversation_snapshot_copy(updated,2,NULL,2,storage,sizeof storage,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_INVALID && !need.storage_bytes);
    assert(libai_conversation_snapshot_copy(updated,2,entries,4,NULL,1,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_INVALID && !need.storage_bytes);
    assert(libai_conversation_snapshot_copy(updated,2,entries,4,storage,sizeof storage,NULL,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_INVALID && !need.storage_bytes);
    const char incomplete[]={(char)0xc4};
    const ide_provider_message partial[]={
        {IDE_PROVIDER_USER,{"new",3}},{IDE_PROVIDER_ASSISTANT,{incomplete,sizeof incomplete}}
    };
    const ide_provider_message invalid_role={(ide_provider_role)9,{"x",1}};
    assert(libai_conversation_snapshot_copy(partial,2,entries,4,storage,sizeof storage,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_INVALID && !need.storage_bytes && !need.prompt.size.messages);
    assert(libai_conversation_snapshot_copy(&invalid_role,1,entries,4,storage,sizeof storage,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_INVALID && !need.storage_bytes);
    assert(libai_conversation_snapshot_copy(NULL,1,entries,4,storage,sizeof storage,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_INVALID && !need.storage_bytes);
    assert(!memcmp(before,&snapshot,sizeof snapshot) && !memcmp(before_entries,entries,sizeof entries) &&
        !memcmp(before_storage,storage,sizeof storage));
    libai_conversation_page page={0};
    assert(!libai_conversation_snapshot_page(&snapshot,1,2,&page) && page.messages==entries+1 &&
        page.count==2 && page.size.size.text_bytes==9 && page.size.scalars==8 && !page.last);
    unsigned char displayed[sizeof page]; memcpy(displayed,&page,sizeof page);
    assert(libai_conversation_snapshot_page(NULL,0,4,&page)==-1 && !memcmp(displayed,&page,sizeof page));
    assert(libai_conversation_snapshot_page(&snapshot,0,4,NULL)==-1 && !memcmp(displayed,&page,sizeof page));
    libai_conversation_snapshot invalid=snapshot; ++invalid.count;
    assert(libai_conversation_snapshot_page(&invalid,0,4,&page)==-1 && !memcmp(displayed,&page,sizeof page));
    /* Copy from an independently retained snapshot into another independent
     * store; reusing the original destination afterwards cannot change it. */
    ide_provider_message archive_entries[4]={0}; char archive[17]={0};
    libai_conversation_snapshot archive_view={0};
    assert(libai_conversation_snapshot_copy(snapshot.messages,snapshot.count,archive_entries,4,
        archive,sizeof archive,&archive_view,NULL)==LIBAI_CONVERSATION_SNAPSHOT_OK);
    assert(archive_view.messages==archive_entries && archive_view.count==4 &&
        archive_view.messages[1].content.data==archive+5 && !memcmp(archive,saved_text,sizeof archive));
    assert(libai_conversation_snapshot_copy(updated,2,entries,4,storage,sizeof storage,&snapshot,NULL)==
        LIBAI_CONVERSATION_SNAPSHOT_OK && snapshot.count==2 && !memcmp(storage,"abc\0def\0",8));
    assert(archive_view.messages[1].content.len==4 && !memcmp(archive,saved_text,sizeof archive));
    assert(libai_conversation_snapshot_copy(NULL,0,NULL,0,NULL,0,&snapshot,&need)==
        LIBAI_CONVERSATION_SNAPSHOT_OK && !snapshot.messages && !snapshot.count && !need.storage_bytes);
    assert(!libai_conversation_snapshot_page(&snapshot,SIZE_MAX,SIZE_MAX,&page) && !page.messages &&
        !page.offset && !page.count && page.last && !page.size.size.messages);
    assert(!libai_conversation_snapshot_measure(NULL,0,&need) && !need.storage_bytes);
    assert(libai_conversation_snapshot_measure(NULL,0,NULL)==-1);
}

/* The extra terminator overhead is independently representable before
 * reading any message bytes, unlike a length-only prompt measurement. */
static void snapshot_size_boundaries(void)
{
    libai_conversation_snapshot_size size={0};
    size.prompt=(libai_context_prompt_utf8_size){
        .size={.messages=1,.text_bytes=SIZE_MAX,.user_messages=1,.user_bytes=SIZE_MAX},
        .scalars=SIZE_MAX,.user_scalars=SIZE_MAX};
    assert(libai_context_prompt_utf8_size_valid(&size.prompt));
    assert(!libai_conversation_snapshot_size_valid(&size));
    size.prompt.size.text_bytes=SIZE_MAX-1; size.prompt.size.user_bytes=SIZE_MAX-1;
    size.prompt.scalars=SIZE_MAX-1; size.prompt.user_scalars=SIZE_MAX-1;
    size.storage_bytes=SIZE_MAX;
    assert(libai_conversation_snapshot_size_valid(&size));
    /* Like the existing metadata-only arithmetic fixture, this impossible
     * aggregate must be rejected before attempting to read content. */
    const ide_provider_message too_large={IDE_PROVIDER_USER,{"x",SIZE_MAX}};
    assert(libai_conversation_snapshot_measure(&too_large,1,&size)==-1 && !size.storage_bytes &&
        !size.prompt.size.messages);
    assert(libai_conversation_snapshot_measure(NULL,SIZE_MAX/sizeof(ide_provider_message)+1,&size)==-1 &&
        !size.storage_bytes);
}

/* An offline archive may be longer than a provider's request limit. This
 * exercise intentionally uses 2048 messages and small bounded pages; it
 * neither builds a request nor contacts a provider. */
static void long_snapshot(void)
{
    static ide_provider_message input[2048],entries[2048];
    static char storage[4096];
    for (size_t i=0;i<2048;++i)
        input[i]=(ide_provider_message){(ide_provider_role)(i%3u),{"x",1}};
    libai_conversation_snapshot snapshot={0};
    libai_conversation_snapshot_size needed={0};
    assert(libai_conversation_snapshot_copy(input,2048,entries,2048,storage,sizeof storage,
        &snapshot,&needed)==LIBAI_CONVERSATION_SNAPSHOT_OK);
    assert(snapshot.count==2048 && needed.storage_bytes==4096 && snapshot.size.prompt.scalars==2048 &&
        snapshot.size.prompt.size.system_messages==683 && snapshot.size.prompt.size.user_messages==683 &&
        snapshot.size.prompt.size.assistant_messages==682);
    libai_context_prompt_utf8_size accumulated={0};
    libai_conversation_page page={0};
    size_t pages=0,offset=0;
    while (offset<snapshot.count) {
        assert(!libai_conversation_snapshot_page(&snapshot,offset,127,&page));
        assert(page.offset==offset && page.count && page.count<=127 &&
            page.messages==entries+offset && page.size.scalars==page.count &&
            page.last==(offset+page.count==snapshot.count));
        for (size_t i=0;i<page.count;++i) {
            size_t original=offset+i;
            assert(page.messages[i].role==input[original].role && page.messages[i].content.len==1 &&
                page.messages[i].content.data==storage+original*2 && storage[original*2]=='x' &&
                !storage[original*2+1]);
        }
        assert(!libai_context_prompt_utf8_size_merge(&accumulated,&page.size));
        offset+=page.count; ++pages;
    }
    assert(pages==17 && offset==2048);
    equal(accumulated,snapshot.size.prompt);
}

int main(void)
{
    prompt_partitions();
    invalid_inputs();
    aggregate_validation();
    snapshot_lifetime();
    snapshot_size_boundaries();
    long_snapshot();
    return 0;
}
