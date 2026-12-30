/* SPDX-License-Identifier: Apache-2.0 */
#include "libai.h"
#include <assert.h>

static void check_flags(void)
{
    const libai_context_metadata m={100,80,80};
    for (unsigned flags=0;flags<256;++flags) {
        const libai_token_usage u={20,4,flags};
        const int valid=flags<4;
        libai_context_report r;
        libai_context_append_plan p;
        libai_context_session s=libai_context_session_begin(100,80);
        assert(!libai_context_session_observe_completion(&s,80,
            (libai_token_usage){7,3,3}));
        libai_context_calibration c={1,10,2};
        assert((libai_context_calibration_observe(&c,5,u)==-1)==!valid);
        assert(c.samples==(size_t)(1+(valid && (flags&1u))));
        assert(c.text_bytes==(valid && (flags&1u)?15u:10u));
        assert(c.input_tokens==(valid && (flags&1u)?22u:2u));
        assert((libai_context_make_report(m,u,10,&r)==0)==valid);
        assert((libai_context_plan_append(m,u,10,5,&p)==0)==valid);
        if (!valid) {
            assert(!r.runtime_status && !r.pressure && !r.utilization_known &&
                !r.effective_capacity && !r.input_budget && !r.input_remaining && !r.used_percent);
            assert(!p.status && !p.input_budget && !p.reclaim_tokens && !p.remaining_after);
        } else {
            assert(r.input_budget==70 && p.input_budget==70);
            assert(r.utilization_known==(int)(flags&1u));
            assert(p.status==((flags&1u)?LIBAI_CONTEXT_APPEND_FITS:LIBAI_CONTEXT_APPEND_UNKNOWN));
        }
        assert((libai_context_session_observe_usage(&s,u)==0)==valid);
        assert(s.usage.known==(valid?flags:3));
        assert(s.usage.input==(valid?((flags&1u)?20u:0u):7u));
        assert(s.usage.output==(valid?((flags&2u)?4u:0u):3u));
        assert((libai_context_session_observe_completion(&s,64,u)==0)==valid);
        assert(s.metadata.reported_runtime_limit==(valid?64u:80u));
        assert(s.usage.known==(valid?flags:3));
        assert(s.usage.input==(valid?((flags&1u)?20u:0u):7u));
        assert(s.usage.output==(valid?((flags&2u)?4u:0u):3u));
    }
}

static void calibration_merge(void)
{
    for (size_t s=0;s<4;++s) for (size_t b=0;b<4;++b) for(size_t t=0;t<4;++t) {
        const libai_context_calibration initial={s,b,t};
        libai_context_calibration c=initial;
        const libai_context_calibration empty={0};
        int valid=s<=b && (s || (!b && !t));
        size_t estimate=99;
        assert((libai_context_calibration_estimate(&c,10,&estimate)==0)==(valid && s && t));
        if (!valid || !s || !t) assert(!estimate);
        assert((libai_context_calibration_merge(&c,&empty)==0)==valid);
        assert(c.samples==s && c.text_bytes==b && c.input_tokens==t);
        assert((libai_context_calibration_observe(&c,1,(libai_token_usage){1,0,1})==1)==valid);
        assert(c.samples==s+(size_t)valid && c.text_bytes==b+(size_t)valid && c.input_tokens==t+(size_t)valid);
    }
    libai_context_calibration a={0},b={0},whole={0};
    size_t estimate=0,expected=0;
    for (size_t i=1;i<=16;++i) {
        libai_token_usage usage={i%4,0,LIBAI_USAGE_INPUT};
        assert(libai_context_calibration_observe(i<=7?&a:&b,i,usage)==1);
        assert(libai_context_calibration_observe(&whole,i,usage)==1);
    }
    libai_context_calibration saved=b;
    assert(!libai_context_calibration_merge(&a,&b));
    assert(a.samples==whole.samples && a.text_bytes==whole.text_bytes && a.input_tokens==whole.input_tokens);
    assert(b.samples==saved.samples && b.text_bytes==saved.text_bytes && b.input_tokens==saved.input_tokens);
    assert(!libai_context_calibration_estimate(&a,97,&estimate));
    assert(!libai_context_calibration_estimate(&whole,97,&expected) && estimate==expected);
    assert(libai_context_calibration_merge(&a,&a)==-1);
    const libai_context_calibration one={1,1,1};
    a=(libai_context_calibration){SIZE_MAX,SIZE_MAX,0};
    assert(libai_context_calibration_merge(&a,&one)==-1 && a.samples==SIZE_MAX && a.text_bytes==SIZE_MAX);
    a=(libai_context_calibration){1,SIZE_MAX,0};
    assert(libai_context_calibration_merge(&a,&one)==-1 && a.samples==1 && a.text_bytes==SIZE_MAX);
    a=(libai_context_calibration){1,1,SIZE_MAX};
    assert(libai_context_calibration_merge(&a,&one)==-1 && a.samples==1 && a.input_tokens==SIZE_MAX);
    assert(libai_context_calibration_merge(NULL,&one)==-1);
    assert(libai_context_calibration_merge(&a,NULL)==-1);
}

int main(void)
{
    check_flags();
    calibration_merge();
    libai_context_report r={.effective_capacity=99};
    libai_context_append_plan p={.input_budget=99};
    assert(libai_context_session_report(NULL,0,&r)==-1 && !r.effective_capacity);
    assert(libai_context_session_plan(NULL,0,0,&p)==-1 && !p.input_budget);
    return 0;
}
