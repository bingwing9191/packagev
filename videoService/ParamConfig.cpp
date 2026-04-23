#include "glog/logging.h" 
#include "./ParamConfig.h"

#include <vector>
#include <string>
#include <algorithm>  

ParamConfig::ParamConfig()
{

}

ParamConfig::~ParamConfig()
{

}

void ParamConfig::initByParamsVector(const PX_VSDK_PARAM params[], int paramsLen)
{
	configs.clear();
	if (params == nullptr || paramsLen == 0)
		return;

	for (int i = 0; i < paramsLen; ++i)
	{
		const PX_VSDK_PARAM* one = params + i;
		if (strlen(one->key) > 0)
		{
			std::string value;
			if (strlen(one->value) > 0)
			{
				value = one->value;
			}
			
			std::string key(one->key);
			std::transform(key.begin(), key.end(), key.begin(), tolower);
			configs[key] = value;
		}
	}
}

int ParamConfig::getValueByKey(const std::string& key, std::string& value, bool valueTolower) const
{
	std::string lower = key;
	std::transform(lower.begin(), lower.end(), lower.begin(), tolower);

	auto found = configs.find(lower);
	if (found != configs.end())
	{
		value = found->second;
		if (valueTolower)
		{
			std::transform(value.begin(), value.end(), value.begin(), tolower);
		}
		return 0;
	}

	return -1;
}

std::string ParamConfig::getValueByKey(const std::string& key, bool valueTolower) const
{
	std::string value;
	getValueByKey(key, value, valueTolower);
	return value;
}

int ParamConfig::convertStringToVsdkParam(const char* str, PX_VSDK_PARAM** params)
{
	if (params == nullptr)
		return 0;
	*params = nullptr;

	if (str == nullptr)
		return 0;

	std::vector<std::string> vec;

	int len = strlen(str);

	const char* begin = str;
	const char* end = str;
	for (;begin < str + len;)
	{
		end = strstr(begin, "	");
		if (end == nullptr)
		{
			end = str + len;
		}
		if (end > begin)
		{
			std::string one;
			one.assign(begin, end);
			vec.push_back(one);
		}

		begin = end + 1;
	}

	len = vec.size() / 2;
	if (len > 0)
	{
		*params = new PX_VSDK_PARAM[len];
		if (*params)
		{
			for (int i = 0; i < len; ++i)
			{
				PX_VSDK_PARAM* one = (*params) + i;
				if (vec[i].size() < sizeof(one->key))
				{
					strcpy(one->key, vec[i].c_str());
				}
				else
					LOG(WARNING) << "param,not enough space " << sizeof(one->key);
				if (vec[i + 1].size() < sizeof(one->value))
				{
					strcpy(one->value, vec[i + 1].c_str());
				}
				else
					LOG(WARNING) << "param,not enough space " << sizeof(one->value);
			}

			return len;
		}
	}

	return 0;

}

bool ParamConfig::isStringEqual(const std::string& str1, const std::string& str2)
{
	std::string one = str1;
	std::string two = str2;

	std::transform(one.begin(), one.end(), one.begin(), tolower);
	std::transform(two.begin(), two.end(), two.begin(), tolower);

	if (one == two)
		return true;
	else
		return false;
}