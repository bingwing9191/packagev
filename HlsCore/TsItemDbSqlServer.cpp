#include "glog/logging.h"    
#include "./TsItemDbSqlServer.h"

#include <iostream>
#include <icrsint.h>
#include <windows.h>
#include <sqltypes.h>
#include <sql.h>
#include <sqlext.h>
#include <CString>
#include <comutil.h>
#include <string>
#include "OsLayer/OsLayer.h"

#include "../Common/Utility.h"

#pragma comment(lib, "comsuppw.lib")
#import "c:\program files\common files\system\ado\msado15.dll"  no_namespace rename("EOF", "adoEOF")
using namespace std;

_ConnectionPtr pconnect;
static bool hasInited = false;

TsItemDbSqlServer::TsItemDbSqlServer()
{
	
}

TsItemDbSqlServer::~TsItemDbSqlServer()
{

}

int TsItemDbSqlServer::init(const std::string& host, int port, const std::string& account, const std::string& password, const std::string& database)
{
	if (hasInited)
		return 0;

	::CoInitialize(NULL);
	HRESULT hr = pconnect.CreateInstance(_uuidof(Connection));
	LOG(ERROR) << "the database port is not set yet, add a code to set it " << port;
	
	pconnect->CursorLocation = adUseClient;
	char con[512];
	sprintf(con, "Driver={sql server};server=%s;uid=%s;pwd=%s;database=%s;", host.c_str(), account.c_str(), password.c_str(), database.c_str());
	connUrl = con;
	
	if (connect() != 0)
		return -1;

	hasInited = true;
	return 0;
}

int TsItemDbSqlServer::connect() 
{
	_bstr_t strConnect = connUrl.c_str();
	try
	{
		LOG(INFO) << "prepare to connect " << connUrl.c_str();
		HRESULT result = pconnect->Open(strConnect, "", "", adModeUnknown);
		LOG(INFO) << "connect succeed " << connUrl.c_str();
	}
	catch (_com_error &e) {
		std::string error = e.Description();
		LOG(ERROR) << "connect failed " << error.c_str() << " " << connUrl.c_str();
		return -1;
	}

	return 0;
}

void TsItemDbSqlServer::forceReconnect()
{
	try
	{
		pconnect->Close();
	}
	catch (_com_error& e) // should add watch otherwise an exception will be throwed and the process will exit after around 5 minute.
	{
		std::string error = e.Description();
		LOG(WARNING) << "pconnect->Close error " << int(e.Error()) << " " << error.c_str();
	}
	catch (...)
	{
		LOG(WARNING) << "pconnect->Close error, unknown exception";
	}

	LOG(INFO) << "reconnect " << connUrl.c_str();
	connect();
}

int TsItemDbSqlServer::insertItems(const std::list<TsDbItem>& items)
{
    if (items.empty())
    {
        LOG(WARNING) << "empty set ";
        return 0;
    }

	std::string day = getDaytimeString();
	if (currentDayTime != day)
	{
		if (createDayTable(day) == 0)
		{
			LOG(INFO) << "creating table succeed " << day.c_str();
			currentDayTime = day;
		}
		else
		{
			LOG(WARNING) << "creating table failed, maybe exists " << day.c_str();
		}
	}

	if (__insertItems(day, items) == 0)
	{
		currentDayTime = day;
		return 0;
	}
	else 
	{
		forceReconnect();
		return -1;
	}
}

int TsItemDbSqlServer::__insertItems(std::string dayTime, const std::list<TsDbItem>& items)
{
	std::string whole;
	char sql[512];
	for (auto i = items.begin(); i != items.end(); ++i)
	{
		sprintf(sql, "INSERT INTO [ts_item_info_%s]([hls_id],[video_address],[start_time],"
					 "[start_dts],[duration],[offset],"
					 "[file_size],[encode])"
					 "VALUES('%s','%s',%lld,"
					 "%lld,%d,%lld,"
					 "%d,%d);",
				dayTime.c_str(),
				i->hlsId.c_str(), i->filePath.c_str(), i->startTimestamp,
				i->startAppendDts, i->duration, i->startAppendOffset,
				int(i->endAppendOffset - i->startAppendOffset), i->encode);
		whole += sql;
	}

	try {
		_variant_t vAffect;
		pconnect->Execute(_bstr_t(whole.c_str()), &vAffect, adCmdText);
		return 0;
	}
	catch (_com_error& e)
	{	
		std::string error = e.Description();
		LOG(ERROR) << "INSERT ts_item_info error " << e.Error() << " " << error.c_str();
	}
	catch (...)
	{
		LOG(ERROR) << "INSERT ts_item_info error , unknown exception";
	}

	return -1;
}

SYSTEMTIME TsItemDbSqlServer::timestampToSystemtime(unsigned long long timestamp)
{
	SYSTEMTIME ret;
	memset(&ret, 0, sizeof(ret));

	LARGE_INTEGER liTime;
	liTime.QuadPart = timestamp;
	liTime.QuadPart *= 10000;
	liTime.QuadPart += 116444736000000000;
	liTime.QuadPart += (long long)10000000 * 3600 * 8; // add 8 hour to fix time zone. 
	::FileTimeToSystemTime((LPFILETIME)&liTime, &ret);

	return ret;
}

int TsItemDbSqlServer::getTsSegment(HlsId id, unsigned long long start, unsigned long long end, std::vector<TsDbItem>& tsItems)
{
	if (__getTsSegment(id, start, end, tsItems) == 0)
	{
		return 0;
	}
	else
	{
		forceReconnect();
		return -1;
	}
}

int TsItemDbSqlServer::__getTsSegment(HlsId id, unsigned long long start, unsigned long long end, std::vector<TsDbItem>& tsItems)
{
	tsItems.clear();

	char numTime[60];
    OsLayer::LocalTime time = OsLayer::convUnixTimeToLocalTime(start / 1000);
	sprintf(numTime, "%d%02d%02d", (int)time.year, (int)time.month, (int)time.day);

	char numId[64];
	numId[0] = 0;
	if (id.size() < sizeof(numId) - 2)
		sprintf(numId, "'%s'", id.c_str());
	char numStart[30];
	sprintf(numStart, "%llu", start);
	char numEnd[30];
	sprintf(numEnd, "%llu", end);

	std::string table = "ts_item_info_";
	table += numTime;

	std::string sqlState = "select ";
	if (end == 0)
	{
		sqlState += " top 15 ";
	}
	else
	{
		sqlState += " top 100000 ";
	}
	sqlState += "encode,video_address,start_time,start_dts,duration,offset,file_size from ";
	sqlState += table;
	sqlState += " where hls_id = ";
	sqlState += numId;
	sqlState += " and start_time >= ";
	sqlState += numStart;
	sqlState += " ";
	if (end > 0)
	{
		sqlState += "and start_time <= ";
		sqlState += numEnd;
	}
	sqlState += " order by start_time";

	_RecordsetPtr recordset;
	try
	{		
		recordset.CreateInstance(__uuidof(Recordset));
		recordset->Open((_bstr_t)sqlState.c_str(), pconnect.GetInterfacePtr(), adOpenStatic,
			adLockReadOnly, adCmdText);

		while (recordset->adoEOF == 0)
		{
			_variant_t encode, address, startTime, startDts, duration, offset, fileSize;
			encode = recordset->GetCollect("encode");
			address = recordset->GetCollect("video_address");
			startTime = recordset->GetCollect("start_time");
			startDts = recordset->GetCollect("start_dts");
			duration = recordset->GetCollect("duration");
			offset = recordset->GetCollect("offset");
			fileSize = recordset->GetCollect("file_size");

			TsDbItem tsItem;
			if (fileId.vt != VT_NULL)
			{
				tsItem.encode = encode.bVal; // not sure if it's right or not.
			}
			if (address.vt != VT_NULL)
			{
				//address.bstrVal
				tsItem.filePath = (const char*)(_bstr_t)address;
			}
			if (startTime.vt != VT_NULL)
			{
				tsItem.startTimestamp = startTime.llVal;
			}
			if (startDts.vt != VT_NULL)
			{
				tsItem.startAppendDts = startDts.llVal;
			}
			if (duration.vt != VT_NULL)
			{
				tsItem.duration = duration.lVal;
			}
			if (offset.vt != VT_NULL)
			{
				tsItem.startAppendOffset = offset.llVal;
			}
			if (fileSize.vt != VT_NULL)
			{
				tsItem.endAppendOffset = tsItem.startAppendOffset + fileSize.lVal;
			}

			tsItems.push_back(tsItem);
			recordset->MoveNext();
		}

		// the release logic is refered from the internet, msdn has no corresponding doc or sample.
		if (recordset)
		{
			if (recordset->State == adStateOpen) 
				recordset->Close();
			recordset = NULL;
		}		

		return 0;
	}
	catch (_com_error& e)
	{
		std::string error = e.Description();
		LOG(ERROR) << "GetRecordSet error " << e.Error() << " " << error.c_str();
	}
	catch (...)
	{
		LOG(ERROR) << "GetRecordSet error , unknown exception";
	}

	// the release logic is refered from the internet, msdn has no corresponding doc or sample.
	if (recordset)
	{
		if (recordset->State == adStateOpen)
			recordset->Close();
		recordset = NULL;
	}

	return -1;
}

int TsItemDbSqlServer::createDayTable(std::string dayTime)
{
	
	std::string whole;

	char table[128];
	sprintf(table, "CREATE TABLE[ts_item_info_%s]", dayTime.c_str());
	whole = table;

	whole += "("
			 "[hls_id][varchar](36)  NOT NULL,"
			 "[encode][tinyint] NULL,"
			 "[video_address][varchar](256) NULL,"
			 "[start_time][bigint]  NOT NULL,"
			 "[start_dts][bigint] NULL,"
			 "[duration][int] NULL,"
			 "[offset][bigint] NULL,"
			 "[file_size][int] NULL,"
			 "primary key(hls_id, start_time)"
			 ") ";

	try {
		_variant_t vAffect;
		pconnect->Execute(_bstr_t(whole.c_str()), &vAffect, adCmdText);
		return 0;
	}
	catch (_com_error& e)
	{
		std::string error = e.Description();
		LOG(ERROR) << "creating table " << whole.c_str() << " error " << error.c_str();
	}
	catch (...)
	{
		LOG(ERROR) << "creating table error , unknown exception" << whole.c_str();
	}

	return -1;	
}

int TsItemDbSqlServer::ping()
{
	LOG(WARNING) << "ping is not implemented";
	return 0;
}

std::string TsItemDbSqlServer::getDaytimeString()
{	
    auto localTime = OsLayer::getLocalTime();

	char ret[64];
	sprintf(ret, "%d%02d%02d", int(localTime.year), int(localTime.month), int(localTime.day));
	return ret;
}
