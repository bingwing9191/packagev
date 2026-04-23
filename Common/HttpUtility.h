#pragma once

#include <string>

int httpInit();

int httpGet(const std::string& url, std::string& response);

int httpPost(const std::string& url, const std::string& contentType, std::string& postContent, std::string& response);

int httpDelete(const std::string& url, const std::string& contentType, std::string& postContent, std::string& response);

// base64 decoe, this function is copied from the libcurl library . 
int httpBase64Decode(const char *src, unsigned char **outptr, size_t *outlen);

int longLinkPostCreate(unsigned long long *curlHandle);

void longLinkClose(unsigned long long curlHandle);

int longLinkHttpPost(unsigned long long curlHandle, const std::string &url, const std::string &contentType, std::string &postContent, std::string &response);