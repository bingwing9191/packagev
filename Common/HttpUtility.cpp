#include "glog/logging.h"
#include "./curl/include/curl/curl.h"
#include <string>
#include <string.h>

static size_t httpGetReceiveData(void *contents, size_t size, size_t nmemb, void *stream);

int httpInit()
{
	if (curl_global_init(CURL_GLOBAL_ALL) != 0)
	{
		LOG(ERROR) << "curl_global_init failed ";
		return -1;
	}

	return 0;
}

int httpGet(const std::string &url, std::string &response)
{
	response.clear();
	CURL *curl;
	CURLcode res;

	curl = curl_easy_init();
	if (curl)
	{
		curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5);
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5);

		curl_easy_setopt(curl, CURLOPT_URL, url.c_str());

		curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, httpGetReceiveData);
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&response);
		res = curl_easy_perform(curl);

		long httpCode = -1;
		if (res == CURLE_OK)
		{
			if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode) != CURLE_OK)
				httpCode = -1;
		}
		curl_easy_cleanup(curl);

		if (httpCode == 200)
		{
			LOG(INFO) << "curl succeed " << url << " response " << response;
			return 0;
		}

		LOG(ERROR) << "curl_easy_perform failed . url " << url << "  error " << res << " error description " << curl_easy_strerror(res)
				   << "  http code " << httpCode;
	}
	else
	{
		LOG(ERROR) << "curl_easy_init failed ";
	}

	return -1;
}

int longLinkPostCreate(unsigned long long *curlHandle)
{
	auto curl = curl_easy_init();
	if (curl == nullptr)
	{
		return -1;
	}

	curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 1000 * 6);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 1000 * 6);
	curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "POST");

	curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1);
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPIDLE, 30);
	curl_easy_setopt(curl, CURLOPT_TCP_KEEPINTVL, 10);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30);

	*curlHandle = (unsigned long long)curl;
	return 0;
}

void longLinkClose(unsigned long long curlHandle)
{
	curl_easy_cleanup((CURL *)curlHandle);
}

int longLinkHttpPost(unsigned long long curlHandle, const std::string &url, const std::string &contentType, std::string &postContent, std::string &response)
{
	CURL *curl = (CURL *)curlHandle;
	if (curl == nullptr)
	{
		return -1;
	}

	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postContent.c_str());

	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, httpGetReceiveData);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&response);

	struct curl_slist *headers = NULL;
	// headers = curl_slist_append(headers, "Accept:application/json");
	headers = curl_slist_append(headers, contentType.c_str());
	headers = curl_slist_append(headers, "charset:utf-8");

	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)postContent.size());

	CURLcode res = curl_easy_perform(curl);

	long httpCode = -1;
	if (res == CURLE_OK)
	{
		if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode) != CURLE_OK)
			httpCode = -1;
	}

	curl_slist_free_all(headers);

	if (httpCode == 200)
	{
		std::string postCon;
		if (postContent.size() > 50)
		{
			postCon = postContent.substr(0, 50);
			postCon += "......";
		}
		else
			postCon = postContent;
		LOG(INFO) << "curl succeed " << url << " " << postCon;
		return 0;
	}

	LOG(ERROR) << "curl_easy_perform failed . url " << url << "  error " << res << " error description " << curl_easy_strerror(res)
			   << "  http code " << httpCode;

	return -1;
}

int httpPost(const std::string &url, const std::string &contentType, std::string &postContent, std::string &response)
{
	CURL *curl;
	CURLcode res;

	curl = curl_easy_init();
	if (curl)
	{
		curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 1000 * 6);
		curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 1000 * 6);
		curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "POST");

		curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
		curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postContent.c_str());

		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, httpGetReceiveData);
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&response);

		struct curl_slist *headers = NULL;
		// headers = curl_slist_append(headers, "Accept:application/json");
		headers = curl_slist_append(headers, contentType.c_str());
		headers = curl_slist_append(headers, "charset:utf-8");

		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
		curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)postContent.size());

		res = curl_easy_perform(curl);

		long httpCode = -1;
		if (res == CURLE_OK)
		{
			if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode) != CURLE_OK)
				httpCode = -1;
		}
		curl_easy_cleanup(curl);
		curl_slist_free_all(headers);

		if (httpCode == 200)
		{
			LOG(INFO) << "curl succeed " << url << " " << postContent;
			return 0;
		}

		LOG(ERROR) << "curl_easy_perform failed . url " << url << "  error " << res << " error description " << curl_easy_strerror(res)
				   << "  http code " << httpCode;
	}
	return -1;
}

int httpDelete(const std::string &url, const std::string &contentType, std::string &postContent, std::string &response)
{
	CURL *curl;
	CURLcode res;

	curl = curl_easy_init();
	if (curl)
	{
		curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 1000 * 6);
		curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 1000 * 6);
		curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");

		curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
		curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postContent.c_str());

		struct curl_slist *headers = NULL;
		// headers = curl_slist_append(headers, "Accept:application/json");
		headers = curl_slist_append(headers, contentType.c_str());
		headers = curl_slist_append(headers, "charset:utf-8");

		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
		curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)postContent.size());

		res = curl_easy_perform(curl);

		long httpCode = -1;
		if (res == CURLE_OK)
		{
			if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode) != CURLE_OK)
				httpCode = -1;
		}
		curl_easy_cleanup(curl);
		curl_slist_free_all(headers);

		if (httpCode == 200)
		{
			LOG(INFO) << "curl succeed " << url << " content " << postContent;
			return 0;
		}

		LOG(ERROR) << "curl_easy_perform failed . url " << url << "  error " << res << " error description " << curl_easy_strerror(res)
				   << "  http code " << httpCode;
	}
	return -1;
}

size_t httpGetReceiveData(void *contents, size_t size, size_t nmemb, void *stream)
{
	int total = size * nmemb;
	if (total > 0)
	{
		std::string *str = (std::string *)stream;
		(*str).append((char *)contents, size * nmemb);
	}
	return total;
}

#define CURL_MASK_UCHAR 0xFF

unsigned char curlx_ultouc(unsigned long ulnum)
{
#ifdef __INTEL_COMPILER
#pragma warning(push)
#pragma warning(disable : 810) /* conversion may lose significant bits */
#endif
	return (unsigned char)(ulnum & (unsigned long)CURL_MASK_UCHAR);

#ifdef __INTEL_COMPILER
#pragma warning(pop)
#endif
}

/* ---- Base64 Encoding/Decoding Table --- */
static const char base64[] =
	"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t decodeQuantum(unsigned char *dest, const char *src)
{
	size_t padding = 0;
	const char *s, *p;
	unsigned long i, x = 0;

	for (i = 0, s = src; i < 4; i++, s++)
	{
		if (*s == '=')
		{
			x = (x << 6);
			padding++;
		}
		else
		{
			unsigned long v = 0;
			p = base64;

			while (*p && (*p != *s))
			{
				v++;
				p++;
			}

			if (*p == *s)
				x = (x << 6) + v;
			else
				return 0;
		}
	}

	if (padding < 1)
		dest[2] = curlx_ultouc(x & 0xFFUL);

	x >>= 8;
	if (padding < 2)
		dest[1] = curlx_ultouc(x & 0xFFUL);

	x >>= 8;
	dest[0] = curlx_ultouc(x & 0xFFUL);

	return 3 - padding;
}

// base64 decoe, this function is copied from the libcurl library .
int httpBase64Decode(const char *src, unsigned char **outptr, size_t *outlen)
{
	size_t srclen = 0;
	size_t length = 0;
	size_t padding = 0;
	size_t i;
	size_t numQuantums;
	size_t rawlen = 0;
	unsigned char *pos;
	unsigned char *newstr;

	*outptr = NULL;
	*outlen = 0;
	srclen = strlen(src);

	/* Check the length of the input string is valid */
	if (!srclen || srclen % 4)
		return -1;

	/* Find the position of any = padding characters */
	while ((src[length] != '=') && src[length])
		length++;

	/* A maximum of two = padding characters is allowed */
	if (src[length] == '=')
	{
		padding++;
		if (src[length + 1] == '=')
			padding++;
	}

	/* Check the = padding characters weren't part way through the input */
	if (length + padding != srclen)
		return -1;

	/* Calculate the number of quantums */
	numQuantums = srclen / 4;

	/* Calculate the size of the decoded string */
	rawlen = (numQuantums * 3) - padding;

	/* Allocate our buffer including room for a zero terminator */
	newstr = (unsigned char *)malloc(rawlen + 1);
	if (!newstr)
		return -1;

	pos = newstr;

	/* Decode the quantums */
	for (i = 0; i < numQuantums; i++)
	{
		size_t result = decodeQuantum(pos, src);
		if (!result)
		{
			free(newstr);

			return -1;
		}

		pos += result;
		src += 4;
	}

	/* Zero terminate */
	*pos = '\0';

	/* Return the decoded data */
	*outptr = newstr;
	*outlen = rawlen;

	return 0;
}
