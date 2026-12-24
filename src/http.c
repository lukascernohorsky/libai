/* SPDX-License-Identifier: Apache-2.0 */
#include "http.h"
#include <curl/curl.h>
#include <string.h>
#include <stdint.h>
typedef struct {
    CURL *handle;
    size_t remaining;
    ide_http_sink sink;
    void *arg;
    ide_http_result failure;
    const ide_cancel *cancel;
} receiver;
static size_t receive(char *p,size_t size,size_t count,void *arg)
{
    receiver *r=arg;
    if(ide_cancelled(r->cancel)) {r->failure=IDE_HTTP_CANCELLED;return 0;}
    if(size && count>SIZE_MAX/size) {r->failure=IDE_HTTP_LIMIT;return 0;}
    size_t n=size*count;
    if(n>r->remaining) {r->failure=IDE_HTTP_LIMIT;return 0;}
    long status=0;
    if(curl_easy_getinfo(r->handle,CURLINFO_RESPONSE_CODE,&status)!=CURLE_OK) {
        r->failure=IDE_HTTP_TRANSPORT;return 0;
    }
    if(n && status>=200 && status<300 && r->sink(p,n,r->arg)) {r->failure=IDE_HTTP_SINK;return 0;}
    if(ide_cancelled(r->cancel)) {r->failure=IDE_HTTP_CANCELLED;return 0;}
    r->remaining-=n;
    return n;
}
int ide_http_init(void) {return curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK?0:-1;}
void ide_http_cleanup(void) {curl_global_cleanup();}
const char *ide_http_tls_backend(void)
{
    const curl_version_info_data *info=curl_version_info(CURLVERSION_NOW);
    return info && (info->features & CURL_VERSION_SSL) ? info->ssl_version : NULL;
}
static int progress(void *arg,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d)
{
    (void)a; (void)b; (void)c; (void)d;
    return ide_cancelled(arg)?1:0;
}
ide_http_result ide_http_request_cancel(const char *url,const char *body,size_t len,
    long timeout_ms,size_t max_response,ide_http_sink sink,void *arg,long *status,const ide_cancel *cancel)
{
    if(!status) return IDE_HTTP_INVALID;
    *status=0;
    if(!url || (!body && len) || len>1048576u || timeout_ms<=0 ||
       !max_response || !sink ||
       (strncmp(url,"http://",7) && strncmp(url,"https://",8))) return IDE_HTTP_INVALID;
    /* Enforce the same endpoint restrictions for native and Tcl callers.
     * Explicit URLs may select any HTTP(S) host, but not credentials,
     * query strings, fragments, ambiguous backslashes or control bytes. */
    size_t url_len=0;
    for(const unsigned char *p=(const unsigned char *)url; *p; ++p) {
        if(++url_len>4096u || *p<=32 || *p>=127 || *p=='\\' || *p=='?' || *p=='#')
            return IDE_HTTP_INVALID;
    }
    if(ide_cancelled(cancel)) return IDE_HTTP_CANCELLED;
    CURLU *u=curl_url();
    if(!u) return IDE_HTTP_TRANSPORT;
    CURLUcode parsed=curl_url_set(u,CURLUPART_URL,url,CURLU_DISALLOW_USER);
    curl_url_cleanup(u);
    if(parsed!=CURLUE_OK) return IDE_HTTP_INVALID;
    CURL *c=curl_easy_init();
    if(!c) return IDE_HTTP_TRANSPORT;
    struct curl_slist *headers=NULL;
    receiver r={c,max_response,sink,arg,IDE_HTTP_OK,cancel};
    ide_http_result result=IDE_HTTP_TRANSPORT;
#define SET(k,v) do {if(curl_easy_setopt(c,k,v)!=CURLE_OK) goto done;} while(0)
    SET(CURLOPT_URL,url);
#if LIBCURL_VERSION_NUM >= 0x075500
    SET(CURLOPT_PROTOCOLS_STR,"http,https");
#else
    SET(CURLOPT_PROTOCOLS,(long)(CURLPROTO_HTTP|CURLPROTO_HTTPS));
#endif
    SET(CURLOPT_FOLLOWLOCATION,0L);
    SET(CURLOPT_PROXY,"");
    SET(CURLOPT_NETRC,(long)CURL_NETRC_IGNORED);
    SET(CURLOPT_SSL_VERIFYPEER,1L);
    SET(CURLOPT_SSL_VERIFYHOST,2L);
    SET(CURLOPT_NOSIGNAL,1L);
    SET(CURLOPT_TIMEOUT_MS,timeout_ms);
    SET(CURLOPT_CONNECTTIMEOUT_MS,timeout_ms<10000?timeout_ms:10000L);
    SET(CURLOPT_NOPROGRESS,0L);
    SET(CURLOPT_XFERINFOFUNCTION,progress);
    SET(CURLOPT_XFERINFODATA,(void *)cancel);
    SET(CURLOPT_WRITEFUNCTION,receive);
    SET(CURLOPT_WRITEDATA,&r);
    if(body) {
        headers=curl_slist_append(NULL,"Content-Type: application/json");
        if(!headers) goto done;
        SET(CURLOPT_HTTPHEADER,headers);
        SET(CURLOPT_POST,1L);
        SET(CURLOPT_POSTFIELDS,body);
        SET(CURLOPT_POSTFIELDSIZE_LARGE,(curl_off_t)len);
    }
    CURLcode rc=curl_easy_perform(c);
    if(curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,status)!=CURLE_OK) goto done;
    if(ide_cancelled(cancel)) result=IDE_HTTP_CANCELLED;
    else if(r.failure!=IDE_HTTP_OK) result=r.failure;
    else if(rc==CURLE_OPERATION_TIMEDOUT) result=IDE_HTTP_TIMEOUT;
    else if(rc!=CURLE_OK) result=IDE_HTTP_TRANSPORT;
    else result=*status>=200 && *status<300?IDE_HTTP_OK:IDE_HTTP_STATUS;
done:
    curl_easy_cleanup(c);
    curl_slist_free_all(headers);
    return result;
#undef SET
}

ide_http_result ide_http_request(const char *url,const char *body,size_t len,
    long timeout_ms,size_t max_response,ide_http_sink sink,void *arg,long *status)
{
    return ide_http_request_cancel(url,body,len,timeout_ms,max_response,sink,arg,status,NULL);
}
