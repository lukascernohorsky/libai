# SPDX-License-Identifier: Apache-2.0
# Run the client asynchronously so the Tcl event loop can serve loopback HTTP.
source [file join [file dirname [file dirname [file normalize [info script]]]] ci freebsd-release.tcl]
::libai_ci::require_freebsd_release
proc accept {ch addr port} {
    fconfigure $ch -blocking 0 -translation binary -buffering none
    fileevent $ch readable [list request $ch]
}
# Ordinary text-only responses with separate non-content fields. Synthetic
# sentinel values are never interpreted or included in the answer.
proc metadata_response {provider scenario payload} {
    set stream [string match "stream-*" $scenario]
    set expected {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":false}}
    if {$stream && $provider eq "ollama"} {
        set expected {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true}}
    } elseif {$stream && $provider eq "llama"} {
        set expected {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true,"stream_options":{"include_usage":true}}}
    }
    if {$payload ne $expected} {return [list "400 Bad Request" {}]}
    if {$provider eq "ollama"} {
        set head {{"message":{"thinking":"not-output"},"done":false}}
        set mid {{"message":{"thinking":"not-output","content":"alpha","auxiliary":"ignored"},"done":false}}
        set finish {{"message":{"thinking":"not-output","content":"beta"},"done":true,"done_reason":"stop","prompt_eval_count":42,"eval_count":7}}
        set empty {{"message":{"content":""},"done":true,"done_reason":"stop","prompt_eval_count":42,"eval_count":7}}
        switch -- $scenario {
            stream-ok {set body "$head\n$mid\n$finish\n"}
            stream-null {
                set mid {{"message":{"thinking":null,"content":"alpha"},"done":false}}
                set finish [string map {not-output {}} $finish]
                set body "$mid\n$finish\n"
            }
            stream-only {set body "$head\n$empty\n"}
            stream-bad {set body "[string map {\"not-output\" 12} $mid]\n$finish\n"}
            stream-unknown {
                set unknown {{"message":{"unrecognized":"metadata"},"done":false}}
                set body "$unknown\n$finish\n"
            }
            stream-tool {
                set tool {{"message":{"thinking":"not-output","tool_calls":[{}]},"done":false}}
                set body "$tool\n$finish\n"
            }
            stream-incomplete {set body "$head\n$mid\n"}
            stream-after {set body "$head\n$mid\n$finish\n$head\n"}
            stream-length {set body "$head\n$mid\n[string map {stop length} $finish]\n"}
            stream-empty {set body "$empty\n"}
            chat-ok {set body [string map {beta alphabeta} $finish]}
            chat-only {set body [string map {beta {}} $finish]}
            chat-empty {set body $empty}
            chat-bad {set body [string map {\"not-output\" 12} [string map {beta alphabeta} $finish]]}
            default {return [list "400 Bad Request" {}]}
        }
    } elseif {$provider eq "llama"} {
        set head {{"choices":[{"index":0,"delta":{"reasoning_content":"not-output"},"finish_reason":null}]}}
        set mid {{"choices":[{"index":0,"delta":{"reasoning_content":"not-output","content":"alpha","auxiliary":"ignored"},"finish_reason":null}]}}
        set finish {{"choices":[{"index":0,"delta":{"reasoning_content":"not-output","content":"beta"},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        set empty {{"choices":[{"index":0,"delta":{"content":""},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        set full {{"choices":[{"index":0,"message":{"role":"assistant","reasoning_content":"not-output","content":"alphabeta"},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        set done "data: \[DONE\]\n\n"
        switch -- $scenario {
            stream-ok {set body "data: $head\n\ndata: $mid\n\ndata: $finish\n\n$done"}
            stream-null {
                set mid {{"choices":[{"index":0,"delta":{"reasoning_content":null,"content":"alpha"},"finish_reason":null}]}}
                set finish [string map {not-output {}} $finish]
                set body "data: $mid\n\ndata: $finish\n\n$done"
            }
            stream-only {set body "data: $head\n\ndata: $empty\n\n$done"}
            stream-bad {set body "data: [string map {\"not-output\" 12} $mid]\n\ndata: $finish\n\n$done"}
            stream-unknown {
                set unknown {{"choices":[{"index":0,"delta":{"unrecognized":"metadata"},"finish_reason":null}]}}
                set body "data: $unknown\n\ndata: $finish\n\n$done"
            }
            stream-tool {
                set tool {{"choices":[{"index":0,"delta":{"reasoning_content":"not-output","tool_calls":[{}]},"finish_reason":null}]}}
                set body "data: $tool\n\ndata: $finish\n\n$done"
            }
            stream-incomplete {set body "data: $head\n\ndata: $mid\n\n"}
            stream-after {set body "data: $head\n\ndata: $mid\n\ndata: $finish\n\ndata: $head\n\n$done"}
            stream-length {set body "data: $head\n\ndata: $mid\n\ndata: [string map {stop length} $finish]\n\n$done"}
            stream-empty {set body "data: $empty\n\n$done"}
            chat-ok {set body $full}
            chat-only {set body [string map {alphabeta {}} $full]}
            chat-empty {set body [string map {alphabeta {} not-output {}} $full]}
            chat-bad {set body [string map {\"not-output\" 12} $full]}
            default {return [list "400 Bad Request" {}]}
        }
    } else {return [list "400 Bad Request" {}]}
    return [list "200 OK" $body]
}
# Check exact optional sampling wire objects and produce ordinary responses.
# The same request exercises stream usage counts, without changing defaults.
proc sampling_response {provider scenario payload} {
    if {$provider ni {ollama llama} || $scenario ni {all default plain rejected}} {
        return [list "400 Bad Request" {}]
    }
    set stream [expr {[string first {"stream":true} $payload]>=0}]
    set expected [format "\{\"model\":\"abc\",\"messages\":\[\{\"role\":\"user\",\"content\":\"hi\"\}\],\"stream\":%s" [expr {$stream?"true":"false"}]]
    # The format above omits the outer closing brace intentionally.
    if {$scenario ne "plain"} {
        if {$provider eq "ollama"} {
            append expected ",\"options\":\{\"num_ctx\":32768,\"num_predict\":4096"
        } else {
            append expected {,"max_tokens":4096}
        }
        if {$scenario eq "all" || $scenario eq "rejected"} {
            append expected {,"temperature":0.000,"top_p":0.875,"top_k":40,"seed":0}
        }
        if {$provider eq "ollama"} {append expected "\}"}
    }
    if {$stream && $provider eq "llama"} {append expected {,"stream_options":{"include_usage":true}}}
    append expected "\}"
    if {$payload ne $expected} {return [list "400 Bad Request" {}]}
    if {$scenario eq "rejected"} {return [list "422 Unprocessable Entity" {}]}
    if {$provider eq "ollama"} {
        set body {{"message":{"content":"ready"},"done":true,"prompt_eval_count":42,"eval_count":7}}
        if {$stream} {append body "\n"}
    } elseif {$stream} {
        set part {{"choices":[{"index":0,"delta":{"content":"ready"},"finish_reason":"stop"}]}}
        set usage {{"choices":[],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        set body "data: $part\n\ndata: $usage\n\ndata: \[DONE\]\n\n"
    } else {
        set body {{"choices":[{"index":0,"message":{"role":"assistant","content":"ready"},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
    }
    return [list "200 OK" $body]
}
# Strict JSON-object response fixtures are only inert strings; no actions
# or server-side interpretation. Assert exact request bytes in every case.
proc format_quote {s} {
    return "\"[string map [list "\\" "\\\\" "\"" "\\\"" "\n" "\\n" "\r" "\\r" "\t" "\\t"] $s]\""
}
proc format_response {provider scenario payload} {
    set stream [string match "stream-*" $scenario]
    set name [string range $scenario [expr {$stream?7:5}] end]
    set expected [format "\{\"model\":\"abc\",\"messages\":\[\{\"role\":\"user\",\"content\":\"hi\"\}\],\"stream\":%s" [expr {$stream?"true":"false"}]]
    if {$provider eq "ollama"} {
        append expected {,"options":{"num_ctx":32768,"num_predict":4096,"temperature":0.000,"seed":0}}
        if {$name ne "text"} {append expected {,"format":"json"}}
    } elseif {$provider eq "llama"} {
        append expected {,"max_tokens":4096,"temperature":0.000,"seed":0}
        if {$name ne "text"} {append expected {,"response_format":{"type":"json_object"}}}
        if {$stream} {append expected {,"stream_options":{"include_usage":true}}}
    } else {return [list "400 Bad Request" {}]}
    append expected "\}"
    if {$payload ne $expected} {return [list "400 Bad Request" {}]}
    if {$name eq "rejected"} {return [list "422 Unprocessable Entity" {}]}
    # The valid object includes whitespace and a literal inner JSON escape.
    set text " [format %c 123]\"answer\":\"caf\\u00e9\",\"n\":1[format %c 125]\n"
    set reason stop
    switch -- $name {
        ok - incomplete - after - late-error - missing-done - remote - tool {}
        empty-object {set text "\{\}"}
        plain {set text "ready"}
        array {set text {[]}}
        duplicate {set text {{"a":1,"\u0061":2}}}
        nested-duplicate {set text {{"x":{"a":0,"a":1}}}}
        trailing {append text "ignored"}
        empty {set text {}}
        fenced {set text "```json\n$text```"}
        malformed {set text "\{"}
        token-limit {set text "\{\"a\":\[[string repeat {0,} 1022]0\]\}"}
        depth-limit {set text "\{\"a\":[string repeat "\[" 35]0[string repeat "\]" 35]\}"}
        length {set reason length}
        text {set text ready}
        default {return [list "400 Bad Request" {}]}
    }
    # Split the valid object inside its escaped string, not on token boundaries.
    set split [expr {$name eq "text"?2:17}]
    set first [format_quote [string range $text 0 [expr {$split-1}]]]
    set second [format_quote [string range $text $split end]]
    set full [format_quote $text]
    if {$provider eq "ollama"} {
        set head {{"message":{"thinking":"not-output"},"done":false}}
        set mid [format {{"message":{"content":%s},"done":false}} $first]
        set complete [format {{"message":{"content":%s},"done":false}} $full]
        set finish [format {{"message":{"content":%s},"done":true,"done_reason":"%s","prompt_eval_count":42,"eval_count":7}} $second $reason]
        set final [format {{"message":{"content":%s,"thinking":"not-output"},"done":true,"done_reason":"%s","prompt_eval_count":42,"eval_count":7}} $full $reason]
        set error {{"error":"fixture rejected"}}
        set tool {{"message":{"content":"{}","tool_calls":[{}]},"done":true}}
        if {!$stream} {
            set body $final
            if {$name eq "remote"} {set body $error}
            if {$name eq "tool"} {set body $tool}
        } else {
            # Empty chunks are legal; metadata-only head is independent.
            set body "$head\n$mid\n$finish\n"
            switch -- $name {
                incomplete {set body "$head\n$complete\n"}
                after {append body "$head\n"}
                late-error {set body "$complete\n$error\n"}
                remote {set body "$error\n"}
                tool {set body "$tool\n"}
            }
        }
    } else {
        set head {{"choices":[{"index":0,"delta":{"reasoning_content":"not-output"},"finish_reason":null}]}}
        set mid [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}]}} $first]
        set complete [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}]}} $full]
        set finish [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":"%s"}]}} $second $reason]
        set final [format {{"choices":[{"index":0,"message":{"role":"assistant","content":%s,"reasoning_content":"not-output"},"finish_reason":"%s"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}} $full $reason]
        set usage {{"choices":[],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        set error {{"error":{"message":"fixture rejected"}}}
        set tool {{"choices":[{"index":0,"delta":{"content":"{}","tool_calls":[{}]},"finish_reason":"stop"}]}}
        set done "data: \[DONE\]\n\n"
        if {!$stream} {
            set body $final
            if {$name eq "remote"} {set body $error}
            if {$name eq "tool"} {set body {{"choices":[{"index":0,"message":{"role":"assistant","content":"{}","tool_calls":[{}]},"finish_reason":"stop"}]}}}
        } else {
            set body "data: $head\n\ndata: $mid\n\ndata: $finish\n\ndata: $usage\n\n$done"
            switch -- $name {
                incomplete {set body "data: $head\n\ndata: $complete\n\n"}
                after {set body "data: $mid\n\ndata: $finish\n\ndata: $head\n\n$done"}
                missing-done {set body "data: $mid\n\ndata: $finish\n\ndata: $usage\n\n"}
                late-error {set body "data: $complete\n\ndata: $error\n\n$done"}
                remote {set body "data: $error\n\n$done"}
                tool {set body "data: $tool\n\n$done"}
            }
        }
    }
    return [list "200 OK" $body]
}
# Stop sequences are data only. Require exact native and compatible wire
# placement and return a stop marker verbatim to catch client-side trimming.
proc stop_response {provider scenario payload} {
    set stream [string match "stream-*" $scenario]
    set name [string range $scenario [expr {$stream?7:5}] end]
    if {$name ni {ok omitted rejected json-ok json-invalid json-length}} {return [list "400 Bad Request" {}]}
    set expected [format "\{\"model\":\"abc\",\"messages\":\[\{\"role\":\"user\",\"content\":\"hi\"\}\],\"stream\":%s" [expr {$stream?"true":"false"}]]
    set stops [format {,"stop":["\u000aEND","caf%s","\"\\\u0009","!"]} "\xc3\xa9"]
    if {$provider eq "ollama"} {
        append expected ",\"options\":\{\"num_ctx\":32768,\"num_predict\":4096,\"temperature\":0.000,\"seed\":0"
        if {$name ne "omitted"} {append expected $stops}
        append expected "\}"
        if {[string match "json-*" $name]} {append expected {,"format":"json"}}
    } elseif {$provider eq "llama"} {
        append expected {,"max_tokens":4096,"temperature":0.000,"seed":0}
        if {$name ne "omitted"} {append expected $stops}
        if {[string match "json-*" $name]} {append expected {,"response_format":{"type":"json_object"}}}
        if {$stream} {append expected {,"stream_options":{"include_usage":true}}}
    } else {return [list "400 Bad Request" {}]}
    append expected "\}"
    if {$payload ne $expected} {return [list "400 Bad Request" {}]}
    if {$name eq "rejected"} {return [list "422 Unprocessable Entity" {}]}
    set reason stop
    set a "result\nE"; set b "NDtail"
    if {[string match "json-*" $name]} {
        set a "\{\"answer\":"; set b "\"!\"\}"
        if {$name eq "json-invalid"} {set b "\"!"}
        if {$name eq "json-length"} {set reason length}
    }
    set first [format_quote $a]; set second [format_quote $b]; set full [format_quote $a$b]
    if {$provider eq "ollama"} {
        set head [format {{"message":{"content":%s},"done":false}} $first]
        set tail [format {{"message":{"content":%s},"done":true,"done_reason":"%s","prompt_eval_count":42,"eval_count":7}} $second $reason]
        set final [format {{"message":{"content":%s},"done":true,"done_reason":"%s","prompt_eval_count":42,"eval_count":7}} $full $reason]
        set body [expr {$stream?"$head\n$tail\n":$final}]
    } else {
        set head [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}]}} $first]
        set tail [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":"%s"}]}} $second $reason]
        set final [format {{"choices":[{"index":0,"message":{"role":"assistant","content":%s},"finish_reason":"%s"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}} $full $reason]
        set usage {{"choices":[],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        set body [expr {$stream?"data: $head\n\ndata: $tail\n\ndata: $usage\n\ndata: \[DONE\]\n\n":$final}]
    }
    return [list "200 OK" $body]
}
# Ordinary compatible completion shapes: no tools, empty delta and
# explicit refusal metadata. All strings are inert loopback fixture data.
proc completion_response {provider scenario payload} {
    if {![regexp {^(chat|stream)-(text|json)-([a-z-]+)$} $scenario -> kind mode name]} {return [list "400 Bad Request" {}]}
    set stream [expr {$kind eq "stream"}]
    set expected [format "\{\"model\":\"abc\",\"messages\":\[\{\"role\":\"user\",\"content\":\"hi\"\}\],\"stream\":%s" [expr {$stream?"true":"false"}]]
    if {$provider eq "ollama" && $mode eq "json"} {append expected {,"format":"json"}}
    if {$provider eq "llama" && $mode eq "json"} {append expected {,"response_format":{"type":"json_object"}}}
    if {$provider eq "llama" && $stream} {append expected {,"stream_options":{"include_usage":true}}}
    append expected "\}"
    if {$payload ne $expected} {return [list "400 Bad Request" {}]}
    if {$mode eq "text"} {set a vis;set b ible} else {set a "\{\"a\":";set b "1\}"}
    set first [format_quote $a];set second [format_quote $b];set full [format_quote $a$b]
    set extra {}
    switch -- $name {
        empty-tools {set extra {,"tool_calls":[]}}
        null-tools {set extra {,"tool_calls":null}}
        real-tool {set extra {,"tool_calls":[{}]}}
        malformed-tools {set extra {,"tool_calls":{}}}
        function {set extra {,"function_call":{}}}
    }
    if {$provider eq "ollama"} {
        if {$name ni {empty-tools null-tools real-tool malformed-tools function}} {return [list "400 Bad Request" {}]}
        set head [format {{"message":{"content":%s%s},"done":false}} $first $extra]
        set tail [format {{"message":{"content":%s%s},"done":true,"done_reason":"stop","prompt_eval_count":42,"eval_count":7}} $second $extra]
        set final [format {{"message":{"role":"assistant","content":%s%s},"done":true,"done_reason":"stop","prompt_eval_count":42,"eval_count":7}} $full $extra]
        set body [expr {$stream?"$head\n$tail\n":$final}]
    } elseif {$provider eq "llama"} {
        if {$name eq "inert-refusal"} {set extra {,"refusal":null}}
        set head [format {{"choices":[{"index":0,"delta":{"content":%s%s},"finish_reason":null}]}} $first $extra]
        set tail [format {{"choices":[{"index":0,"delta":{"content":%s%s},"finish_reason":"stop"}]}} $second $extra]
        set complete [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}]}} $full]
        set final [format {{"choices":[{"index":0,"message":{"role":"assistant","content":%s%s},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}} $full $extra]
        set empty {{"choices":[{"index":0,"delta":{},"finish_reason":null}]}}
        set usage {{"choices":[],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        set done "data: \[DONE\]\n\n"
        set only {{"choices":[{"index":0,"delta":{"refusal":"not-output"},"finish_reason":null}]}}
        set mixed [format {{"choices":[{"index":0,"delta":{"content":%s,"refusal":"not-output","reasoning_content":"not-output"},"finish_reason":"stop"}]}} $full]
        set invalid {{"choices":[{"index":0,"delta":{"content":"not-output","refusal":12},"finish_reason":null}]}}
        if {!$stream} {
            set body $final
            switch -- $name {
                refusal-only {set body {{"choices":[{"index":0,"message":{"role":"assistant","content":null,"refusal":"not-output"},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}}}
                refusal-mixed {set body [format {{"choices":[{"index":0,"message":{"role":"assistant","content":%s,"refusal":"not-output","reasoning_content":"not-output"},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}} $full]}
                refusal-invalid {set body [format {{"choices":[{"index":0,"message":{"role":"assistant","content":%s,"refusal":12},"finish_reason":"stop"}]}} $full]}
            }
        } else {
            set body "data: $head\n\ndata: $tail\n\ndata: $usage\n\n$done"
            switch -- $name {
                inert-refusal {
                    set tail [format {{"choices":[{"index":0,"delta":{"content":%s,"refusal":""},"finish_reason":"stop"}]}} $second]
                    set body "data: $head\n\ndata: $tail\n\ndata: $usage\n\n$done"
                }
                empty-delta {set body "data: $empty\n\ndata: $head\n\ndata: $empty\n\ndata: $tail\n\ndata: $usage\n\n$done"}
                refusal-only {set body "data: $only\n\n$done"}
                refusal-mixed {set body "data: $mixed\n\ndata: $usage\n\n$done"}
                refusal-after {set body "data: $complete\n\ndata: $mixed\n\ndata: $usage\n\n$done"}
                refusal-invalid {set body "data: $invalid\n\n$done"}
                unknown-only {
                    set unknown {{"choices":[{"index":0,"delta":{"unrecognized":"data"},"finish_reason":null}]}}
                    set body "data: $unknown\n\ndata: $tail\n\n$done"
                }
                empty-incomplete {set body "data: $empty\n\n$done"}
                empty-after-stop {set body "data: $head\n\ndata: $tail\n\ndata: $empty\n\n$done"}
                missing-done {set body "data: $head\n\ndata: $tail\n\ndata: $usage\n\n"}
            }
        }
    } else {return [list "400 Bad Request" {}]}
    return [list "200 OK" $body]
}
# Ordinary provider token totals include cached prompt tokens. Optional
# cache metadata can be unknown/zero/measured, and compatible usage fields
# can arrive on the terminal choice and/or subsequent usage-only chunk.
proc cache_response {provider scenario payload} {
    if {![regexp {^(chat|stream)-(text|json)-([a-z-]+)$} $scenario -> kind mode name]} {return [list "400 Bad Request" {}]}
    set stream [expr {$kind eq "stream"}]
    set expected [format "\{\"model\":\"abc\",\"messages\":\[\{\"role\":\"user\",\"content\":\"hi\"\}\],\"stream\":%s" [expr {$stream?"true":"false"}]]
    if {$provider eq "ollama" && $mode eq "json"} {append expected {,"format":"json"}}
    if {$provider eq "llama" && $mode eq "json"} {append expected {,"response_format":{"type":"json_object"}}}
    if {$provider eq "llama" && $stream} {append expected {,"stream_options":{"include_usage":true}}}
    append expected "\}"
    if {$payload ne $expected} {return [list "400 Bad Request" {}]}
    if {$name eq "rejected"} {return [list "422 Unprocessable Entity" {}]}
    if {$mode eq "text"} {set a vis;set b ible} else {set a "\{\"a\":";set b "1\}"}
    set first [format_quote $a];set second [format_quote $b];set full [format_quote $a$b]
    set cache 30;set reason stop
    switch -- $name {
        warm - remote - cache-only - early-cache - cache-tail - split - contradict {}
        cold {set cache 0}
        all {set cache 42}
        missing - unknown {set cache {}}
        null {set cache null}
        excess {set cache 43}
        negative {set cache -1}
        fraction {set cache 1.5}
        string {set cache {"30"}}
        overflow {set cache 184467440737095516160}
        malformed {set cache {[]}}
        truncated {set reason length}
        default {return [list "400 Bad Request" {}]}
    }
    if {$provider eq "ollama"} {
        set fields {,"prompt_eval_count":42,"eval_count":7}
        if {$name eq "unknown"} {set fields {}}
        if {$name eq "cache-only"} {set fields {,"eval_count":7}}
        if {$cache ne {} && $name ne "early-cache"} {append fields ",\"prompt_eval_cached_count\":$cache"}
        set head [format {{"message":{"content":%s},"done":false}} $first]
        if {$name eq "early-cache"} {set head [format {{"message":{"content":%s},"done":false,"prompt_eval_cached_count":30}} $first]}
        set tail [format {{"message":{"content":%s},"done":true,"done_reason":"%s"%s}} $second $reason $fields]
        set final [format {{"message":{"role":"assistant","content":%s},"done":true,"done_reason":"%s"%s}} $full $reason $fields]
        set body [expr {$stream?"$head\n$tail\n":$final}]
        if {$name eq "remote"} {set body {{"error":"fixture rejected"}};if {$stream} {append body "\n"}}
    } elseif {$provider eq "llama"} {
        set fields {"prompt_tokens":42,"completion_tokens":7}
        if {$name eq "cache-only"} {set fields {"completion_tokens":7}}
        if {$cache ne {}} {
            if {$name eq "malformed" || $cache eq "null"} {append fields ",\"prompt_tokens_details\":$cache"} else {
                append fields ",\"prompt_tokens_details\":\{\"cached_tokens\":$cache\}"
            }
        }
        set head [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}]}} $first]
        set tail [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":"%s"}]}} $second $reason]
        set usage [format {{"choices":[],"usage":{%s}}} $fields]
        set final [format {{"choices":[{"index":0,"message":{"role":"assistant","content":%s},"finish_reason":"%s"}],"usage":{%s}}} $full $reason $fields]
        if {$name eq "cache-tail"} {
            set head [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}],"usage":{"prompt_tokens":42,"prompt_tokens_details":{"cached_tokens":30}}}} $first]
            set tail [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":"stop"}],"usage":{"completion_tokens":7}}} $second]
            set usage {{"choices":[],"usage":{"prompt_tokens_details":{"cached_tokens":0}}}}
        } elseif {$name eq "split"} {
            set head [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}],"usage":{"prompt_tokens_details":{"cached_tokens":30}}}} $first]
            set tail [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":"stop"}],"usage":{"prompt_tokens":42}}} $second]
            set usage {{"choices":[],"usage":{"completion_tokens":7,"prompt_tokens_details":null}}}
        } elseif {$name eq "contradict"} {
            set head [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":null}],"usage":{"prompt_tokens":42,"prompt_tokens_details":{"cached_tokens":30}}}} $first]
            set tail [format {{"choices":[{"index":0,"delta":{"content":%s},"finish_reason":"stop"}],"usage":{"completion_tokens":7}}} $second]
            set usage {{"choices":[],"usage":{"prompt_tokens":10}}}
        }
        set body [expr {$stream?"data: $head\n\ndata: $tail\n\ndata: $usage\n\ndata: \[DONE\]\n\n":$final}]
        if {$name eq "unknown"} {
            set final [format {{"choices":[{"index":0,"message":{"role":"assistant","content":%s},"finish_reason":"stop"}],"usage":null}} $full]
            set body [expr {$stream?"data: $head\n\ndata: $tail\n\ndata: \[DONE\]\n\n":$final}]
        }
        if {$name eq "remote"} {set body {{"error":{"message":"fixture rejected"}}};if {$stream} {set body "data: $body\n\n"}}
    } else {return [list "400 Bad Request" {}]}
    return [list "200 OK" $body]
}
proc request {ch} {
    global buffers
    append buffers($ch) [read $ch]
    set end [string first "\r\n\r\n" $buffers($ch)]
    if {$end < 0 && ![eof $ch]} {return}
    if {[regexp -nocase {Content-Length: ([0-9]+)} $buffers($ch) -> n] &&
        [string length $buffers($ch)] < $end+4+$n && ![eof $ch]} {return}
    if {[regexp {^POST /cache-(ollama|llama)-([a-z-]+) HTTP/} $buffers($ch) -> provider scenario]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        lassign [cache_response $provider $scenario $payload] status body
        set header "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n"
        if {$status eq "200 OK" && $scenario in {stream-text-warm stream-json-cache-tail}} {
            set cut [expr {[string length $body]*3/4}]
            puts -nonewline $ch "$header[string range $body 0 $cut]"
            fileevent $ch readable {}
            unset buffers($ch)
            after 10 [list slow_finish $ch [string range $body [expr {$cut+1}] end]]
            return
        }
        puts -nonewline $ch "$header$body"
    } elseif {[regexp {^POST /completion-(ollama|llama)-([a-z-]+) HTTP/} $buffers($ch) -> provider scenario]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        lassign [completion_response $provider $scenario $payload] status body
        set header "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n"
        if {$status eq "200 OK" && $scenario in {stream-text-empty-delta stream-json-refusal-after}} {
            set cut [expr {[string length $body]/2}]
            puts -nonewline $ch "$header[string range $body 0 $cut]"
            fileevent $ch readable {}
            unset buffers($ch)
            after 10 [list slow_finish $ch [string range $body [expr {$cut+1}] end]]
            return
        }
        puts -nonewline $ch "$header$body"
    } elseif {[regexp {^POST /stop-(ollama|llama)-([a-z-]+) HTTP/} $buffers($ch) -> provider scenario]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        lassign [stop_response $provider $scenario $payload] status body
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[regexp {^POST /format-(ollama|llama)-([a-z-]+) HTTP/} $buffers($ch) -> provider scenario]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        lassign [format_response $provider $scenario $payload] status body
        set header "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n"
        if {$status eq "200 OK" && $scenario in {stream-ok stream-late-error}} {
            set cut [expr {[string length $body]/2}]
            puts -nonewline $ch "$header[string range $body 0 $cut]"
            fileevent $ch readable {}
            unset buffers($ch)
            after 10 [list slow_finish $ch [string range $body [expr {$cut+1}] end]]
            return
        }
        puts -nonewline $ch "$header$body"
    } elseif {[regexp {^POST /sampling-(ollama|llama)-([a-z-]+) HTTP/} $buffers($ch) -> provider scenario]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        lassign [sampling_response $provider $scenario $payload] status body
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[regexp {^POST /metadata-(ollama|llama)-([a-z-]+) HTTP/} $buffers($ch) -> provider scenario]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        lassign [metadata_response $provider $scenario $payload] status body
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "GET /api/ps *" $buffers($ch)] ||
        [string match "GET /ps-* *" $buffers($ch)]} {
        set status "200 OK"
        set body {{"models":[{"name":"other","context_length":393216},{"name":"mistral3:latest","model":"mistral3:latest","context_length":32768}]}}
        if {[string match "GET /ps-empty *" $buffers($ch)]} {
            set body {{"models":[]}}
        } elseif {[string match "GET /ps-bad *" $buffers($ch)]} {
            set body {{"models":[{"name":"mistral3:latest","context_length":32768},{"name":"malformed","context_length":"unknown"}]}}
        } elseif {[string match "GET /ps-http *" $buffers($ch)]} {
            set status "503 Unavailable"
        } elseif {[string match "GET /ps-limit *" $buffers($ch)]} {
            set body [string repeat x 1048577]
        }
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "POST /api/show *" $buffers($ch)] ||
        [string match "POST /show-* *" $buffers($ch)]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        set status "200 OK"
        set body {{"model_info":{"general.architecture":"mistral3","mistral3.context_length":393216},"serving_context_length":65536}}
        set expected {{"model":"mistral3:latest","verbose":false}}
        if {[string match "POST /show-escaped *" $buffers($ch)]} {
            set expected {{"model":"a\"b\\c","verbose":false}}
        }
        if {$payload ne $expected ||
            ![regexp -nocase {Content-Type: application/json\r\n} $buffers($ch)]} {
            set status "400 Bad Request"
            set body {}
        } elseif {[string match "POST /show-empty *" $buffers($ch)]} {
            set body {{"model_info":null}}
        } elseif {[string match "POST /show-bad *" $buffers($ch)]} {
            set body {{"model_info":{"general.architecture":"mistral3","mistral3.context_length":"unknown"}}}
        } elseif {[string match "POST /show-http *" $buffers($ch)]} {
            set status "503 Unavailable"
        } elseif {[string match "POST /show-limit *" $buffers($ch)]} {
            set body [string repeat x 1048577]
        } elseif {[string match "POST /show-remote *" $buffers($ch)]} {
            set body {{"error":"unavailable"}}
        }
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "GET /api/tags *" $buffers($ch)]} {
        set body {{"models":[{"name":"abc"}]}}
        puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "GET /v1/models *" $buffers($ch)] ||
        [string match "GET /bad-models *" $buffers($ch)]} {
        set body {{"object":"list","data":[{"id":"abc"},{"id":"def"}]}}
        if {[string match "GET /bad-models *" $buffers($ch)]} {
            set body {{"data":[{"id":"abc"},{"id":"bad\u0000name"}]}}
        }
        puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "POST /llama-* *" $buffers($ch)]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        set status "200 OK"
        set body {}
        if {$payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":false}} &&
            [string match "POST /llama-chat *" $buffers($ch)]} {
            set body {{"choices":[{"index":0,"message":{"role":"assistant","content":"a\u0000b"},"finish_reason":"stop"}]}}
        } elseif {[string match "POST /llama-options *" $buffers($ch)] &&
            $payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":false,"max_tokens":4096}}} {
            set body {{"choices":[{"index":0,"message":{"role":"assistant","content":"a\u0000b"},"finish_reason":"stop"}],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
        } elseif {[string match "POST /llama-options *" $buffers($ch)] &&
            $payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true,"max_tokens":4096,"stream_options":{"include_usage":true}}}} {
            set chunk {{"choices":[{"index":0,"delta":{"content":"a\u0000b"},"finish_reason":null}]}}
            set tail {{"choices":[{"index":0,"delta":{"content":"c"},"finish_reason":"stop"}]}}
            set usage {{"choices":[],"usage":{"prompt_tokens":42,"completion_tokens":7}}}
            set body "data: $chunk\n\ndata: $tail\n\ndata: $usage\n\ndata: \[DONE\]\n\n"
        } elseif {$payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true,"stream_options":{"include_usage":true}}}} {
            set chunk_start {{"choices":[{"index":0,"delta":{"content":"a\u0000b"},"finish_reason":null}],"usage":{"prompt_tokens":42,"completion_tokens":2}}}
            set tail {{"choices":[{"index":0,"delta":{"content":"c"},"finish_reason":"stop"}]}}
            if {[string match "POST /llama-usage-output *" $buffers($ch)]} {
                set usage {{"choices":[],"usage":{"completion_tokens":7}}}
            } elseif {[string match "POST /llama-usage-input *" $buffers($ch)]} {
                set usage {{"choices":[],"usage":{"prompt_tokens":0}}}
            } elseif {[string match "POST /llama-usage-both *" $buffers($ch)]} {
                set usage {{"choices":[],"usage":{"prompt_tokens":50,"completion_tokens":0}}}
            } else {
                set usage {}
                set status "400 Bad Request"
            }
            if {$usage ne {}} {
                set body "data: $chunk_start\n\ndata: $tail\n\ndata: $usage\n\ndata: \[DONE\]\n\n"
            }
        } elseif {$payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true}}} {
            set chunk {{"choices":[{"index":0,"delta":{"content":"a\u0000b"},"finish_reason":null}]}}
            set tail {{"choices":[{"index":0,"delta":{"content":"c"},"finish_reason":"stop"}]}}
            set body "data: $chunk\r\n\r\n"
            if {[string match "POST /llama-ok *" $buffers($ch)] ||
                [string match "POST /llama-bom *" $buffers($ch)]} {
                if {[string match "POST /llama-bom *" $buffers($ch)]} {
                    set body "[binary format H* efbbbf]$body"
                }
                append body "data: $tail\n\ndata: \[DONE\]\n\n"
            } elseif {[string match "POST /llama-missing *" $buffers($ch)]} {
                append body "data: $tail\n\n"
            } elseif {[string match "POST /llama-early *" $buffers($ch)]} {
                append body "data: \[DONE\]\n\n"
            } elseif {[string match "POST /llama-trailing *" $buffers($ch)]} {
                append body "data: $tail\n\ndata: \[DONE\]\n\ndata: $chunk\n\n"
            } elseif {[string match "POST /llama-length *" $buffers($ch)]} {
                set tail [string map {stop length} $tail]
                append body "data: $tail\n\ndata: \[DONE\]\n\n"
            } elseif {[string match "POST /llama-error *" $buffers($ch)]} {
                set err {{"error":{"message":"untrusted"}}}
                append body "data: $err\n\n"
            } elseif {[string match "POST /llama-http *" $buffers($ch)]} {
                set status "500 Error"
            } elseif {[string match "POST /llama-slow *" $buffers($ch)]} {
                set tail "data: $tail\n\ndata: \[DONE\]\n\n"
                set total [expr {[string length $body]+[string length $tail]}]
                puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: $total\r\nConnection: close\r\n\r\n$body"
                fileevent $ch readable {}
                unset buffers($ch)
                after 1500 [list slow_finish $ch $tail]
                return
            } else {set status "400 Bad Request";set body {}}
        } else {set status "400 Bad Request"}
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "POST /api/chat-options *" $buffers($ch)]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        set status "200 OK"
        set body {}
        if {$payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":false,"options":{"num_ctx":32768,"num_predict":4096}}}} {
            set body {{"message":{"content":"a\u0000b"},"done":true}}
        } elseif {$payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true,"options":{"num_ctx":32768,"num_predict":4096}}}} {
            set body "{\"message\":{\"content\":\"a\\u0000b\"},\"done\":true}\n"
        } else {set status "400 Bad Request"}
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "POST /api/chat *" $buffers($ch)] &&
        [string range $buffers($ch) [expr {$end+4}] end] eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":false}}} {
        set body {{"message":{"content":"a\u0000b"},"done":true}}
        puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "POST /gui/api/chat *" $buffers($ch)]} {
        set payload [string range $buffers($ch) [expr {$end+4}] end]
        set status "200 OK"
        if {$payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true}}} {
            set body "{\"message\":{\"content\":\"hello\"},\"done\":true}\n"
        } elseif {$payload eq {{"model":"abc","messages":[{"role":"user","content":"hi"},{"role":"assistant","content":"hello"},{"role":"user","content":"again"}],"stream":true}}} {
            set body "{\"message\":{\"content\":\"second\"},\"done\":true}\n"
        } else {
            set status "400 Bad Request"
            set body {}
        }
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "POST /stream* *" $buffers($ch)] &&
        [string range $buffers($ch) [expr {$end+4}] end] eq {{"model":"abc","messages":[{"role":"user","content":"hi"}],"stream":true}}} {
        set body "{\"message\":{\"content\":\"a\\u0000b\"},\"done\":false}\n"
        if {[string match "POST /stream-slow *" $buffers($ch)]} {
            set tail "{\"message\":{\"content\":\"c\"},\"done\":true}\n"
            set total [expr {[string length $body]+[string length $tail]}]
            puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: $total\r\nConnection: close\r\n\r\n$body"
            fileevent $ch readable {}
            unset buffers($ch)
            after 1500 [list slow_finish $ch $tail]
            return
        }
        set status "200 OK"
        if {[string match "POST /stream-ok *" $buffers($ch)]} {
            append body "{\"message\":{\"content\":\"c\"},\"done\":true}\n"
        } elseif {[string match "POST /stream-trailing *" $buffers($ch)]} {
            append body "{\"done\":true}\n{\"done\":true}\n"
        } elseif {[string match "POST /stream-truncated *" $buffers($ch)]} {
            append body "{\"done\":true}"
        } elseif {[string match "POST /stream-length *" $buffers($ch)]} {
            append body "{\"message\":{\"content\":\"c\"},\"done\":true,\"done_reason\":\"length\"}\n"
        } elseif {[string match "POST /stream-error *" $buffers($ch)]} {
            append body "{\"error\":\"bad\"}\n"
        } elseif {[string match "POST /stream-http *" $buffers($ch)]} {
            set status "500 Error"
            append body "{\"done\":true}\n"
        }
        puts -nonewline $ch "HTTP/1.1 $status\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "POST /incomplete *" $buffers($ch)]} {
        set body {{"message":{"content":"partial"},"done":false}}
        puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: [string length $body]\r\nConnection: close\r\n\r\n$body"
    } elseif {[string match "GET /timeout *" $buffers($ch)]} {
        fileevent $ch readable {}
        unset buffers($ch)
        after 1500 [list slow_finish $ch "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"]
        return
    } elseif {[string match "GET /short-body *" $buffers($ch)]} {
        puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: 20\r\nConnection: close\r\n\r\nabc"
    } elseif {[string match "GET /redirect *" $buffers($ch)]} {
        puts -nonewline $ch "HTTP/1.1 302 Found\r\nLocation: /ok\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"
    } elseif {[string match "GET /ok *" $buffers($ch)] ||
        ([string match "POST /ok *" $buffers($ch)] && [string range $buffers($ch) [expr {$end+4}] end] eq "{}")} {
        puts -nonewline $ch "HTTP/1.1 200 OK\r\nContent-Length: 6\r\nConnection: close\r\n\r\nabcdef"
    } else {
        puts -nonewline $ch "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"
    }
    unset buffers($ch)
    close $ch
}
proc slow_finish {ch tail} {
    catch {puts -nonewline $ch $tail}
    catch {close $ch}
}
proc finished {ch} {
    if {[eof $ch]} {
        fconfigure $ch -blocking 1
        set ::result [catch {close $ch} msg]
        if {$::result} {puts stderr $msg}
    } else {puts -nonewline [read $ch]}
}
set server [socket -server accept -myaddr 127.0.0.1 0]
set port [lindex [fconfigure $server -sockname] end]
set ::env(IDE_TEST_ENDPOINT) http://127.0.0.1:$port
if {[llength $argv] == 1} {
    set child [open [list | [lindex $argv 0] $::env(IDE_TEST_ENDPOINT) 2>@1] r]
} else {
    set child [open [list | {*}$argv 2>@1] r]
}
fconfigure $child -blocking 0
fileevent $child readable [list finished $child]
after 20000 {set ::result 1}
vwait ::result
close $server
exit $::result
