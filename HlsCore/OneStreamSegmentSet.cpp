#include "glog/logging.h" 
#include "./OneStreamSegmentSet.h"
#include "../Common/Utility.h"

int OneStreamSegmentSet::minSegmentDurationInMem = 50;

// has reviewed. 
OneStreamSegmentSet::OneStreamSegmentSet()
{
	lastSequence = (unsigned int)(gettimeofday() / 1000); // to gurantee the constant increasement of sequence.
}

OneStreamSegmentSet::~OneStreamSegmentSet()
{

}

void OneStreamSegmentSet::setMinSegmentInMem(int minSegmentDuration)
{
	minSegmentDurationInMem = minSegmentDuration;
}

// reviewed
void OneStreamSegmentSet::addOneSegment(long long timestamp, long long startDts, bool discountinue, int duration, const char* data, int len)
{
	if (data == nullptr || len <= 0 || duration <= 0)
	{
		LOG(ERROR) << "wrong param " << timestamp << " " << startDts << " " << duration << " " << (unsigned long long) data << " " << len;
		return;
	}
	
	TsSegmentItem item;
	item.duration = duration;
	item.forceDiscoutinue = discountinue;
	item.sequence = lastSequence++;
	item.startDts = startDts;	
	item.length = len;

	auto found = segmentItems.find(timestamp);
	if (found != segmentItems.end())
	{
		// should not happen.
		LOG(WARNING) << "duplicated segment with timestamp " << timestamp;
		auto max = segmentItems.rbegin();
		timestamp = max->first + 1;
	}
	item.timestamp = timestamp;

	segmentItems[timestamp] = item;
	found = segmentItems.find(timestamp);
	found->second.tsSegment.assign(data, len);

	rollOutSegment();	
}

int OneStreamSegmentSet::getOneSegment(long long timestamp, std::string& tsSegment)
{
	tsSegment.clear();

	auto found = segmentItems.find(timestamp);
	if (found == segmentItems.end())
	{
		return -1;
	}

	tsSegment = found->second.tsSegment;
	return 0;	
}

void OneStreamSegmentSet::copyTsSegmentNoContent(TsSegmentItem& dest, const TsSegmentItem& src)
{	
	dest.duration = src.duration;
	dest.forceDiscoutinue = src.forceDiscoutinue;
	dest.length = src.length;
	dest.sequence = src.sequence;
	dest.startDts = src.startDts;
	dest.timestamp = src.timestamp;
	dest.tsSegment.clear();
}

// has reviewed.
void OneStreamSegmentSet::getTsSegment(unsigned long long start, unsigned long long end, std::vector<TsSegmentItem>& tsSegments, bool noSegmentContent)
{
	tsSegments.clear();

	for (std::map<long long, TsSegmentItem>::iterator i = segmentItems.begin(); i != segmentItems.end(); ++i)
	{
		if (i->first >= start && i->first <= end)
		{
			if (noSegmentContent)
			{
				TsSegmentItem light;
				copyTsSegmentNoContent(light, i->second);
				tsSegments.push_back(light);
			}
			else
			{
				tsSegments.push_back(i->second);
			}
		}
	}
}

// has reviewed . 
void OneStreamSegmentSet::getLastNewTsSegments(int minDuration, std::vector<TsSegmentItem>& tsSegments, bool noSegmentContent)
{
	// suchuhui note : assuming that the ts segment is 2 second long, is it needed to add 'discontinue' flag into the m3u8 if there are missing 0.5 second ts segment  ? 
	tsSegments.clear();

	std::vector<TsSegmentItem*> tmp;

	int total = 0;
	int duration = 0;
	for (std::map<long long, TsSegmentItem>::reverse_iterator i = segmentItems.rbegin(); i != segmentItems.rend(); ++i)
	{
		tmp.push_back(&i->second);
		duration += i->second.duration;
		++total;
		if (total > 2 && duration > minDuration) // need 3 ts segments.
			break;
	}
    if (tmp.size() < 3)
    {
        LOG(INFO) << "not ready . return " << tmp.size();
        return;
    }
    
	for (std::vector<TsSegmentItem*>::reverse_iterator i = tmp.rbegin(); i != tmp.rend(); ++i)
	{
		if (noSegmentContent)
		{
			TsSegmentItem light;
			copyTsSegmentNoContent(light, *(*i));
			tsSegments.push_back(light);
		}
		else
		{
			tsSegments.push_back(*(*i));
		}
	}	
}

// reviewed
int OneStreamSegmentSet::rollOutSegment()
{
	long long now = gettimeofday();

	for (std::map<long long, TsSegmentItem>::iterator i = segmentItems.begin(); i != segmentItems.end();)
	{
		if (i->first < now - minSegmentDurationInMem * 1000)
		{
			LOG(INFO) << "roll out segment . timestamp " << i->first << " sequence " << i->second.sequence << " duration " << i->second.duration;
			auto one = i;
			++i;
			segmentItems.erase(one);			
		}
		else
		{
			break;
		}
	}

	return segmentItems.size();
}

TsSegmentItem::TsSegmentItem()
{	
	timestamp = 0;
	sequence = 0;
	startDts = -1;
	duration = 0;
	length = 0;
	forceDiscoutinue = false;
}
