/* SPDX-License-Identifier: Apache-2.0 */
#include "http.h"
#include <curl/curl.h>
#include <string.h>
int main(void)
{
    if (ide_http_init()) return 1;
    const curl_version_info_data *info=curl_version_info(CURLVERSION_NOW);
    const char *backend=ide_http_tls_backend();
    int rc=0;
    if (!info) rc=2;
    else if (info->features & CURL_VERSION_SSL) {
        if (!backend || !*backend || !info->ssl_version ||
            strcmp(backend,info->ssl_version)) rc=3;
    } else if (backend) rc=4;
    ide_http_cleanup();
    return rc;
}
