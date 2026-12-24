/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_request.h"
#include "ollama_request.h"
#include "json_strings.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int
main(void)
{
    const char *roles[] = {"system", "user", "assistant"};
    const char *texts[] = {"Pozn\xc3\xa1mka: \xc4\x8d", "\xe6\x97\xa5\xe6\x9c\xac \"text\"\n", "\xf0\x9f\x98\x80", ""};
    const size_t counts[] = {1, 2, 5, 32};
    ide_chat_text model = {"local", 5};
    ide_chat_message m[32];
    ide_json_token tok[200];
    char out[4096], legacy[4096], decoded[64];

    for (size_t i = 0; i < 32; ++i) {
        ide_chat_role role = i == 0 ? IDE_CHAT_SYSTEM :
            (i % 2 ? IDE_CHAT_USER : IDE_CHAT_ASSISTANT);
        const char *s = i == 0 ? texts[0] :
            (i % 2 ? texts[1] : (i % 4 ? texts[2] : texts[3]));
        m[i] = (ide_chat_message){role, {s, strlen(s)}};
    }
    for (size_t j = 0; j < sizeof counts / sizeof counts[0]; ++j) {
        for (int stream = 0; stream <= 1; ++stream) {
            size_t count = counts[j], n, l, nt, dlen;
            CHECK(!ide_chat_request(model, m, count, stream, out, sizeof out, &n));
            CHECK(n == strlen(out));
            CHECK(!ide_ollama_request(model, m, count, stream, legacy, sizeof legacy, &l));
            CHECK(n == l && !memcmp(out, legacy, n + 1));
            CHECK(!ide_json_parse(out, n, tok, sizeof tok / sizeof tok[0], &nt));
            CHECK(nt == 7 + 5 * count && tok[0].kind == IDE_JSON_OBJECT && tok[0].next == nt);
            CHECK(key(out, tok[1], "model") && key(out, tok[2], "local"));
            CHECK(key(out, tok[3], "messages") && tok[4].kind == IDE_JSON_ARRAY);
            size_t t = 5;
            for (size_t i = 0; i < count; ++i) {
                CHECK(tok[t].kind == IDE_JSON_OBJECT && tok[t].next == t + 5);
                CHECK(key(out, tok[t+1], "role") && key(out, tok[t+2], roles[m[i].role]));
                CHECK(key(out, tok[t+3], "content"));
                CHECK(!decode(out, tok[t+4], decoded, sizeof decoded, &dlen));
                CHECK(dlen == m[i].content.len && !memcmp(decoded, m[i].content.data, dlen));
                t = tok[t].next;
            }
            CHECK(t == tok[4].next && key(out, tok[t], "stream"));
            CHECK(tok[t+1].kind == (stream ? IDE_JSON_TRUE : IDE_JSON_FALSE));
            CHECK(!ide_chat_request(model, m, count, stream, legacy, n + 1, &l) &&
                l == n && !memcmp(out, legacy, n + 1));
            CHECK(ide_chat_request(model, m, count, stream, legacy, n, &l) == -1 && l == 0);
        }
    }
    return 0;
}
