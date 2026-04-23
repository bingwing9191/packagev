CXX = g++
CXXFLAG = -m64 -std=c++11
CXXFLAG_R = -m64 -std=c++11
COMMON_INCLUDE = -I../../common/ -I../../common/aws-sdk-cpp/aws-cpp-sdk-sts/include -I../../common/aws-sdk-cpp/aws-cpp-sdk-core/include -I../../common/aws-sdk-cpp/crt/aws-crt-cpp/include -I../../common/aws-sdk-cpp/crt/aws-crt-cpp/crt/aws-c-common/include -I../../common/aws-sdk-cpp/crt/aws-crt-cpp/crt/aws-c-common/verification/cbmc/include -I../../common/aws-sdk-cpp/crt/aws-crt-cpp/crt/aws-c-io/include -I../../common/aws-sdk-cpp/crt/aws-crt-cpp/crt/aws-c-mqtt/include -I../../common/aws-sdk-cpp/crt/aws-crt-cpp/crt/aws-c-auth/include -I../../common/aws-sdk-cpp/crt/aws-crt-cpp/crt/aws-c-sdkutils/include -I../../common/aws-sdk-cpp/aws-cpp-sdk-s3/include -I../GrpcHlsCenter
DIR_OBJS = ./obj
JUSTEXECUTE = $(shell export PKG_CONFIG_PATH=/usr/local/lib64/pkgconfig:/usr/local/lib/pkgconfig)

SRC_COMM = $(wildcard ../*.cpp) $(wildcard ../Common/*.cpp) $(wildcard ../HlsCore/*.cpp) $(wildcard ../json/*.cpp) $(wildcard ../HttpService/*.cpp) $(wildcard ../videoService/StreamInput/*.cpp) $(wildcard ../videoService/VideoRecorder/*.cpp) $(wildcard ../videoService/SegmentReencode/*.cpp) $(wildcard ../videoService/*.cpp) $(wildcard ../videoService/ModifyFrame/*.cpp) $(wildcard ../videoService/StreamInput/externalVideoInput/sinoVideoInput/*.cpp) $(wildcard ../GrpcHlsCenter/*.cc) $(wildcard ../HttpHlsCenter/*.cpp) ../../common/OsLayer/OsLayer.cpp 
SRC_COMM := $(filter-out ../videoService/CoreDump.h ../videoService/CoreDump.cpp, $(SRC_COMM))
SRC_COMM := $(filter-out ../HlsCore/TsItemDbSqlServer.h ../HlsCore/TsItemDbSqlServer.cpp, $(SRC_COMM))

OBJ_COMM = $(patsubst %.cpp,%.o,$(SRC_COMM)) 

LIB =  ${COMM_LIB} 
LIB_R =  ${COMM_LIB_R}

.SUFFIXES: .o .cpp
.cpp.o:
	$(CXX) $(CXXFLAG) $(INCLUDE) -g -O2 -c -o $@ $< $(COMMON_INCLUDE) -I../../common/glog/src/ -I../../common/glog -I../ -I../ -I../../ffmpeg/ -I../videoService -I../videoService/libyuv/include -I../HttpService/libevent/include -I../HttpService/libevent -I/usr/include/mysql -I/usr/local/include/mysql++
    
.SUFFIXES: .ro .cpp
.cpp.ro:
	$(CXX) $(CXXFLAG_R) $(INCLUDE) -g -O2 -c -o $@ $< $(COMMON_INCLUDE) -I../../common/glog/src/ -I../../common/glog -I../ -I../ -I../../ffmpeg/ -I../videoService -I../videoService/libyuv/include -I../HttpService/libevent/include -I../HttpService/libevent  -I/usr/include/mysql -I/usr/local/include/mysql++
    
PROGRAM = videoHttpHls
all: videoHttpHls

videoHttpHls : $(OBJ_COMM)
	$(CXX) $(CXXFLAG) -g -O2 $(OBJ_COMM) ../HttpService/libevent/lib/libevent.a ../HttpService/libevent/lib/libevent_core.a ../HttpService/libevent/lib/libevent_extra.a ../../common/glog/libglog.a  -Wl,-rpath,./ ./libavformat.a ./libavcodec.a ./libavutil.a ./libswscale.a ./libavfilter.a ./libavdevice.a ./libswresample.a ./libpostproc.a ./libx264.a ./libmysqlclient.so.20 ./libmysqlpp.so.3 ./libVmsStream.so ../videoService/libyuv/lib/libyuv.a ./libaws-cpp-sdk-core.so ./libaws-cpp-sdk-s3.so ../Common/curl/lib/.libs/libcurl.a -lz -llzma -lbz2 -ldl -lva -lX11 -lva-x11 -lva-drm -lpthread -o $@  
    	
clean: 
	rm -f ../*.o
	rm -f ../Common/*.o
	rm -f ../HlsCore/*.o
	rm -f ../json/*.o
	rm -f ../HttpService/*.o
	rm -f ../videoService/StreamInput/*.o
	rm -f ../videoService/VideoRecorder/*.o
	rm -f ../videoService/SegmentReencode/*.o
	rm -f ../videoService/*.o
	rm -f ../../common/OsLayer/*.o
	rm -f ../videoService/ModifyFrame/*.o
	rm -f ../videoService/StreamInput/externalVideoInput/sinoVideoInput/*.o
	rm -f ../HttpHlsCenter/*.o
	rm -f videoHttpHls
