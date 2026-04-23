#include "glog/logging.h" 
#include "./LeHttpServer.h"

#include <stdio.h>
#include <event.h> // the libevent is libevent-2.1.10-stable.
#include <evhttp.h>
#include "event2/http.h"
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <sys/types.h>
#include <iostream>
#include <ctime>
#include <fstream>

#include <fcntl.h>

#include <thread> 

#ifdef PLATFORM_WINDOWS

#pragma comment(lib,"Ws2_32.lib")
#pragma comment(lib,"libevent.lib")
#pragma comment(lib,"libevent_extras.lib")
#pragma comment(lib,"libevent_core.lib")

#else

// videoHttpHls uses Makefile to link the static library . 

#endif

class HttpCallbackParam {
public:
	HttpCallbackParam() {
		base = nullptr;
		httpServer = nullptr;
	}

	struct event_base *base;
	LeHttpServer* httpServer;
};

int LeHttpServer::init(int port, int thread)
{
	if (initWsaStartup() != 0)
	{
		LOG(ERROR) << "initWsaStartup() failed";
		return -1;
	}

	int fd = createAndSetSocket(port);
	if (fd < 0)
	{
		LOG(ERROR) << "createAndSetSocket failed " << fd;
		return -1;
	}

	if (initLibEvent(fd, thread, &threadItems) != 0)
	{
		LOG(ERROR) << "initLibEvent failed ";
		return -1;
	}
    LOG(INFO) << "LeHttpServer::init succeess . port " << port << " thread " << thread;

	return 0;
}

int LeHttpServer::serve()
{
	for (auto& v : threadItems)
	{
		v.thread = new std::thread(LeHttpServer::dispatchThread, v.base);
		if (v.thread != nullptr)
		{
			LOG(INFO) << " create thread " << v.thread;
		}
		else
		{
			LOG(ERROR) << " new std::thread error ";
			return -1;
		}
	}

	for (auto& v : threadItems)
	{
		if (v.thread != nullptr)
			v.thread->join();
	}

	return 0;
}

int LeHttpServer::initWsaStartup()
{
#ifdef PLATFORM_WINDOWS
	WORD wVersionRequested;
	WSADATA wsaData;
	wVersionRequested = MAKEWORD(2, 2);
	return WSAStartup(wVersionRequested, &wsaData);
#endif
    return 0;
}

int LeHttpServer::initLibEvent(int listenSocket, int thread, std::vector<LeHttpThreadItem>* thrItems)
{
	for (int i = 0; i < thread; i++)
	{
		HttpCallbackParam* cbParam = new HttpCallbackParam; // no need to delete . 

		struct event_base *base = event_init();
		if (base == nullptr)
			return -1;
		struct evhttp *httpd = evhttp_new(base);
		if (httpd == nullptr)
		{
			return -1;
		}
		int ret = evhttp_accept_socket(httpd, listenSocket);
		if (ret != 0)
			return -1;

		cbParam->base = base;
		cbParam->httpServer = this;

		int timeout = 15;
		evhttp_set_timeout(httpd, timeout);
		evhttp_set_gencb(httpd, &LeHttpServer::onHttpCallback, cbParam);

		LeHttpThreadItem item;
		item.base = base;
		item.httpd = httpd;
		item.thread = nullptr;

		threadItems.push_back(item);
	}

	return 0;
}

void* LeHttpServer::dispatchThread(void *arg) {
	event_base_dispatch((struct event_base*)arg);
	return NULL;
}

int LeHttpServer::createAndSetSocket(int port) {
	int ret;
	int fd;
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		return -1;

	int one = 1;
	ret = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (char *)&one, sizeof(int));

	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = INADDR_ANY;
	addr.sin_port = htons(port);

	ret = ::bind(fd, (struct sockaddr*)&addr, sizeof(addr));
	if (ret != 0)
	{
		LOG(ERROR) << "bind error " << port << " " << ret;        
#ifdef PLATFORM_WINDOWS
		closesocket(fd);
#else
        close(fd);
#endif
		return -1;
	}
	ret = listen(fd, 1024);
	if (ret != 0)
	{
		LOG(ERROR) << "listen error " << port << " " << ret;      
#ifdef PLATFORM_WINDOWS
		closesocket(fd);
#else
        close(fd);
#endif
		return -1;
	}

#ifdef PLATFORM_WINDOWS

	unsigned long ul = 1;
	ret = ioctlsocket(fd, FIONBIO, (unsigned long*)&ul); // set the socket to non-blocking mode

    if (ret != 0)
    {
        LOG(ERROR) << "ioctlsocket set non-blocking error " << port << " " << ret;
        closesocket(fd);
        return -1;
    }

#else

    ret = fcntl(fd, F_GETFL);
    if (ret != -1)
    {
        ret = fcntl(fd, F_SETFL, ret | O_NONBLOCK);
    }

    if (ret == -1)
    {
        LOG(ERROR) << "fcntl set non-blocking error " << port << " " << ret;

        close(fd);
        return -1;
    }
#endif

	return fd;
}

void LeHttpServer::responseFetalError(struct evhttp_request *req, const char* hint)
{
	struct evbuffer *evb = evbuffer_new();
	if (evb)
	{
		evhttp_send_reply(req, 404, hint, evb);
		evbuffer_free(evb);
	}
}

void LeHttpServer::onHttpCallback(struct evhttp_request *req, void *arg)
{
	HttpCallbackParam *cbParam = (HttpCallbackParam *)arg;

	const char *uri = evhttp_request_get_uri(req);
	if (uri == nullptr)
	{
		responseFetalError(req, " no uri found ");
		return;
	}

	std::string reqBody;
	auto evbuf = evhttp_request_get_input_buffer(req);
	while (evbuffer_get_length(evbuf))
	{
		char buf[1024 * 8];
		int n = evbuffer_remove(evbuf, buf, sizeof(buf));
		std::string one(buf, n);
		reqBody += one;
	}

	HttpUriRequest uriReq;
	extraHttpUri(uri, uriReq);

	auto found = cbParam->httpServer->uriHandlers.find(uriReq.path);
	if (found != cbParam->httpServer->uriHandlers.end())
	{
		HttpCallbackItem &item = found->second;
		if (item.callback != nullptr)
		{
			item.callback(req, cbParam->base, uriReq.query, uriReq.filaName, uriReq.fileExt, reqBody, item.userParam);
		}
	}
	else
	{
		LOG(WARNING) << "unsupported uri . path " << uriReq.path << " fileName " << uriReq.filaName;
		responseFetalError(req, "unsupported uri");
	}
}

void LeHttpServer::addUriHandler(const std::string& uriPath, HttpCallbackFunction callback, void* userParam)
{
	auto found = uriHandlers.find(uriPath);
	if (found != uriHandlers.end())
	{
		LOG(WARNING) << "duplicated uri " << uriPath;
	}

	HttpCallbackItem item;
	item.callback = callback;
	item.userParam = userParam;
	uriHandlers[uriPath] = item;
}

static const char* reverseFindStrAfter(const char* whole, int dest, int after)
{
	const char* afterPos = strchr(whole, after);
	if (afterPos == nullptr)
	{
		return strchr(whole, dest);
	}
	else
	{
		const char* ret = nullptr;
		const char* next = whole;
		for (;next < afterPos;)
		{
			if (*next == dest)
			{
				ret = next;
			}
			++next;
		}

		return ret;
	}
}

// http://192.168.0.95:9122/hls/record/11.m3u8?rstart=150&rend=1800000000
// http://192.168.1.95:8085/hls/live/8.m3u8?source=rtsp://admin:pixel123@192.168.0.62:554/streaming/channels/501
void LeHttpServer::extraHttpUri(const char* uri, HttpUriRequest& request)
{
    LOG(INFO) << "extraHttpUri uri " << uri;

	request.path.clear();
	request.filaName.clear();
	request.fileExt.clear();
	request.query.clear();

	const char* start = reverseFindStrAfter(uri, '/', '?');
	if (start == nullptr)
		return;

	int len = strlen(uri);
	const char* question = strchr(uri, '?');
	if (question == nullptr)
	{
		question = strchr(uri, '.');
		if (question != nullptr && question > start)
		{
			question = uri + len;
		}
		else
		{
			question = nullptr;
		}
	}

	if (question != nullptr && question > start)
	{
		if (question < uri + len)
			request.query.assign(question + 1);
		request.filaName.assign(start + 1, question - (start + 1));
		const char* ext = strchr(request.filaName.c_str(), '.');
		if (ext != nullptr)
		{
			ext++;
			if (strlen(ext) > 0)
			{
				request.fileExt = ext;
			}
		}
	}

	question = strchr(uri, '/');
	if (question < start)
	{
		request.path.assign(question, start - question);
	}
	else
	{
		if (request.filaName.size() == 0)
		{
			request.path = uri;
		}
	}
}

LeHttpThreadItem::LeHttpThreadItem()
{
	thread = nullptr;
	base = nullptr;
	httpd = nullptr;
}

HttpCallbackItem::HttpCallbackItem()
{
	callback = nullptr;
	userParam = nullptr;
}