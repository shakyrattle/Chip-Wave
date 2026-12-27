#include "https.h"
#include "../ui/version.h"
#include <curl/curl.h>
#include "cacert_pem.h" // source/third_party/cacert.pem, built in by the Makefile

namespace https {
struct Job { Write write; void* context; const volatile bool* stop; };

static size_t pass(char* data, size_t size, size_t count, void* job) {
	const Job* j = static_cast<Job*>(job);
	return !*j->stop && j->write(data, size * count, j->context) ? size * count : 0;
}
static int watch(void* job, curl_off_t, curl_off_t, curl_off_t, curl_off_t) { return *static_cast<Job*>(job)->stop; } // about once a second

bool get(const char* url, Write write, void* context, long& status, const volatile bool& stop) {
	status = 0;
	CURL* c = curl_easy_init();
	if (!c) return false;
	Job job = {write, context, &stop};
	curl_blob ca = {const_cast<uint8_t*>(cacert_pem), size_t(cacert_pem_size), CURL_BLOB_NOCOPY};
	curl_easy_setopt(c, CURLOPT_URL, url);
	curl_easy_setopt(c, CURLOPT_USERAGENT, "ChipWave/" CHIPWAVE_VERSION);
	curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &ca);
	curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
	curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https");
	curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
	curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L); // an error page is not the file
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
	curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 20L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 65536L);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, pass);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, &job);
	curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, watch);
	curl_easy_setopt(c, CURLOPT_XFERINFODATA, &job);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
	const CURLcode r = curl_easy_perform(c);
	curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_cleanup(c);
	return r == CURLE_OK;
}
}
