#ifndef LE_HTTP_SERVER_H_
#define LE_HTTP_SERVER_H_

#include <string>
#include <map>
#include <vector>
#include <thread> 

struct event_base;
struct evhttp;

// HttpTimerCallbackItem	-	the call back function must be called if the HttpTimerCallbackItem:;callback is not null .
typedef void(*HttpCallbackFunction)(struct evhttp_request *req, struct event_base* base, const std::string& query, const std::string& fileName, const std::string& fileExt, const std::string& reqBody, void* userParam);

class HttpCallbackItem
{
public:
	HttpCallbackItem();

	HttpCallbackFunction callback;
	void* userParam;
};

class LeHttpThreadItem {
public:
	LeHttpThreadItem();

	std::thread* thread;
	struct event_base *base;
	struct evhttp *httpd;
};

class HttpUriRequest {
public:
	std::string path;	
	std::string filaName;
	std::string fileExt;
	std::string query;		// the string after '?' the question mark . 
};

class LeHttpServer {
public:
	int init(int port, int thread);

	// should invoke before invoking serve()
	void addUriHandler(const std::string& uriPath, HttpCallbackFunction callback, void* userParam);

	int serve();

private:
	int initWsaStartup();

	int initLibEvent(int listenSocket, int thread, std::vector<LeHttpThreadItem>* thrItems);

	int createAndSetSocket(int port);

	static void onHttpCallback(struct evhttp_request *req, void* arg);

	static void* dispatchThread(void *arg);

	static void extraHttpUri(const char* uri, HttpUriRequest& request);

	static void responseFetalError(struct evhttp_request *req, const char* hint);

private:
	std::map<std::string, HttpCallbackItem> uriHandlers;
	std::vector<LeHttpThreadItem> threadItems;

};

#endif