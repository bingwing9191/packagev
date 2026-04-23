#pragma once

#include <string>
#include <vector>
#include "./TsSegmentStore.h"

// M3u8Writer
class M3u8Writer
{
public:
	M3u8Writer();

	~M3u8Writer();

	static void setInitParam(const std::string& localHost, int localPort);

	static void makeM3u8String(const std::string &urlPathPrefix, const std::vector<TsItem> &tsItems, unsigned int firstSequence, std::string &data);

private: 
	static std::string localHostUrl;
	static std::string tsPathPrefix;

};

