# SPDX-License-Identifier: Apache-2.0
# Run the client asynchronously so the Tcl event loop can serve loopback HTTP.
source [file join [file dirname [file dirname [file normalize [info script]]]] ci freebsd-release.tcl]
::libai_ci::require_freebsd_release
proc accept {ch addr port} {
    fconfigure $ch -blocking 0 -translation binary -buffering none
    fileevent $ch readable [list request $ch]
}
proc request {ch} {
    global buffers
    append buffers($ch) [read $ch]
    set end [string first "\r\n\r\n" $buffers($ch)]
    if {$end < 0 && ![eof $ch]} {return}
    if {[regexp -nocase {Content-Length: ([0-9]+)} $buffers($ch) -> n] &&
        [string length $buffers($ch)] < $end+4+$n && ![eof $ch]} {return}
    if {[string match "GET /api/ps *" $buffers($ch)] ||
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
