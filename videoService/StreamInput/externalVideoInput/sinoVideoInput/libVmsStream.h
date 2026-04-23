#ifndef __LIBVMS_STREAM_H__
#define __LIBVMS_STREAM_H__

#include <string>
#include <vector>

typedef struct tagDyVSGroup {
	std::string GID;    
	std::string GroupName;
	std::string ParentGID; 
} DyVideositeGroup;

typedef struct tagDyVS {
	std::string VID;  
	std::string Name; 
	std::string GID;  
} DyVideosite;

typedef std::vector<DyVideosite> DyVideosites;
typedef std::vector<DyVideositeGroup> DyVideositeGroups;

typedef void (*user_resource_callback)(int result, const DyVideositeGroups& dvg, const DyVideosites& dv);

typedef void (*open_stream_callback)(int result, const char* vid, unsigned long long streamId, void* pv);

typedef void (*video_stream_callback)(const char* vid, unsigned long long streamId, const char* data, unsigned long len, void* pv);

//////////////////////////////////////////////////////////////////////////////
int VmsStreamInit(const char* platformIP, int port);

int VmsStreamFini();

int VmsLogin(const char* user, const char* pwd, user_resource_callback cb, void* pv);

// return	: 	> 0		-	success
//              <= 0	-	fail
unsigned long long VmsOpenStream(const char* vid, int streamIdx, open_stream_callback cb, video_stream_callback vcb, void* pv);

int VmsCloseStream(unsigned long long id, bool sendCloseCmd);

#endif


