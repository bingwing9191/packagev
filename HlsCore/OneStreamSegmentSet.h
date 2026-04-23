#pragma once

#include <string>
#include <map>
#include <vector>

class TsSegmentItem
{
public:
	TsSegmentItem();

	long long timestamp;
	unsigned int sequence;
	long long startDts;
	int duration;
	int length;
	std::string tsSegment;
	bool forceDiscoutinue;
};

// OneStreamSegmentSet.
class OneStreamSegmentSet
{
public:
	OneStreamSegmentSet();

	~OneStreamSegmentSet();

	static void setMinSegmentInMem(int minSegmentDuration);

	void addOneSegment(long long timestamp, long long startDts, bool discountinue, int duration, const char* data, int len);

	int getOneSegment(long long timestamp, std::string& tsSegment);

	void getLastNewTsSegments(int minDuration, std::vector<TsSegmentItem>& tsSegments, bool noSegmentContent);

	void getTsSegment(unsigned long long start, unsigned long long end, std::vector<TsSegmentItem>& tsSegments, bool noSegmentContent);

	int rollOutSegment(); // roll out some segments from the window.

private:	
	static void copyTsSegmentNoContent(TsSegmentItem& dest, const TsSegmentItem& src);

private:
	std::map<long long, TsSegmentItem> segmentItems;	// time-stamp		-		TsSegmentItem

	unsigned int lastSequence;

	static int minSegmentDurationInMem; // in second
};

