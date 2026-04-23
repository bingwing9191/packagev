#include "./M3u8Writer.h"
#include <limits.h>

std::string M3u8Writer::localHostUrl;
std::string M3u8Writer::tsPathPrefix;

#define PTS_UNAVAILABLE -10000000000

M3u8Writer::M3u8Writer()
{
}

M3u8Writer::~M3u8Writer()
{
}

void M3u8Writer::setInitParam(const std::string &localHost, int localPort)
{
	char num[32];
	sprintf(num, ":%d", localPort);

	localHostUrl = localHost;
	localHostUrl += num;
}

static std::string getHostUrl(const std::string &localHost, int localPort)
{
	char num[32];
	sprintf(num, ":%d", localPort);

	std::string res(localHost);
	res += num;
	return res;
}

bool isTimestampDiscontinue(long long previous, long long current, long long previousDuration)
{
	long long startDtsMi = current / 90; // the ts has fixed 90000 time base.
	long long prevEnd = previous / 90 + previousDuration;
	long long gap = 0;
	if (startDtsMi >= prevEnd)
		gap = startDtsMi - prevEnd;
	else
		gap = prevEnd - startDtsMi;

	if (gap > 3000)
	{
		return true;
	}
	else
		return false;
}

// has reviewed.
void M3u8Writer::makeM3u8String(const std::string &urlPathPrefix, const std::vector<TsItem> &tsItems, unsigned int firstSequence, std::string &data)
{
	data.clear();

	unsigned int maxDuration = 0;
	for (auto &v : tsItems)
	{
		if (v.duration > maxDuration)
		{
			maxDuration = v.duration;
		}
	}
	maxDuration = ((float)maxDuration / 1000 + 0.5f);
	if (maxDuration == 0)
		maxDuration = 1;

	data += "#EXTM3U\n#EXT-X-VERSION:3\n";

	char num[128];
	sprintf(num, "#EXT-X-MEDIA-SEQUENCE:%u\n", firstSequence);
	data += num;

	data += "#EXT-X-ALLOW-CACHE:YES\n";

	sprintf(num, "#EXT-X-TARGETDURATION:%u\n", maxDuration);
	data += num;

	long long prevDts = LLONG_MIN;
	long long prevPts = LLONG_MIN;
	long long prevDuration = 0;

	for (auto &v : tsItems)
	{
		bool discontinue = false;

		if (prevDts != LLONG_MIN)
		{
			if (isTimestampDiscontinue(prevDts, v.startDts, prevDuration))
				discontinue = true;		
		}
		if (prevPts != LLONG_MIN)
		{
			if(prevPts != PTS_UNAVAILABLE && v.startPts != PTS_UNAVAILABLE) // -10000000000 means the pts from the database is unavailable.
			{
				if (isTimestampDiscontinue(prevPts, v.startPts, prevDuration))
					discontinue = true;
			}
		}
		prevDts = v.startDts;
		prevPts = v.startPts;
		prevDuration = v.duration; // this duration is only computed by the dts without the consideration of pts. the logic will be complicated if we consier the pts duration.

		if (v.forceDiscountinue)
			discontinue = true;

		if (discontinue)
		{
			data += "#EXT-X-DISCONTINUITY\n";
		}

		sprintf(num, "#EXTINF:%0.3f\n", ((float)v.duration) / 1000.0);
		data += num;

		std::string tsUrl(urlPathPrefix);
		tsUrl += "?";
		tsUrl += v.videoAddress;
		tsUrl += "\n";

		data += tsUrl;
	}

	if (firstSequence == 0)
	{
		data += "#EXT-X-ENDLIST";
	}
}
